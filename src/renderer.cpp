#include "vkr/renderer.hpp"
#include "shaders/bloom_downsample.spv.hpp"
#include "shaders/bloom_upsample.spv.hpp"
#include "shaders/opaque.spv.hpp"
#include "shaders/shadow.spv.hpp"
#include "shaders/sky.spv.hpp"
#include "shaders/tonemap.spv.hpp"
#include "utils/non_copyable.hpp"
#include "vlk/vlk.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <iostream>
#include <numbers>
#include <optional>
#include <print>
#include <ranges>
#include <span>
#include <stdexcept>
#include <utility>
#include <vector>

namespace vkr {

namespace {

constexpr uint32_t NUM_FRAMES_IN_FLIGHT = 2;
constexpr uint32_t SWAPCHAIN_IMAGE_COUNT = 3;
constexpr uint32_t VULKAN_API_VERSION = VK_API_VERSION_1_3;
constexpr VkFormat DEPTH_FORMAT = VK_FORMAT_D32_SFLOAT;
constexpr VkFormat HDR_COLOR_FORMAT = VK_FORMAT_R16G16B16A16_SFLOAT;
constexpr float REVERSE_Z_FAR_DEPTH = 0.0f;
constexpr uint32_t MAX_MATERIALS = 4096;
constexpr uint32_t INITIAL_DRAW_CAPACITY = 1024;
// Every lit pixel loops over all local lights, so the count is capped to keep that cost bounded.
constexpr uint32_t MAX_LOCAL_LIGHTS = 64;
// The bloom chain halves until its smallest mip's short side would drop below this, so the widest
// blur covers the same share of the screen at any resolution.
constexpr uint32_t BLOOM_MIN_MIP_SIZE = 8;
constexpr uint32_t MAX_BLOOM_MIP_LEVELS = 16;
// Shadow map depth is linear in an orthographic projection, so 16 bits resolve about 1.5 cm over a
// 1 km deep view.
constexpr VkFormat SHADOW_MAP_FORMAT = VK_FORMAT_D16_UNORM;
constexpr float SHADOW_MAP_CLEAR_DEPTH = 1.0f;
// Must match MAX_SHADOW_VIEWS in shaders/modules/frame_uniforms.slang.
constexpr uint32_t MAX_SHADOW_VIEWS = 4;
constexpr uint32_t SUN_CASCADE_COUNT = 1;
// A surface's own depth in the shadow map is quantized and filtered over several texels, so without a
// margin half of it shadows itself (acne). The shadow pass pushes depth away from the light by the
// constant (in D16 steps) plus the slope factor times the polygon's depth slope, which grows as the
// light grazes the surface; the scene pass looks the receiver up from a point moved off the surface
// along its normal by this many texels, scaled down as the surface faces the light.
constexpr float SHADOW_DEPTH_BIAS_CONSTANT = 1.0f;
constexpr float SHADOW_DEPTH_BIAS_SLOPE = 3.0f;
constexpr float SHADOW_NORMAL_OFFSET_TEXELS = 1.5f;

const std::vector<const char*> required_device_extensions = {
    VK_KHR_SWAPCHAIN_EXTENSION_NAME
};

std::vector<const char*> get_required_instance_extensions(bool enable_validation) {
    auto surface_extensions = vlk::Surface::get_required_instance_extensions();
    std::vector<const char*> extensions{ surface_extensions.begin(), surface_extensions.end() };
    if (enable_validation) {
        extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
        extensions.push_back(VK_EXT_LAYER_SETTINGS_EXTENSION_NAME);
    }

    return extensions;
}

constexpr const char* VALIDATION_LAYER_NAME = "VK_LAYER_KHRONOS_validation";

std::vector<const char*> get_required_layers(bool enable_validation) {
    std::vector<const char*> layers;
    if (enable_validation) {
        layers.push_back(VALIDATION_LAYER_NAME);
    }

    return layers;
}

// The validation layer leaves these checks off by default. Synchronization validation reports missing
// or wrong barriers; best practices reports legal but slow or fragile API use. Vendor-specific best
// practices stay off: their advice conflicts with deliberate choices such as D32 reverse-Z depth.
constexpr VkBool32 LAYER_SETTING_ON = VK_TRUE;
const std::array validation_layer_settings = {
    VkLayerSettingEXT{ VALIDATION_LAYER_NAME, "validate_sync", VK_LAYER_SETTING_TYPE_BOOL32_EXT, 1, &LAYER_SETTING_ON },
    VkLayerSettingEXT{ VALIDATION_LAYER_NAME, "validate_best_practices", VK_LAYER_SETTING_TYPE_BOOL32_EXT, 1, &LAYER_SETTING_ON }
};

vlk::Instance create_instance(const RendererDesc& desc) {
    VkResult result = volkInitialize();
    if (result != VK_SUCCESS) {
        throw std::runtime_error{ "Failed to load Vulkan library." };
    }

    const VkApplicationInfo app_info = {
        .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
        .pApplicationName = desc.app_name.c_str(),
        .applicationVersion = VK_MAKE_VERSION(1, 0, 0),
        .pEngineName = "vulkan-renderer",
        .engineVersion = VK_MAKE_VERSION(1, 0, 0),
        .apiVersion = VULKAN_API_VERSION
    };

    const VkLayerSettingsCreateInfoEXT layer_settings_info = {
        .sType = VK_STRUCTURE_TYPE_LAYER_SETTINGS_CREATE_INFO_EXT,
        .settingCount = static_cast<uint32_t>(validation_layer_settings.size()),
        .pSettings = validation_layer_settings.data()
    };

    return { app_info,
             get_required_instance_extensions(desc.enable_validation),
             get_required_layers(desc.enable_validation),
             desc.enable_validation ? &layer_settings_info : nullptr };
}

struct DeviceSelection {
    vlk::PhysicalDevice physical_device;
    uint32_t queue_family_index;
};

std::optional<uint32_t> find_queue_family(const vlk::PhysicalDevice& physical_device, VkSurfaceKHR surface) {
    for (auto [index, queue_family] : std::views::enumerate(physical_device.get_queue_family_properties())) {
        const auto family_index = static_cast<uint32_t>(index);
        if ((queue_family.queueFlags & VK_QUEUE_GRAPHICS_BIT) &&
            (queue_family.queueFlags & VK_QUEUE_TRANSFER_BIT) &&
            physical_device.get_surface_support(family_index, surface)) {
            return family_index;
        }
    }

    return std::nullopt;
}

bool meets_requirements(const vlk::PhysicalDevice& physical_device) {
    if (physical_device.get_properties().apiVersion < VULKAN_API_VERSION) {
        return false;
    }

    const auto extensions = physical_device.get_extension_properties();
    const bool has_extensions = std::ranges::all_of(required_device_extensions, [&extensions](const char* required) {
        return std::ranges::any_of(extensions, [required](const VkExtensionProperties& extension) {
            return std::strcmp(extension.extensionName, required) == 0;
        });
    });

    const auto supports_format = [&physical_device](VkFormat format, VkFormatFeatureFlags features) {
        return (physical_device.get_format_properties(format).optimalTilingFeatures & features) == features;
    };

    return has_extensions &&
           physical_device.get_features().depthClamp &&
           supports_format(DEPTH_FORMAT, VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) &&
           supports_format(SHADOW_MAP_FORMAT, VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT |
                                              VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT |
                                              VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT);
}

// Discrete GPUs are usually the fastest, CPU implementations the slowest.
int device_type_rank(VkPhysicalDeviceType type) {
    switch (type) {
    case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU:
        return 4;
    case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU:
        return 3;
    case VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU:
        return 2;
    case VK_PHYSICAL_DEVICE_TYPE_CPU:
        return 1;
    default:
        return 0;
    }
}

// Of the devices that meet the requirements, picks the best ranked type. Ties go to the device the
// loader lists first.
DeviceSelection select_device(const vlk::Instance& instance, VkSurfaceKHR surface) {
    std::optional<DeviceSelection> selection;
    int selected_rank = -1;
    for (const vlk::PhysicalDevice& physical_device : instance.get_physical_devices()) {
        if (!meets_requirements(physical_device)) {
            continue;
        }

        const std::optional<uint32_t> queue_family_index = find_queue_family(physical_device, surface);
        const int rank = device_type_rank(physical_device.get_properties().deviceType);
        if (queue_family_index && rank > selected_rank) {
            selection = DeviceSelection{ physical_device, *queue_family_index };
            selected_rank = rank;
        }
    }

    if (!selection) {
        throw std::runtime_error{ "No Vulkan device meets the renderer's requirements." };
    }

    std::println("[VKR] Using Vulkan device: {}", selection->physical_device.get_properties().deviceName);
    return *selection;
}

VkSampleCountFlagBits choose_msaa_samples(const vlk::PhysicalDevice& physical_device, uint32_t requested) {
    const VkPhysicalDeviceLimits limits = physical_device.get_properties().limits;
    const VkSampleCountFlags supported = limits.framebufferColorSampleCounts & limits.framebufferDepthSampleCounts;
    uint32_t samples = std::bit_floor(std::max(requested, 1u));
    while ((supported & samples) == 0) {
        samples >>= 1;
    }

    std::println("[VKR] MSAA samples: {}", samples);
    return static_cast<VkSampleCountFlagBits>(samples);
}

vlk::Device create_device(const DeviceSelection& selection) {
    const float queue_priority = 1.0f;
    const VkDeviceQueueCreateInfo queue_create_info = {
        .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
        .queueFamilyIndex = selection.queue_family_index,
        .queueCount = 1,
        .pQueuePriorities = &queue_priority
    };

    VkPhysicalDeviceVulkan13Features vlk13_features = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES,
        .synchronization2 = VK_TRUE,
        .dynamicRendering = VK_TRUE
    };
    const VkPhysicalDeviceFeatures2 features = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,
        .pNext = &vlk13_features,
        .features = { .depthClamp = VK_TRUE }
    };

    return { selection.physical_device, std::span{ &queue_create_info, 1 }, std::span{ required_device_extensions }, &features };
}

// Omitted access masks mean no memory access needs to be made available or visible.
struct ImageTransition {
    VkImage image;
    VkImageAspectFlags aspect;
    VkImageLayout old_layout;
    VkImageLayout new_layout;
    VkPipelineStageFlags2 src_stage;
    VkAccessFlags2 src_access;
    VkPipelineStageFlags2 dst_stage;
    VkAccessFlags2 dst_access;
    uint32_t base_mip_level = 0;
    uint32_t mip_level_count = VK_REMAINING_MIP_LEVELS;
};

void transition_image_layout(VkCommandBuffer cmd_buffer, const ImageTransition& transition) {
    const VkImageMemoryBarrier2 barrier = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
        .srcStageMask = transition.src_stage,
        .srcAccessMask = transition.src_access,
        .dstStageMask = transition.dst_stage,
        .dstAccessMask = transition.dst_access,
        .oldLayout = transition.old_layout,
        .newLayout = transition.new_layout,
        .image = transition.image,
        .subresourceRange = { transition.aspect, transition.base_mip_level, transition.mip_level_count, 0, VK_REMAINING_ARRAY_LAYERS }
    };
    const VkDependencyInfo deps_info = {
        .sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
        .imageMemoryBarrierCount = 1,
        .pImageMemoryBarriers = &barrier
    };
    vkCmdPipelineBarrier2(cmd_buffer, &deps_info);
}

void set_viewport_and_scissor(VkCommandBuffer cmd_buffer, VkExtent2D extent) {
    const VkViewport viewport = { 0.0f, 0.0f, static_cast<float>(extent.width), static_cast<float>(extent.height), 0.0f, 1.0f };
    vkCmdSetViewport(cmd_buffer, 0, 1, &viewport);
    const VkRect2D scissor = { { 0, 0 }, extent };
    vkCmdSetScissor(cmd_buffer, 0, 1, &scissor);
}

VkExtent2D bloom_base_extent(VkExtent2D frame_extent) {
    return { std::max(frame_extent.width / 2, 1u), std::max(frame_extent.height / 2, 1u) };
}

uint32_t bloom_mip_level_count(VkExtent2D base_extent) {
    uint32_t levels = 1;
    uint32_t short_side = std::min(base_extent.width, base_extent.height);
    while (short_side / 2 >= BLOOM_MIN_MIP_SIZE && levels < MAX_BLOOM_MIP_LEVELS) {
        short_side /= 2;
        ++levels;
    }
    return levels;
}

VkExtent2D mip_extent(VkExtent2D base_extent, uint32_t mip_level) {
    return { std::max(base_extent.width >> mip_level, 1u), std::max(base_extent.height >> mip_level, 1u) };
}

glm::vec2 texel_size(VkExtent2D extent) {
    return { 1.0f / static_cast<float>(extent.width), 1.0f / static_cast<float>(extent.height) };
}

constexpr VkDeviceSize CAPTURE_BYTES_PER_PIXEL = 4;

// Copies a rendered swapchain image into buffer and leaves the image ready to present. The host may
// read the buffer once the submission's fence has signaled.
void record_image_readback(VkCommandBuffer cmd_buffer, VkImage image, VkExtent2D extent, VkBuffer buffer) {
    transition_image_layout(cmd_buffer, {
        .image = image,
        .aspect = VK_IMAGE_ASPECT_COLOR_BIT,
        .old_layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
        .new_layout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
        .src_stage = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
        .src_access = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
        .dst_stage = VK_PIPELINE_STAGE_2_COPY_BIT,
        .dst_access = VK_ACCESS_2_TRANSFER_READ_BIT
    });

    const VkBufferImageCopy region = {
        .bufferOffset = 0,
        .bufferRowLength = 0,
        .bufferImageHeight = 0,
        .imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 },
        .imageOffset = { 0, 0, 0 },
        .imageExtent = { extent.width, extent.height, 1 }
    };
    vkCmdCopyImageToBuffer(cmd_buffer, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, buffer, 1, &region);

    const VkMemoryBarrier2 host_read_barrier = {
        .sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2,
        .srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT,
        .srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT,
        .dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT,
        .dstAccessMask = VK_ACCESS_2_HOST_READ_BIT
    };
    const VkDependencyInfo deps_info = {
        .sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
        .memoryBarrierCount = 1,
        .pMemoryBarriers = &host_read_barrier
    };
    vkCmdPipelineBarrier2(cmd_buffer, &deps_info);

    transition_image_layout(cmd_buffer, {
        .image = image,
        .aspect = VK_IMAGE_ASPECT_COLOR_BIT,
        .old_layout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
        .new_layout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
        .src_stage = VK_PIPELINE_STAGE_2_COPY_BIT,
        .dst_stage = VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT
    });
}

CapturedImage read_captured_image(const vlk::Buffer& buffer, VkExtent2D extent, VkFormat format) {
    CapturedImage image{
        .extent = { extent.width, extent.height },
        .pixels = std::vector<std::uint8_t>(static_cast<std::size_t>(buffer.get_size()))
    };
    buffer.copy_allocation_to_memory(image.pixels.data(), image.pixels.size());

    switch (format) {
    case VK_FORMAT_R8G8B8A8_SRGB:
    case VK_FORMAT_R8G8B8A8_UNORM:
        break;
    case VK_FORMAT_B8G8R8A8_SRGB:
    case VK_FORMAT_B8G8R8A8_UNORM:
        for (std::size_t i = 0; i < image.pixels.size(); i += CAPTURE_BYTES_PER_PIXEL) {
            std::swap(image.pixels[i], image.pixels[i + 2]);
        }
        break;
    default:
        throw std::runtime_error{ "Capturing does not support the swapchain format." };
    }

    return image;
}

// Right-handed view space looking down -Z, Vulkan clip space (Y down), reverse-Z with an infinite
// far plane: depth is 1 at the near plane and approaches 0 at infinity.
glm::mat4 make_projection(const Camera& camera, VkExtent2D extent) {
    const float focal_length = 1.0f / std::tan(camera.vertical_fov_radians * 0.5f);
    const float aspect_ratio = static_cast<float>(extent.width) / static_cast<float>(extent.height);

    glm::mat4 projection{ 0.0f };
    projection[0][0] = focal_length / aspect_ratio;
    projection[1][1] = -focal_length;
    projection[2][3] = -1.0f;
    projection[3][2] = camera.near_plane;
    return projection;
}

// Matches the std140 layout of ShadowView in the shader.
struct alignas(16) GpuShadowView {
    glm::mat4 view_projection;
    // How far a receiver moves along its normal before it looks up its depth, in world units.
    float normal_offset;
};
static_assert(sizeof(GpuShadowView) == 80);

// The layers of the shadow map, each rendered from its own view.
struct ShadowViews {
    std::array<GpuShadowView, MAX_SHADOW_VIEWS> views{};
    uint32_t count = 0;
    // The sun's cascades are the first views.
    uint32_t sun_cascade_count = 0;
};

// An orthographic view along the light that covers the bounding sphere of the camera frustum's slice
// from the near plane to shadow_distance. The sphere's size depends only on the lens, not on where the
// camera looks, and its center moves in whole shadow map texels, so a shadow's edge stays on the same
// texels while the camera moves or turns.
GpuShadowView fit_directional_shadow_view(const Camera& camera,
                                          VkExtent2D extent,
                                          glm::vec3 light_direction,
                                          float shadow_distance,
                                          uint32_t shadow_map_size) {
    const float near_distance = camera.near_plane;
    const float far_distance = shadow_distance;
    const float tan_half_fov = std::tan(camera.vertical_fov_radians * 0.5f);
    const float aspect_ratio = static_cast<float>(extent.width) / static_cast<float>(extent.height);
    // Squared tangent of the angle between the view axis and the frustum's corner edges.
    const float corner_k = tan_half_fov * tan_half_fov * (1.0f + aspect_ratio * aspect_ratio);

    // The point on the view axis as far from the near corners as from the far ones; a wide lens moves it
    // beyond the far plane, where the far corners alone set the sphere.
    const float center_distance = std::min(0.5f * (far_distance + near_distance) * (1.0f + corner_k), far_distance);
    const float radius = std::sqrt((far_distance - center_distance) * (far_distance - center_distance) +
                                   far_distance * far_distance * corner_k);

    const glm::mat4 camera_to_world = glm::inverse(camera.view);
    const glm::vec3 camera_forward = -glm::vec3{ camera_to_world[2] };
    const glm::vec3 center = glm::vec3{ camera_to_world[3] } + camera_forward * center_distance;

    const glm::vec3 up = std::abs(light_direction.y) < 0.99f ? glm::vec3{ 0.0f, 1.0f, 0.0f } : glm::vec3{ 0.0f, 0.0f, -1.0f };
    const glm::mat4 light_rotation = glm::lookAt(glm::vec3{ 0.0f }, light_direction, up);

    const float texel_size = 2.0f * radius / static_cast<float>(shadow_map_size);
    glm::vec3 light_space_center = light_rotation * glm::vec4{ center, 1.0f };
    light_space_center.x = std::floor(light_space_center.x / texel_size) * texel_size;
    light_space_center.y = std::floor(light_space_center.y / texel_size) * texel_size;
    const glm::mat4 light_view = glm::translate(glm::mat4{ 1.0f }, -light_space_center) * light_rotation;

    // Depth 0 is the sphere's side towards the light. Casters between the light and the sphere would be
    // clipped; the shadow pipeline clamps their depth to 0 instead, so they still cast shadows. Y is
    // flipped like the camera's projection, so the same faces are front-facing.
    glm::mat4 projection = glm::orthoRH_ZO(-radius, radius, -radius, radius, -radius, radius);
    projection[1][1] = -projection[1][1];
    return { .view_projection = projection * light_view, .normal_offset = SHADOW_NORMAL_OFFSET_TEXELS * texel_size };
}

ShadowViews make_shadow_views(const FrameDesc& frame, VkExtent2D extent, uint32_t shadow_map_size) {
    ShadowViews views;
    if (frame.sun.casts_shadows) {
        const CelestialLight& sun = frame.sun;
        views.views[0] = fit_directional_shadow_view(frame.camera, extent, glm::normalize(sun.light.direction), sun.shadow_distance, shadow_map_size);
        views.count = SUN_CASCADE_COUNT;
        views.sun_cascade_count = SUN_CASCADE_COUNT;
    }
    return views;
}

// Matches the std140 layout of FrameUniforms in the shader: each float3 starts on a 16-byte boundary.
struct FrameUniforms {
    glm::mat4 view_projection;
    glm::mat4 inverse_view_projection;
    alignas(16) glm::vec3 camera_position;
    alignas(16) glm::vec3 sun_direction;
    float sun_angular_radius;
    alignas(16) glm::vec3 sun_irradiance;
    alignas(16) glm::vec3 sun_disk_radiance;
    alignas(16) glm::vec3 sun_glow_radiance;
    float sun_glow_angular_radius;
    alignas(16) glm::vec3 sky_zenith_radiance;
    alignas(16) glm::vec3 sky_horizon_radiance;
    alignas(16) glm::vec3 ground_radiance;
    alignas(16) glm::vec3 ambient_irradiance_up;
    alignas(16) glm::vec3 ambient_irradiance_side;
    alignas(16) glm::vec3 ambient_irradiance_down;
    alignas(16) std::array<GpuShadowView, MAX_SHADOW_VIEWS> shadow_views;
    uint32_t sun_shadow_cascade_count;
    uint32_t local_light_count;
};

// Must match sky_gradient() in shaders/modules/sky_lighting.slang.
double sky_gradient(SkyGradient gradient, double y) {
    switch (gradient) {
    case SkyGradient::SquareRoot:
        return std::sqrt(y);
    case SkyGradient::Linear:
        return y;
    case SkyGradient::Cubic:
        break;
    }

    const double below_zenith = 1.0 - y;
    return 1.0 - below_zenith * below_zenith * below_zenith;
}

// A sky with radiance horizon + (zenith - horizon) * t(y), y = sin(elevation), gives a surface facing up
// the irradiance pi * (horizon + (zenith - horizon) * up) and a surface facing sideways the irradiance
// pi * (horizon / 2 + (zenith - horizon) * side), where
//   up = 2 * integral of t(y) * y dy over [0, 1]
//   side = 2 / pi * integral of t(y) * sqrt(1 - y^2) dy over [0, 1].
struct SkyGradientIntegrals {
    float up;
    float side;
};

SkyGradientIntegrals integrate_sky_gradient(SkyGradient gradient) {
    constexpr int steps = 4096;
    double up = 0.0;
    double side = 0.0;
    for (int step = 0; step < steps; ++step) {
        const double y = (step + 0.5) / steps;
        const double t = sky_gradient(gradient, y);
        up += t * y;
        side += t * std::sqrt(1.0 - y * y);
    }

    return { .up = static_cast<float>(2.0 * up / steps),
             .side = static_cast<float>(2.0 / std::numbers::pi * side / steps) };
}

// Spreads the light's irradiance evenly over its disk, whose solid angle is 4 pi sin^2(r / 2).
glm::vec3 disk_radiance(const CelestialLight& light) {
    if (light.angular_radius <= 0.0f) {
        return glm::vec3(0.0f);
    }

    const float sin_half_radius = std::sin(0.5f * light.angular_radius);
    const float solid_angle = 4.0f * std::numbers::pi_v<float> * sin_half_radius * sin_half_radius;
    return light.light.color * light.light.intensity / solid_angle;
}

FrameUniforms make_frame_uniforms(const FrameDesc& frame,
                                  VkExtent2D extent,
                                  SkyGradientIntegrals sky_integrals,
                                  const ShadowViews& shadow_views) {
    constexpr float pi = std::numbers::pi_v<float>;
    const Sky& sky = frame.sky;
    const DirectionalLight& sun = frame.sun.light;
    const glm::vec3 sun_direction = glm::normalize(sun.direction);
    const glm::vec3 sun_irradiance = sun.color * sun.intensity;

    const glm::vec3 sky_gradient_range = sky.zenith_radiance - sky.horizon_radiance;
    const glm::vec3 sky_irradiance_up = pi * (sky.horizon_radiance + sky_gradient_range * sky_integrals.up);
    const glm::vec3 sky_irradiance_side = pi * (0.5f * sky.horizon_radiance + sky_gradient_range * sky_integrals.side);

    // The ground is lit by the whole sky and, as long as there are no shadows, by the sun everywhere.
    const glm::vec3 ground_irradiance = sky_irradiance_up + sun_irradiance * std::max(-sun_direction.y, 0.0f);
    const glm::vec3 ground_radiance = sky.ground_albedo * ground_irradiance / pi;

    const glm::mat4 view_projection = make_projection(frame.camera, extent) * frame.camera.view;
    return {
        .view_projection = view_projection,
        .inverse_view_projection = glm::inverse(view_projection),
        .camera_position = glm::vec3{ glm::inverse(frame.camera.view)[3] },
        .sun_direction = sun_direction,
        .sun_angular_radius = std::max(frame.sun.angular_radius, 0.0f),
        .sun_irradiance = sun_irradiance,
        .sun_disk_radiance = disk_radiance(frame.sun),
        .sun_glow_radiance = frame.sun.glow_radiance,
        .sun_glow_angular_radius = frame.sun.glow_angular_radius,
        .sky_zenith_radiance = sky.zenith_radiance,
        .sky_horizon_radiance = sky.horizon_radiance,
        .ground_radiance = ground_radiance,
        .ambient_irradiance_up = sky_irradiance_up,
        .ambient_irradiance_side = sky_irradiance_side + 0.5f * pi * ground_radiance,
        .ambient_irradiance_down = pi * ground_radiance,
        .shadow_views = shadow_views.views,
        .sun_shadow_cascade_count = shadow_views.sun_cascade_count,
        .local_light_count = static_cast<uint32_t>(frame.point_lights.size() + frame.spot_lights.size())
    };
}

// GpuDrawData, GpuMaterial and GpuLocalLight match the std430 layouts of DrawData, Material and
// LocalLight in the shader: a struct's array stride is rounded up to its largest member alignment,
// 16 bytes for float3/float4x4.
struct alignas(16) GpuDrawData {
    glm::mat4 model;
    uint32_t material_index;
};
static_assert(sizeof(GpuDrawData) == 80);

struct alignas(16) GpuMaterial {
    glm::vec3 base_color;
    float roughness;
    glm::vec3 emissive;
    float metallic;
};
static_assert(sizeof(GpuMaterial) == 32);

struct alignas(16) GpuLocalLight {
    glm::vec3 position;
    float inverse_range_squared;
    glm::vec3 intensity;
    float cone_scale;
    glm::vec3 direction;
    float cone_offset;
};
static_assert(sizeof(GpuLocalLight) == 48);

constexpr uint32_t FRAME_UNIFORMS_BINDING = 0;
constexpr uint32_t DRAW_DATA_BINDING = 1;
constexpr uint32_t MATERIALS_BINDING = 2;
constexpr uint32_t SHADOW_MAP_BINDING = 3;
constexpr uint32_t LOCAL_LIGHTS_BINDING = 4;

const std::array desc_set_layout_bindings = {
    VkDescriptorSetLayoutBinding{
        .binding = FRAME_UNIFORMS_BINDING,
        .descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
        .descriptorCount = 1,
        .stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT
    },
    VkDescriptorSetLayoutBinding{
        .binding = DRAW_DATA_BINDING,
        .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
        .descriptorCount = 1,
        .stageFlags = VK_SHADER_STAGE_VERTEX_BIT
    },
    VkDescriptorSetLayoutBinding{
        .binding = MATERIALS_BINDING,
        .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
        .descriptorCount = 1,
        .stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT
    },
    VkDescriptorSetLayoutBinding{
        .binding = SHADOW_MAP_BINDING,
        .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
        .descriptorCount = 1,
        .stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT
    },
    VkDescriptorSetLayoutBinding{
        .binding = LOCAL_LIGHTS_BINDING,
        .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
        .descriptorCount = 1,
        .stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT
    }
};

constexpr uint32_t HDR_IMAGE_BINDING = 0;
constexpr uint32_t BLOOM_IMAGE_BINDING = 1;

const std::array tonemap_desc_set_layout_bindings = {
    VkDescriptorSetLayoutBinding{
        .binding = HDR_IMAGE_BINDING,
        .descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,
        .descriptorCount = 1,
        .stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT
    },
    VkDescriptorSetLayoutBinding{
        .binding = BLOOM_IMAGE_BINDING,
        .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
        .descriptorCount = 1,
        .stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT
    }
};

struct TonemapPushConstants {
    glm::vec2 inverse_extent;
    glm::vec2 bloom_texel_size;
    float exposure;
    float bloom_strength;
};

const VkPushConstantRange tonemap_push_constant_range = {
    .stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT,
    .offset = 0,
    .size = sizeof(TonemapPushConstants)
};

constexpr uint32_t BLOOM_SOURCE_BINDING = 0;

const std::array bloom_desc_set_layout_bindings = {
    VkDescriptorSetLayoutBinding{
        .binding = BLOOM_SOURCE_BINDING,
        .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
        .descriptorCount = 1,
        .stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT
    }
};

struct BloomPushConstants {
    glm::vec2 source_texel_size;
    glm::vec2 target_texel_size;
    uint32_t karis_average = 0;
    float upsample_weight = 0.0f;
};

const VkPushConstantRange bloom_push_constant_range = {
    .stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT,
    .offset = 0,
    .size = sizeof(BloomPushConstants)
};

struct ShadowPassPushConstants {
    uint32_t shadow_view_index;
};

const VkPushConstantRange shadow_pass_push_constant_range = {
    .stageFlags = VK_SHADER_STAGE_VERTEX_BIT,
    .offset = 0,
    .size = sizeof(ShadowPassPushConstants)
};

const VkVertexInputBindingDescription vertex_binding_description = {
    .binding = 0,
    .stride = sizeof(Vertex),
    .inputRate = VK_VERTEX_INPUT_RATE_VERTEX
};

// The shadow pass reads only the first: the position.
const std::array vertex_attribute_descriptions = {
    VkVertexInputAttributeDescription{
        .location = 0,
        .binding = 0,
        .format = VK_FORMAT_R32G32B32_SFLOAT,
        .offset = offsetof(Vertex, position)
    },
    VkVertexInputAttributeDescription{
        .location = 1,
        .binding = 0,
        .format = VK_FORMAT_R32G32B32_SFLOAT,
        .offset = offsetof(Vertex, normal)
    }
};

// One bloom set per pass source: the HDR image, then each bloom mip.
constexpr uint32_t MAX_BLOOM_DESCRIPTOR_SETS = MAX_BLOOM_MIP_LEVELS + 1;

// One set per frame in flight for the scene pass, one tonemap set and the bloom sets.
constexpr uint32_t MAX_DESCRIPTOR_SETS = NUM_FRAMES_IN_FLIGHT + 1 + MAX_BLOOM_DESCRIPTOR_SETS;

const std::array descriptor_pool_sizes = {
    VkDescriptorPoolSize{ .type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, .descriptorCount = NUM_FRAMES_IN_FLIGHT },
    VkDescriptorPoolSize{ .type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, .descriptorCount = 3 * NUM_FRAMES_IN_FLIGHT },
    VkDescriptorPoolSize{ .type = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, .descriptorCount = 1 },
    VkDescriptorPoolSize{ .type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, .descriptorCount = NUM_FRAMES_IN_FLIGHT + 1 + MAX_BLOOM_DESCRIPTOR_SETS }
};

constexpr uint32_t SKY_GRADIENT_CONSTANT_ID = 0;

// The VkSpecializationInfo from info() points into this object, which must stay alive until the
// pipeline is created.
struct SkyGradientSpecialization {
    int32_t sky_gradient;
    VkSpecializationMapEntry entry{
        .constantID = SKY_GRADIENT_CONSTANT_ID,
        .offset = 0,
        .size = sizeof(int32_t)
    };

    VkSpecializationInfo info() const noexcept {
        return { .mapEntryCount = 1, .pMapEntries = &entry, .dataSize = sizeof(sky_gradient), .pData = &sky_gradient };
    }
};

std::array<VkPipelineShaderStageCreateInfo, 2> make_shader_stages(VkShaderModule shader_module,
                                                                  const VkSpecializationInfo* fragment_specialization = nullptr) {
    return {
        VkPipelineShaderStageCreateInfo{
            .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
            .stage = VK_SHADER_STAGE_VERTEX_BIT,
            .module = shader_module,
            .pName = "vert_main"
        },
        VkPipelineShaderStageCreateInfo{
            .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
            .stage = VK_SHADER_STAGE_FRAGMENT_BIT,
            .module = shader_module,
            .pName = "frag_main",
            .pSpecializationInfo = fragment_specialization
        }
    };
}

struct GpuMesh {
    vlk::Buffer vertex_buffer;
    vlk::Buffer index_buffer;
    uint32_t index_count;
};

}

struct Renderer::Impl final :
    NonCopyable {
public:
    explicit Impl(const RendererDesc& desc);

    ~Impl();

    void resize(glm::uvec2 extent) noexcept;

    MeshHandle create_mesh(std::span<const Vertex> vertices, std::span<const std::uint32_t> indices);

    MaterialHandle create_material(const Material& material);

    void render(const FrameDesc& frame);

    std::optional<CapturedImage> render_and_capture(const FrameDesc& frame);
private:
    bool render_frame(const FrameDesc& frame, CapturedImage* capture);
    VkSurfaceFormatKHR choose_swapchain_surface_format();
    bool recreate_swapchain();
    void create_render_targets();
    vlk::Pipeline create_opaque_pipeline() const;
    vlk::Pipeline create_shadow_pipeline() const;
    vlk::Pipeline create_sky_pipeline() const;
    vlk::Pipeline create_tonemap_pipeline() const;
    vlk::Pipeline create_bloom_pipeline(std::span<const uint32_t> spirv, bool premultiplied_alpha_blend) const;
    vlk::Buffer create_draw_buffer(uint32_t capacity) const;
    void write_descriptor_set(uint32_t frame_index) const;
    void write_render_target_descriptor_sets() const;
    void upload_draw_data(std::span<const Draw> draws);
    void upload_local_lights(std::span<const PointLight> point_lights, std::span<const SpotLight> spot_lights);
    void upload_to_buffer(const vlk::Buffer& dst_buffer, const void* data, VkDeviceSize size, VkDeviceSize dst_offset = 0);
    void record_cmd_buffer(const vlk::CommandBuffer& cmd_buffer,
                           VkImage image,
                           VkImageView image_view,
                           VkDescriptorSet desc_set,
                           const FrameDesc& frame,
                           uint32_t shadow_view_count,
                           const vlk::Buffer* readback_buffer);
    void record_shadow_pass(const vlk::CommandBuffer& cmd_buffer,
                            VkDescriptorSet desc_set,
                            std::span<const Draw> draws,
                            uint32_t shadow_view_count) const;
    void record_draws(const vlk::CommandBuffer& cmd_buffer, std::span<const Draw> draws) const;
    void record_bloom(const vlk::CommandBuffer& cmd_buffer) const;

    VkExtent2D window_extent_;
    SkyGradient sky_gradient_;
    uint32_t shadow_map_size_;
    SkyGradientIntegrals sky_gradient_integrals_;
    vlk::Instance vk_instance_;
    vlk::Surface vk_surface_;
    DeviceSelection vk_device_selection_;
    VkSampleCountFlagBits msaa_samples_;
    vlk::Device vk_device_;
    vlk::Queue vk_queue_;
    vlk::CommandPool vk_staging_cmd_pool_;
    vlk::CommandPool vk_cmd_pool_;
    vlk::MemoryAllocator vk_memory_allocator_;
    VkSurfaceFormatKHR vk_surface_format_;
    vlk::Swapchain vk_swapchain_;
    std::optional<vlk::Image> vk_depth_image_;
    // Without MSAA the scene pass renders straight into the HDR image and this stays empty.
    std::optional<vlk::Image> vk_msaa_color_image_;
    std::optional<vlk::Image> vk_hdr_image_;
    VkExtent2D bloom_base_extent_{};
    uint32_t bloom_mip_levels_ = 0;
    std::optional<vlk::Image> vk_bloom_image_;
    vlk::Sampler vk_bloom_sampler_;
    // Shared by the frames in flight; one layer per shadow view.
    vlk::Image vk_shadow_map_;
    vlk::Sampler vk_shadow_sampler_;
    vlk::DescriptorSetLayout vk_desc_set_layout_;
    vlk::PipelineLayout vk_scene_pipeline_layout_;
    vlk::PipelineLayout vk_shadow_pipeline_layout_;
    vlk::Pipeline vk_opaque_pipeline_;
    vlk::Pipeline vk_shadow_pipeline_;
    vlk::Pipeline vk_sky_pipeline_;
    vlk::DescriptorSetLayout vk_tonemap_desc_set_layout_;
    vlk::PipelineLayout vk_tonemap_pipeline_layout_;
    vlk::Pipeline vk_tonemap_pipeline_;
    vlk::DescriptorSetLayout vk_bloom_desc_set_layout_;
    vlk::PipelineLayout vk_bloom_pipeline_layout_;
    vlk::Pipeline vk_bloom_downsample_pipeline_;
    vlk::Pipeline vk_bloom_upsample_pipeline_;
    std::vector<GpuMesh> meshes_;
    vlk::Buffer vk_material_buffer_;
    uint32_t material_count_ = 0;
    std::vector<vlk::Buffer> vk_uniform_buffers_;
    std::vector<std::optional<vlk::Buffer>> vk_draw_buffers_;
    std::vector<vlk::Buffer> vk_local_light_buffers_;
    std::vector<vlk::CommandBuffer> vk_cmd_buffers_;
    std::vector<vlk::Fence> vk_draw_fences_;
    std::vector<vlk::Semaphore> vk_image_acquired_semaphores_;
    vlk::DescriptorPool vk_descriptor_pool_;
    std::vector<VkDescriptorSet> vk_desc_sets_;
    VkDescriptorSet vk_tonemap_desc_set_;
    // [0] reads the HDR image, [i + 1] bloom mip i.
    std::vector<VkDescriptorSet> vk_bloom_desc_sets_;
    uint32_t frame_index_ = 0;
    bool swapchain_out_of_date_ = false;
};

Renderer::Impl::Impl(const RendererDesc& desc) :
    window_extent_{ desc.extent.x, desc.extent.y },
    sky_gradient_{ desc.sky_gradient },
    shadow_map_size_{ desc.shadow_map_size },
    sky_gradient_integrals_{ integrate_sky_gradient(desc.sky_gradient) },
    vk_instance_{ create_instance(desc) },
    vk_surface_{ vk_instance_, desc.window },
    vk_device_selection_{ select_device(vk_instance_, vk_surface_) },
    msaa_samples_{ choose_msaa_samples(vk_device_selection_.physical_device, desc.msaa_samples) },
    vk_device_{ create_device(vk_device_selection_) },
    vk_queue_{ vk_device_.get_queue(vk_device_selection_.queue_family_index) },
    vk_staging_cmd_pool_{ vk_device_, VK_COMMAND_POOL_CREATE_TRANSIENT_BIT, vk_device_selection_.queue_family_index },
    vk_cmd_pool_{ vk_device_, VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, vk_device_selection_.queue_family_index },
    vk_memory_allocator_{ vk_instance_, vk_device_, VULKAN_API_VERSION },
    vk_surface_format_{ choose_swapchain_surface_format() },
    vk_swapchain_{ vk_device_, vk_surface_, vk_surface_format_, SWAPCHAIN_IMAGE_COUNT, window_extent_ },
    vk_bloom_sampler_{ vk_device_, vlk::SamplerDesc{} },
    vk_shadow_map_{ vk_memory_allocator_,
                    vk_device_,
                    SHADOW_MAP_FORMAT,
                    { shadow_map_size_, shadow_map_size_ },
                    VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                    VK_IMAGE_ASPECT_DEPTH_BIT,
                    1,
                    SUN_CASCADE_COUNT,
                    VK_IMAGE_VIEW_TYPE_2D_ARRAY },
    // A point is lit where its depth from the light is at most the stored depth. Linear filtering blends
    // the four nearest comparisons, the hardware's 2x2 percentage-closer filtering.
    vk_shadow_sampler_{ vk_device_, vlk::SamplerDesc{ .compare_op = VK_COMPARE_OP_LESS_OR_EQUAL } },
    vk_desc_set_layout_{ vk_device_, desc_set_layout_bindings },
    vk_scene_pipeline_layout_{ vk_device_, vk_desc_set_layout_ },
    vk_shadow_pipeline_layout_{ vk_device_, vk_desc_set_layout_, std::span{ &shadow_pass_push_constant_range, 1 } },
    vk_opaque_pipeline_{ create_opaque_pipeline() },
    vk_shadow_pipeline_{ create_shadow_pipeline() },
    vk_sky_pipeline_{ create_sky_pipeline() },
    vk_tonemap_desc_set_layout_{ vk_device_, tonemap_desc_set_layout_bindings },
    vk_tonemap_pipeline_layout_{ vk_device_, vk_tonemap_desc_set_layout_, std::span{ &tonemap_push_constant_range, 1 } },
    vk_tonemap_pipeline_{ create_tonemap_pipeline() },
    vk_bloom_desc_set_layout_{ vk_device_, bloom_desc_set_layout_bindings },
    vk_bloom_pipeline_layout_{ vk_device_, vk_bloom_desc_set_layout_, std::span{ &bloom_push_constant_range, 1 } },
    vk_bloom_downsample_pipeline_{ create_bloom_pipeline(shaders::bloom_downsample_spv, false) },
    vk_bloom_upsample_pipeline_{ create_bloom_pipeline(shaders::bloom_upsample_spv, true) },
    vk_material_buffer_{ vk_memory_allocator_,
                         MAX_MATERIALS * sizeof(GpuMaterial),
                         VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                         0 },
    vk_cmd_buffers_{ vk_cmd_pool_.allocate_command_buffers(NUM_FRAMES_IN_FLIGHT) },
    vk_descriptor_pool_{ vk_device_, MAX_DESCRIPTOR_SETS, descriptor_pool_sizes },
    vk_desc_sets_{ vk_descriptor_pool_.allocate_descriptor_sets(vk_desc_set_layout_, NUM_FRAMES_IN_FLIGHT) },
    vk_tonemap_desc_set_{ vk_descriptor_pool_.allocate_descriptor_sets(vk_tonemap_desc_set_layout_, 1)[0] },
    vk_bloom_desc_sets_{ vk_descriptor_pool_.allocate_descriptor_sets(vk_bloom_desc_set_layout_, MAX_BLOOM_DESCRIPTOR_SETS) }
{
    create_render_targets();
    write_render_target_descriptor_sets();

    vk_uniform_buffers_.reserve(NUM_FRAMES_IN_FLIGHT);
    vk_draw_buffers_.reserve(NUM_FRAMES_IN_FLIGHT);
    vk_local_light_buffers_.reserve(NUM_FRAMES_IN_FLIGHT);
    vk_image_acquired_semaphores_.reserve(NUM_FRAMES_IN_FLIGHT);
    vk_draw_fences_.reserve(NUM_FRAMES_IN_FLIGHT);
    for (uint32_t i = 0; i < NUM_FRAMES_IN_FLIGHT; ++i) {
        vk_uniform_buffers_.emplace_back(vk_memory_allocator_,
                                         static_cast<VkDeviceSize>(sizeof(FrameUniforms)),
                                         VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                                         VMA_ALLOCATION_CREATE_MAPPED_BIT | VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT);
        vk_draw_buffers_.emplace_back(create_draw_buffer(INITIAL_DRAW_CAPACITY));
        vk_local_light_buffers_.emplace_back(vk_memory_allocator_,
                                             MAX_LOCAL_LIGHTS * sizeof(GpuLocalLight),
                                             VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                                             VMA_ALLOCATION_CREATE_MAPPED_BIT | VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT);
        vk_image_acquired_semaphores_.emplace_back(vk_device_);
        vk_draw_fences_.emplace_back(vk_device_, true);
    }

    for (uint32_t i = 0; i < NUM_FRAMES_IN_FLIGHT; ++i) {
        write_descriptor_set(i);
    }
}

Renderer::Impl::~Impl() {
    vk_device_.wait_idle();

    vk_cmd_pool_.free_command_buffers(vk_cmd_buffers_);
}

void Renderer::Impl::resize(glm::uvec2 extent) noexcept {
    window_extent_ = { extent.x, extent.y };

    const VkExtent2D swapchain_extent = vk_swapchain_.get_extent();
    if (extent.x != swapchain_extent.width || extent.y != swapchain_extent.height) {
        swapchain_out_of_date_ = true;
    }
}

MeshHandle Renderer::Impl::create_mesh(std::span<const Vertex> vertices, std::span<const std::uint32_t> indices) {
    if (vertices.empty() || indices.empty()) {
        throw std::invalid_argument{ "Mesh needs at least one vertex and one index." };
    }

    GpuMesh mesh{
        .vertex_buffer = { vk_memory_allocator_, vertices.size_bytes(),
                           VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, 0 },
        .index_buffer = { vk_memory_allocator_, indices.size_bytes(),
                          VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, 0 },
        .index_count = static_cast<uint32_t>(indices.size())
    };
    upload_to_buffer(mesh.vertex_buffer, vertices.data(), vertices.size_bytes());
    upload_to_buffer(mesh.index_buffer, indices.data(), indices.size_bytes());

    meshes_.push_back(std::move(mesh));
    return { static_cast<std::uint32_t>(meshes_.size() - 1) };
}

MaterialHandle Renderer::Impl::create_material(const Material& material) {
    if (material_count_ == MAX_MATERIALS) {
        throw std::length_error{ "Material limit reached." };
    }

    const GpuMaterial gpu_material{
        .base_color = material.base_color,
        .roughness = material.roughness,
        .emissive = material.emissive,
        .metallic = material.metallic
    };
    upload_to_buffer(vk_material_buffer_, &gpu_material, sizeof(GpuMaterial), material_count_ * sizeof(GpuMaterial));

    return { material_count_++ };
}

void Renderer::Impl::render(const FrameDesc& frame) {
    render_frame(frame, nullptr);
}

std::optional<CapturedImage> Renderer::Impl::render_and_capture(const FrameDesc& frame) {
    if (!(vk_swapchain_.get_image_usage() & VK_IMAGE_USAGE_TRANSFER_SRC_BIT)) {
        throw std::runtime_error{ "The swapchain images cannot be copied, so frames cannot be captured." };
    }

    CapturedImage capture;
    if (!render_frame(frame, &capture)) {
        return std::nullopt;
    }

    return capture;
}

bool Renderer::Impl::render_frame(const FrameDesc& frame, CapturedImage* capture) {
    if (swapchain_out_of_date_ && !recreate_swapchain()) {
        return false;
    }

    vk_draw_fences_[frame_index_].wait();

    upload_draw_data(frame.draws);
    upload_local_lights(frame.point_lights, frame.spot_lights);

    auto next_image = vk_swapchain_.acquire_next_image(vk_image_acquired_semaphores_[frame_index_]);
    if (next_image.should_recreate_swapchain) {
        swapchain_out_of_date_ = true;
        return false;
    }

    const VkExtent2D extent = vk_swapchain_.get_extent();
    std::optional<vlk::Buffer> readback_buffer;
    if (capture) {
        readback_buffer.emplace(vk_memory_allocator_,
                                VkDeviceSize{ extent.width } * extent.height * CAPTURE_BYTES_PER_PIXEL,
                                VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT);
    }

    const ShadowViews shadow_views = make_shadow_views(frame, extent, shadow_map_size_);

    const auto& current_cmd_buffer = vk_cmd_buffers_[frame_index_];
    record_cmd_buffer(current_cmd_buffer,
                      next_image.image,
                      next_image.image_view,
                      vk_desc_sets_[frame_index_],
                      frame,
                      shadow_views.count,
                      readback_buffer ? &*readback_buffer : nullptr);

    const FrameUniforms uniforms = make_frame_uniforms(frame, extent, sky_gradient_integrals_, shadow_views);
    vk_uniform_buffers_[frame_index_].copy_memory_to_allocation(&uniforms, sizeof(FrameUniforms));

    vk_draw_fences_[frame_index_].reset();

    vk_queue_.submit(current_cmd_buffer,
                     &vk_image_acquired_semaphores_[frame_index_],
                     VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                     next_image.render_finished_semaphore,
                     &vk_draw_fences_[frame_index_]);

    if (vk_queue_.present(vk_swapchain_,
                          *next_image.render_finished_semaphore,
                          next_image.image_index)) {
        swapchain_out_of_date_ = true;
    }

    const uint32_t submitted_frame_index = frame_index_;
    frame_index_ = (frame_index_ + 1) % NUM_FRAMES_IN_FLIGHT;

    if (capture) {
        vk_draw_fences_[submitted_frame_index].wait();
        *capture = read_captured_image(*readback_buffer, extent, vk_surface_format_.format);
    }

    return true;
}

VkSurfaceFormatKHR Renderer::Impl::choose_swapchain_surface_format() {
    // Shaders write linear color; an *_SRGB swapchain format makes the hardware encode it for the display.
    constexpr std::array preferred_formats = { VK_FORMAT_B8G8R8A8_SRGB, VK_FORMAT_R8G8B8A8_SRGB };

    auto formats = vk_device_.get_physical_device().get_surface_formats(vk_surface_);
    for (VkFormat preferred : preferred_formats) {
        auto it = std::ranges::find_if(formats, [preferred](const VkSurfaceFormatKHR& format) {
            return format.format == preferred && format.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
        });
        if (it != formats.end()) {
            return *it;
        }
    }

    std::println(std::cerr, "Warning: no sRGB swapchain format available, colors will not be gamma-correct.");
    return formats[0];
}

bool Renderer::Impl::recreate_swapchain() {
    vk_device_.wait_idle();

    if (!vk_swapchain_.recreate(window_extent_)) {
        return false;
    }
    create_render_targets();
    write_render_target_descriptor_sets();

    swapchain_out_of_date_ = false;
    return true;
}

void Renderer::Impl::create_render_targets() {
    vk_depth_image_.emplace(vk_memory_allocator_,
                            vk_device_,
                            DEPTH_FORMAT,
                            vk_swapchain_.get_extent(),
                            VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
                            VK_IMAGE_ASPECT_DEPTH_BIT,
                            1,
                            1,
                            VK_IMAGE_VIEW_TYPE_2D,
                            msaa_samples_);
    if (msaa_samples_ != VK_SAMPLE_COUNT_1_BIT) {
        vk_msaa_color_image_.emplace(vk_memory_allocator_,
                                     vk_device_,
                                     HDR_COLOR_FORMAT,
                                     vk_swapchain_.get_extent(),
                                     VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
                                     VK_IMAGE_ASPECT_COLOR_BIT,
                                     1,
                                     1,
                                     VK_IMAGE_VIEW_TYPE_2D,
                                     msaa_samples_);
    }
    vk_hdr_image_.emplace(vk_memory_allocator_,
                          vk_device_,
                          HDR_COLOR_FORMAT,
                          vk_swapchain_.get_extent(),
                          VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                          VK_IMAGE_ASPECT_COLOR_BIT);

    bloom_base_extent_ = bloom_base_extent(vk_swapchain_.get_extent());
    bloom_mip_levels_ = bloom_mip_level_count(bloom_base_extent_);
    vk_bloom_image_.emplace(vk_memory_allocator_,
                            vk_device_,
                            HDR_COLOR_FORMAT,
                            bloom_base_extent_,
                            VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                            VK_IMAGE_ASPECT_COLOR_BIT,
                            bloom_mip_levels_);
}

vlk::Pipeline Renderer::Impl::create_opaque_pipeline() const {
    const vlk::ShaderModule shader_module{ vk_device_, shaders::opaque_spv };
    const SkyGradientSpecialization specialization{ static_cast<int32_t>(sky_gradient_) };
    const VkSpecializationInfo specialization_info = specialization.info();
    const auto stages = make_shader_stages(shader_module, &specialization_info);

    return { vk_device_,
             vk_scene_pipeline_layout_,
             vlk::GraphicsPipelineDesc{
                 .stages = stages,
                 .vertex_bindings = { &vertex_binding_description, 1 },
                 .vertex_attributes = vertex_attribute_descriptions,
                 .color_attachment_format = HDR_COLOR_FORMAT,
                 .depth_attachment_format = DEPTH_FORMAT,
                 .depth_compare_op = VK_COMPARE_OP_GREATER,
                 .samples = msaa_samples_
             } };
}

vlk::Pipeline Renderer::Impl::create_shadow_pipeline() const {
    const vlk::ShaderModule shader_module{ vk_device_, shaders::shadow_spv };
    const VkPipelineShaderStageCreateInfo vertex_stage = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
        .stage = VK_SHADER_STAGE_VERTEX_BIT,
        .module = shader_module,
        .pName = "vert_main"
    };

    return { vk_device_,
             vk_shadow_pipeline_layout_,
             vlk::GraphicsPipelineDesc{
                 .stages = { &vertex_stage, 1 },
                 .vertex_bindings = { &vertex_binding_description, 1 },
                 .vertex_attributes = { &vertex_attribute_descriptions[0], 1 },
                 .depth_attachment_format = SHADOW_MAP_FORMAT,
                 .depth_compare_op = VK_COMPARE_OP_LESS,
                 .depth_clamp = true,
                 .depth_bias_constant = SHADOW_DEPTH_BIAS_CONSTANT,
                 .depth_bias_slope = SHADOW_DEPTH_BIAS_SLOPE
             } };
}

// The sky triangle lies at the far depth, so it passes the depth test only where no opaque draw wrote
// depth.
vlk::Pipeline Renderer::Impl::create_sky_pipeline() const {
    const vlk::ShaderModule shader_module{ vk_device_, shaders::sky_spv };
    const SkyGradientSpecialization specialization{ static_cast<int32_t>(sky_gradient_) };
    const VkSpecializationInfo specialization_info = specialization.info();
    const auto stages = make_shader_stages(shader_module, &specialization_info);

    return { vk_device_,
             vk_scene_pipeline_layout_,
             vlk::GraphicsPipelineDesc{
                 .stages = stages,
                 .cull_mode = VK_CULL_MODE_NONE,
                 .color_attachment_format = HDR_COLOR_FORMAT,
                 .depth_attachment_format = DEPTH_FORMAT,
                 .depth_compare_op = VK_COMPARE_OP_GREATER_OR_EQUAL,
                 .depth_write = false,
                 .samples = msaa_samples_
             } };
}

vlk::Pipeline Renderer::Impl::create_tonemap_pipeline() const {
    const vlk::ShaderModule shader_module{ vk_device_, shaders::tonemap_spv };
    const auto stages = make_shader_stages(shader_module);

    return { vk_device_,
             vk_tonemap_pipeline_layout_,
             vlk::GraphicsPipelineDesc{
                 .stages = stages,
                 .cull_mode = VK_CULL_MODE_NONE,
                 .color_attachment_format = vk_surface_format_.format
             } };
}

vlk::Pipeline Renderer::Impl::create_bloom_pipeline(std::span<const uint32_t> spirv, bool premultiplied_alpha_blend) const {
    const vlk::ShaderModule shader_module{ vk_device_, spirv };
    const auto stages = make_shader_stages(shader_module);

    return { vk_device_,
             vk_bloom_pipeline_layout_,
             vlk::GraphicsPipelineDesc{
                 .stages = stages,
                 .cull_mode = VK_CULL_MODE_NONE,
                 .color_attachment_format = HDR_COLOR_FORMAT,
                 .premultiplied_alpha_blend = premultiplied_alpha_blend
             } };
}

vlk::Buffer Renderer::Impl::create_draw_buffer(uint32_t capacity) const {
    return { vk_memory_allocator_,
             capacity * sizeof(GpuDrawData),
             VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
             VMA_ALLOCATION_CREATE_MAPPED_BIT | VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT };
}

void Renderer::Impl::write_descriptor_set(uint32_t frame_index) const {
    const VkDescriptorBufferInfo frame_uniforms_info = {
        .buffer = vk_uniform_buffers_[frame_index],
        .offset = 0,
        .range = VK_WHOLE_SIZE
    };
    const VkDescriptorBufferInfo draw_data_info = {
        .buffer = *vk_draw_buffers_[frame_index],
        .offset = 0,
        .range = VK_WHOLE_SIZE
    };
    const VkDescriptorBufferInfo materials_info = {
        .buffer = vk_material_buffer_,
        .offset = 0,
        .range = VK_WHOLE_SIZE
    };

    const VkDescriptorBufferInfo local_lights_info = {
        .buffer = vk_local_light_buffers_[frame_index],
        .offset = 0,
        .range = VK_WHOLE_SIZE
    };

    const VkDescriptorImageInfo shadow_map_info = {
        .sampler = vk_shadow_sampler_,
        .imageView = vk_shadow_map_.get_view(),
        .imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
    };

    const VkDescriptorSet desc_set = vk_desc_sets_[frame_index];
    const std::array writes = {
        VkWriteDescriptorSet{
            .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
            .dstSet = desc_set,
            .dstBinding = FRAME_UNIFORMS_BINDING,
            .descriptorCount = 1,
            .descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
            .pBufferInfo = &frame_uniforms_info
        },
        VkWriteDescriptorSet{
            .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
            .dstSet = desc_set,
            .dstBinding = DRAW_DATA_BINDING,
            .descriptorCount = 1,
            .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
            .pBufferInfo = &draw_data_info
        },
        VkWriteDescriptorSet{
            .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
            .dstSet = desc_set,
            .dstBinding = MATERIALS_BINDING,
            .descriptorCount = 1,
            .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
            .pBufferInfo = &materials_info
        },
        VkWriteDescriptorSet{
            .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
            .dstSet = desc_set,
            .dstBinding = SHADOW_MAP_BINDING,
            .descriptorCount = 1,
            .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
            .pImageInfo = &shadow_map_info
        },
        VkWriteDescriptorSet{
            .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
            .dstSet = desc_set,
            .dstBinding = LOCAL_LIGHTS_BINDING,
            .descriptorCount = 1,
            .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
            .pBufferInfo = &local_lights_info
        }
    };
    vkUpdateDescriptorSets(vk_device_, static_cast<uint32_t>(writes.size()), writes.data(), 0, nullptr);
}

// The render targets are recreated with the swapchain, after the device is idle, so no command buffer
// that uses these sets is still pending when they are updated.
void Renderer::Impl::write_render_target_descriptor_sets() const {
    const auto sampled_image_info = [this](VkImageView view) {
        return VkDescriptorImageInfo{
            .sampler = vk_bloom_sampler_,
            .imageView = view,
            .imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
        };
    };

    std::vector<VkDescriptorImageInfo> bloom_source_infos;
    bloom_source_infos.push_back(sampled_image_info(vk_hdr_image_->get_view()));
    for (uint32_t mip_level = 0; mip_level < bloom_mip_levels_; ++mip_level) {
        bloom_source_infos.push_back(sampled_image_info(vk_bloom_image_->get_view(mip_level)));
    }
    const VkDescriptorImageInfo tonemap_hdr_info = {
        .imageView = vk_hdr_image_->get_view(),
        .imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
    };
    const VkDescriptorImageInfo tonemap_bloom_info = sampled_image_info(vk_bloom_image_->get_view(0));

    std::vector<VkWriteDescriptorSet> writes;
    for (auto [source, info] : std::views::enumerate(bloom_source_infos)) {
        writes.push_back({
            .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
            .dstSet = vk_bloom_desc_sets_[source],
            .dstBinding = BLOOM_SOURCE_BINDING,
            .descriptorCount = 1,
            .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
            .pImageInfo = &info
        });
    }
    writes.push_back({
        .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
        .dstSet = vk_tonemap_desc_set_,
        .dstBinding = HDR_IMAGE_BINDING,
        .descriptorCount = 1,
        .descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,
        .pImageInfo = &tonemap_hdr_info
    });
    writes.push_back({
        .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
        .dstSet = vk_tonemap_desc_set_,
        .dstBinding = BLOOM_IMAGE_BINDING,
        .descriptorCount = 1,
        .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
        .pImageInfo = &tonemap_bloom_info
    });
    vkUpdateDescriptorSets(vk_device_, static_cast<uint32_t>(writes.size()), writes.data(), 0, nullptr);
}

// Must run after this frame's fence wait and before recording: the draw buffer and descriptor set
// being replaced may only change once the GPU is done with them, and updating a descriptor set
// invalidates command buffers that already bound it.
void Renderer::Impl::upload_draw_data(std::span<const Draw> draws) {
    if (draws.empty()) {
        return;
    }

    std::optional<vlk::Buffer>& draw_buffer = vk_draw_buffers_[frame_index_];
    if (draws.size() * sizeof(GpuDrawData) > draw_buffer->get_size()) {
        draw_buffer.emplace(create_draw_buffer(std::bit_ceil(static_cast<uint32_t>(draws.size()))));
        write_descriptor_set(frame_index_);
    }

    std::vector<GpuDrawData> draw_data;
    draw_data.reserve(draws.size());
    for (const Draw& draw : draws) {
        if (draw.mesh.index >= meshes_.size() || draw.material.index >= material_count_) {
            throw std::out_of_range{ "Draw refers to a mesh or material that does not exist." };
        }
        draw_data.push_back({ .model = draw.transform, .material_index = draw.material.index });
    }
    draw_buffer->copy_memory_to_allocation(draw_data.data(), draw_data.size() * sizeof(GpuDrawData));
}

// Must run after this frame's fence wait: the GPU may still read the buffer until then.
void Renderer::Impl::upload_local_lights(std::span<const PointLight> point_lights, std::span<const SpotLight> spot_lights) {
    const size_t light_count = point_lights.size() + spot_lights.size();
    if (light_count > MAX_LOCAL_LIGHTS) {
        throw std::length_error{ "Too many local lights." };
    }
    if (light_count == 0) {
        return;
    }

    const auto inverse_range_squared = [](float range) {
        if (!(range > 0.0f)) {
            throw std::invalid_argument{ "A local light's range must be greater than 0." };
        }
        return 1.0f / (range * range);
    };

    std::vector<GpuLocalLight> lights;
    lights.reserve(light_count);
    for (const PointLight& light : point_lights) {
        lights.push_back({ .position = light.position,
                           .inverse_range_squared = inverse_range_squared(light.range),
                           .intensity = light.color * light.intensity,
                           .cone_scale = 0.0f,
                           .direction = glm::vec3(0.0f),
                           .cone_offset = 1.0f });
    }
    for (const SpotLight& light : spot_lights) {
        if (!(0.0f <= light.inner_cone_angle && light.inner_cone_angle <= light.outer_cone_angle
              && light.outer_cone_angle <= std::numbers::pi_v<float>)) {
            throw std::invalid_argument{ "A spot light needs 0 <= inner_cone_angle <= outer_cone_angle <= pi." };
        }
        // An inner angle equal to the outer one gives a hard edge instead of dividing by 0.
        constexpr float min_cone_cos_difference = 0.001f;
        const float cos_outer = std::cos(light.outer_cone_angle);
        const float cone_scale = 1.0f / std::max(std::cos(light.inner_cone_angle) - cos_outer, min_cone_cos_difference);
        lights.push_back({ .position = light.position,
                           .inverse_range_squared = inverse_range_squared(light.range),
                           .intensity = light.color * light.intensity,
                           .cone_scale = cone_scale,
                           .direction = glm::normalize(light.direction),
                           .cone_offset = -cos_outer * cone_scale });
    }
    vk_local_light_buffers_[frame_index_].copy_memory_to_allocation(lights.data(), lights.size() * sizeof(GpuLocalLight));
}

void Renderer::Impl::upload_to_buffer(const vlk::Buffer& dst_buffer, const void* data, VkDeviceSize size, VkDeviceSize dst_offset) {
    vlk::Buffer staging_buffer{ vk_memory_allocator_,
                                size,
                                VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                                VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT };
    staging_buffer.copy_memory_to_allocation(data, size);

    auto staging_cmd_buffers = vk_staging_cmd_pool_.allocate_command_buffers(1);

    auto& staging_cmd_buffer = staging_cmd_buffers[0];
    staging_cmd_buffer.begin(VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT);
    staging_cmd_buffer.copy_buffer(staging_buffer, dst_buffer, dst_offset);
    staging_cmd_buffer.end();

    vk_queue_.submit(staging_cmd_buffer);
    vk_queue_.wait_idle();

    vk_staging_cmd_pool_.free_command_buffers(staging_cmd_buffers);
}

void Renderer::Impl::record_cmd_buffer(const vlk::CommandBuffer& cmd_buffer,
                                       VkImage image,
                                       VkImageView image_view,
                                       VkDescriptorSet desc_set,
                                       const FrameDesc& frame,
                                       uint32_t shadow_view_count,
                                       const vlk::Buffer* readback_buffer) {
    const VkExtent2D frame_extent = vk_swapchain_.get_extent();

    cmd_buffer.begin(VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT);

    record_shadow_pass(cmd_buffer, desc_set, frame.draws, shadow_view_count);

    set_viewport_and_scissor(cmd_buffer, frame_extent);

    // The render targets are shared by all frames in flight, so these barriers also order this frame's
    // writes after the previous frame's use: the tonemap pass reading HDR, the depth test, the
    // multisampled color writes and resolve. With MSAA, the HDR image is written by the resolve.
    transition_image_layout(cmd_buffer, {
        .image = *vk_hdr_image_,
        .aspect = VK_IMAGE_ASPECT_COLOR_BIT,
        .old_layout = VK_IMAGE_LAYOUT_UNDEFINED,
        .new_layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
        .src_stage = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
        .dst_stage = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
        .dst_access = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT
    });

    transition_image_layout(cmd_buffer, {
        .image = *vk_depth_image_,
        .aspect = VK_IMAGE_ASPECT_DEPTH_BIT,
        .old_layout = VK_IMAGE_LAYOUT_UNDEFINED,
        .new_layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
        .src_stage = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
        .src_access = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
        .dst_stage = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
        .dst_access = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT
    });

    if (vk_msaa_color_image_) {
        transition_image_layout(cmd_buffer, {
            .image = *vk_msaa_color_image_,
            .aspect = VK_IMAGE_ASPECT_COLOR_BIT,
            .old_layout = VK_IMAGE_LAYOUT_UNDEFINED,
            .new_layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
            .src_stage = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
            .src_access = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
            .dst_stage = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
            .dst_access = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT
        });
    }

    // The color target needs no clear: every sample is written either by an opaque draw or by the sky.
    const VkClearValue clear_depth = { .depthStencil = { REVERSE_Z_FAR_DEPTH, 0 } };
    const VkImageView color_view = vk_msaa_color_image_ ? vk_msaa_color_image_->get_view() : vk_hdr_image_->get_view();
    const VkImageView resolve_view = vk_msaa_color_image_ ? vk_hdr_image_->get_view() : VK_NULL_HANDLE;
    cmd_buffer.begin_rendering(frame_extent, color_view, VK_ATTACHMENT_LOAD_OP_DONT_CARE, vk_depth_image_->get_view(), clear_depth, resolve_view);

    cmd_buffer.bind_pipeline(vk_opaque_pipeline_, VK_PIPELINE_BIND_POINT_GRAPHICS);
    vkCmdBindDescriptorSets(cmd_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, vk_scene_pipeline_layout_, 0, 1, &desc_set, 0, nullptr);
    record_draws(cmd_buffer, frame.draws);

    // The sky pipeline shares the opaque pipeline's layout, so the descriptor set bound above stays bound.
    cmd_buffer.bind_pipeline(vk_sky_pipeline_, VK_PIPELINE_BIND_POINT_GRAPHICS);
    vkCmdDraw(cmd_buffer, 3, 1, 0, 0);

    cmd_buffer.end_rendering();

    transition_image_layout(cmd_buffer, {
        .image = *vk_hdr_image_,
        .aspect = VK_IMAGE_ASPECT_COLOR_BIT,
        .old_layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
        .new_layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        .src_stage = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
        .src_access = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
        .dst_stage = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
        .dst_access = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT
    });

    record_bloom(cmd_buffer);
    set_viewport_and_scissor(cmd_buffer, frame_extent);

    transition_image_layout(cmd_buffer, {
        .image = image,
        .aspect = VK_IMAGE_ASPECT_COLOR_BIT,
        .old_layout = VK_IMAGE_LAYOUT_UNDEFINED,
        .new_layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
        .src_stage = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
        .dst_stage = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
        .dst_access = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT
    });

    cmd_buffer.begin_rendering(frame_extent, image_view, VK_ATTACHMENT_LOAD_OP_DONT_CARE);

    cmd_buffer.bind_pipeline(vk_tonemap_pipeline_, VK_PIPELINE_BIND_POINT_GRAPHICS);
    vkCmdBindDescriptorSets(cmd_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, vk_tonemap_pipeline_layout_, 0, 1, &vk_tonemap_desc_set_, 0, nullptr);
    const TonemapPushConstants tonemap_constants{
        .inverse_extent = texel_size(frame_extent),
        .bloom_texel_size = texel_size(bloom_base_extent_),
        .exposure = frame.camera.exposure,
        .bloom_strength = frame.camera.bloom_strength
    };
    vkCmdPushConstants(cmd_buffer, vk_tonemap_pipeline_layout_, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(tonemap_constants), &tonemap_constants);
    vkCmdDraw(cmd_buffer, 3, 1, 0, 0);

    cmd_buffer.end_rendering();

    if (readback_buffer) {
        record_image_readback(cmd_buffer, image, frame_extent, *readback_buffer);
    }
    else {
        transition_image_layout(cmd_buffer, {
            .image = image,
            .aspect = VK_IMAGE_ASPECT_COLOR_BIT,
            .old_layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
            .new_layout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
            .src_stage = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
            .src_access = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
            .dst_stage = VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT
        });
    }

    cmd_buffer.end();
}

// Renders the depth of each shadow view into its layer of the shadow map and leaves the map ready for
// the scene pass to sample.
void Renderer::Impl::record_shadow_pass(const vlk::CommandBuffer& cmd_buffer,
                                        VkDescriptorSet desc_set,
                                        std::span<const Draw> draws,
                                        uint32_t shadow_view_count) const {
    // The shadow map is shared by the frames in flight, so this also orders this frame's writes after
    // the previous frame's reads.
    transition_image_layout(cmd_buffer, {
        .image = vk_shadow_map_,
        .aspect = VK_IMAGE_ASPECT_DEPTH_BIT,
        .old_layout = VK_IMAGE_LAYOUT_UNDEFINED,
        .new_layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
        .src_stage = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
        .dst_stage = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
        .dst_access = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT
    });

    const VkExtent2D shadow_map_extent = { shadow_map_size_, shadow_map_size_ };
    set_viewport_and_scissor(cmd_buffer, shadow_map_extent);
    cmd_buffer.bind_pipeline(vk_shadow_pipeline_, VK_PIPELINE_BIND_POINT_GRAPHICS);
    vkCmdBindDescriptorSets(cmd_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, vk_shadow_pipeline_layout_, 0, 1, &desc_set, 0, nullptr);

    const VkClearValue clear_depth = { .depthStencil = { SHADOW_MAP_CLEAR_DEPTH, 0 } };
    for (uint32_t view_index = 0; view_index < shadow_view_count; ++view_index) {
        cmd_buffer.begin_depth_only_rendering(shadow_map_extent, vk_shadow_map_.get_layer_view(view_index), clear_depth);
        const ShadowPassPushConstants constants{ .shadow_view_index = view_index };
        vkCmdPushConstants(cmd_buffer, vk_shadow_pipeline_layout_, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(constants), &constants);
        record_draws(cmd_buffer, draws);
        cmd_buffer.end_rendering();
    }

    transition_image_layout(cmd_buffer, {
        .image = vk_shadow_map_,
        .aspect = VK_IMAGE_ASPECT_DEPTH_BIT,
        .old_layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
        .new_layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        .src_stage = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
        .src_access = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
        .dst_stage = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
        .dst_access = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT
    });
}

// Each draw's index is its firstInstance, which the vertex shaders use to find its DrawData.
void Renderer::Impl::record_draws(const vlk::CommandBuffer& cmd_buffer, std::span<const Draw> draws) const {
    for (auto [draw_index, draw] : std::views::enumerate(draws)) {
        const GpuMesh& mesh = meshes_[draw.mesh.index];

        const VkBuffer vertex_buffer = mesh.vertex_buffer;
        const VkDeviceSize offset = 0;
        vkCmdBindVertexBuffers(cmd_buffer, 0, 1, &vertex_buffer, &offset);
        vkCmdBindIndexBuffer(cmd_buffer, mesh.index_buffer, 0, VK_INDEX_TYPE_UINT32);

        vkCmdDrawIndexed(cmd_buffer, mesh.index_count, 1, 0, 0, static_cast<uint32_t>(draw_index));
    }
}

// Downsamples the HDR image into the bloom mips, then walks back up, blending each mip with the
// upsampled mip below it. Every mip ends in SHADER_READ_ONLY_OPTIMAL, with mip 0 holding the result.
void Renderer::Impl::record_bloom(const vlk::CommandBuffer& cmd_buffer) const {
    // The bloom image is shared by the frames in flight, so this also orders this frame's writes after
    // the previous frame's reads.
    transition_image_layout(cmd_buffer, {
        .image = *vk_bloom_image_,
        .aspect = VK_IMAGE_ASPECT_COLOR_BIT,
        .old_layout = VK_IMAGE_LAYOUT_UNDEFINED,
        .new_layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
        .src_stage = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
        .dst_stage = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
        .dst_access = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT
    });

    const auto make_readable = [&](uint32_t mip_level) {
        transition_image_layout(cmd_buffer, {
            .image = *vk_bloom_image_,
            .aspect = VK_IMAGE_ASPECT_COLOR_BIT,
            .old_layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
            .new_layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            .src_stage = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
            .src_access = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
            .dst_stage = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
            .dst_access = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
            .base_mip_level = mip_level,
            .mip_level_count = 1
        });
    };

    const auto draw_pass = [&](const vlk::Pipeline& pipeline,
                               uint32_t source_set,
                               uint32_t target_mip_level,
                               VkAttachmentLoadOp load_op,
                               const BloomPushConstants& constants) {
        const VkExtent2D target_extent = mip_extent(bloom_base_extent_, target_mip_level);
        set_viewport_and_scissor(cmd_buffer, target_extent);
        cmd_buffer.begin_rendering(target_extent, vk_bloom_image_->get_view(target_mip_level), load_op);
        cmd_buffer.bind_pipeline(pipeline, VK_PIPELINE_BIND_POINT_GRAPHICS);
        vkCmdBindDescriptorSets(cmd_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, vk_bloom_pipeline_layout_, 0, 1, &vk_bloom_desc_sets_[source_set], 0, nullptr);
        vkCmdPushConstants(cmd_buffer, vk_bloom_pipeline_layout_, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(constants), &constants);
        vkCmdDraw(cmd_buffer, 3, 1, 0, 0);
        cmd_buffer.end_rendering();
    };

    for (uint32_t mip_level = 0; mip_level < bloom_mip_levels_; ++mip_level) {
        const VkExtent2D source_extent = mip_level == 0 ? vk_swapchain_.get_extent() : mip_extent(bloom_base_extent_, mip_level - 1);
        draw_pass(vk_bloom_downsample_pipeline_, mip_level, mip_level, VK_ATTACHMENT_LOAD_OP_DONT_CARE, {
            .source_texel_size = texel_size(source_extent),
            .target_texel_size = texel_size(mip_extent(bloom_base_extent_, mip_level)),
            .karis_average = mip_level == 0 ? 1u : 0u
        });
        make_readable(mip_level);
    }

    // The weight is the share of the levels below in the blend, so each mip becomes the average of
    // itself and all smaller mips, and values stay within the half-float range.
    for (uint32_t mip_level = bloom_mip_levels_ - 1; mip_level-- > 0;) {
        transition_image_layout(cmd_buffer, {
            .image = *vk_bloom_image_,
            .aspect = VK_IMAGE_ASPECT_COLOR_BIT,
            .old_layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            .new_layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
            .src_stage = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
            .dst_stage = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
            .dst_access = VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
            .base_mip_level = mip_level,
            .mip_level_count = 1
        });
        const float levels_below = static_cast<float>(bloom_mip_levels_ - 1 - mip_level);
        draw_pass(vk_bloom_upsample_pipeline_, mip_level + 2, mip_level, VK_ATTACHMENT_LOAD_OP_LOAD, {
            .source_texel_size = texel_size(mip_extent(bloom_base_extent_, mip_level + 1)),
            .target_texel_size = texel_size(mip_extent(bloom_base_extent_, mip_level)),
            .upsample_weight = levels_below / (levels_below + 1.0f)
        });
        make_readable(mip_level);
    }
}

Renderer::Renderer(const RendererDesc& desc) :
    impl_{ std::make_unique<Impl>(desc) } {}

Renderer::~Renderer() = default;

Renderer::Renderer(Renderer&&) noexcept = default;

Renderer& Renderer::operator=(Renderer&&) noexcept = default;

void Renderer::resize(glm::uvec2 extent) {
    impl_->resize(extent);
}

MeshHandle Renderer::create_mesh(std::span<const Vertex> vertices, std::span<const std::uint32_t> indices) {
    return impl_->create_mesh(vertices, indices);
}

MaterialHandle Renderer::create_material(const Material& material) {
    return impl_->create_material(material);
}

void Renderer::render(const FrameDesc& frame) {
    impl_->render(frame);
}

std::optional<CapturedImage> Renderer::render_and_capture(const FrameDesc& frame) {
    return impl_->render_and_capture(frame);
}

}
