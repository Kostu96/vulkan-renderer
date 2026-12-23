#include "vkr/renderer.hpp"
#include "shaders/simple.spv.hpp"
#include "utils/non_copyable.hpp"
#include "vlk/vlk.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <iostream>
#include <optional>
#include <print>
#include <ranges>
#include <span>
#include <stdexcept>
#include <vector>

namespace vkr {

namespace {

constexpr uint32_t NUM_FRAMES_IN_FLIGHT = 2;
constexpr uint32_t SWAPCHAIN_IMAGE_COUNT = 3;
constexpr uint32_t VULKAN_API_VERSION = VK_API_VERSION_1_4;
constexpr VkFormat DEPTH_FORMAT = VK_FORMAT_D32_SFLOAT;
constexpr float REVERSE_Z_FAR_DEPTH = 0.0f;

const std::vector<const char*> required_device_extensions = {
    VK_KHR_SWAPCHAIN_EXTENSION_NAME
};

std::vector<const char*> get_required_instance_extensions(bool enable_validation) {
    auto surface_extensions = vlk::Surface::get_required_instance_extensions();
    std::vector<const char*> extensions{ surface_extensions.begin(), surface_extensions.end() };
    if (enable_validation) {
        extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
    }

    return extensions;
}

std::vector<const char*> get_required_layers(bool enable_validation) {
    std::vector<const char*> layers;
    if (enable_validation) {
        layers.push_back("VK_LAYER_KHRONOS_validation");
    }

    return layers;
}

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

    return { app_info,
             get_required_instance_extensions(desc.enable_validation),
             get_required_layers(desc.enable_validation) };
}

void transition_image_layout(VkCommandBuffer cmd_buffer,
                             VkImage image,
                             VkImageLayout old_layout,
                             VkImageLayout new_layout,
                             VkAccessFlags2 src_access,
                             VkAccessFlags2 dst_access,
                             VkPipelineStageFlags2 src_stage,
                             VkPipelineStageFlags2 dst_stage,
                             VkImageAspectFlags aspect) {
    VkImageMemoryBarrier2 barrier = {};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
    barrier.srcStageMask = src_stage;
    barrier.srcAccessMask = src_access;
    barrier.dstStageMask = dst_stage;
    barrier.dstAccessMask = dst_access;
    barrier.oldLayout = old_layout;
    barrier.newLayout = new_layout;
    barrier.image = image;
    barrier.subresourceRange = { aspect, 0, 1, 0, 1 };
    VkDependencyInfo deps_info = {};
    deps_info.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    deps_info.imageMemoryBarrierCount = 1;
    deps_info.pImageMemoryBarriers = &barrier;
    vkCmdPipelineBarrier2(cmd_buffer, &deps_info);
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

// Matches the std140 layout of FrameUniforms in the shader: each float3 starts on a 16-byte boundary.
struct FrameUniforms {
    glm::mat4 view_projection;
    alignas(16) glm::vec3 sun_direction;
    alignas(16) glm::vec3 sun_radiance;
};

struct DrawConstants {
    glm::mat4 model;
};

const VkDescriptorSetLayoutBinding desc_set_layout_binding = {
    .binding = 0,
    .descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
    .descriptorCount = 1,
    .stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT
};

const VkPushConstantRange draw_constants_range = {
    .stageFlags = VK_SHADER_STAGE_VERTEX_BIT,
    .offset = 0,
    .size = sizeof(DrawConstants)
};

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

    void render(const FrameDesc& frame);
private:
    vlk::PhysicalDevice choose_physical_device_and_queue_family();
    vlk::Device create_device();
    VkSurfaceFormatKHR choose_swapchain_surface_format();
    bool recreate_swapchain();
    void create_depth_image();
    vlk::Pipeline create_pipeline() const;
    void upload_to_buffer(const vlk::Buffer& dst_buffer, const void* data, VkDeviceSize size);
    void record_cmd_buffer(const vlk::CommandBuffer& cmd_buffer,
                           VkImage image,
                           VkImageView image_view,
                           VkDescriptorSet desc_set,
                           std::span<const Draw> draws);

    VkExtent2D window_extent_;
    vlk::Instance vk_instance_;
    vlk::Surface vk_surface_;
    uint32_t vk_queue_family_index_;
    vlk::Device vk_device_;
    vlk::Queue vk_queue_;
    vlk::CommandPool vk_staging_cmd_pool_;
    vlk::CommandPool vk_cmd_pool_;
    vlk::MemoryAllocator vk_memory_allocator_;
    VkSurfaceFormatKHR vk_surface_format_;
    vlk::Swapchain vk_swapchain_;
    std::optional<vlk::Image> vk_depth_image_;
    vlk::DescriptorSetLayout vk_desc_set_layout_;
    vlk::Pipeline vk_pipeline_;
    std::vector<GpuMesh> meshes_;
    std::vector<vlk::Buffer> vk_uniform_buffers_;
    std::vector<vlk::CommandBuffer> vk_cmd_buffers_;
    std::vector<vlk::Fence> vk_draw_fences_;
    std::vector<vlk::Semaphore> vk_present_semaphores_;
    vlk::DescriptorPool vk_descriptor_pool_;
    std::vector<VkDescriptorSet> vk_desc_sets_;
    uint32_t frame_index_ = 0;
    bool swapchain_out_of_date_ = false;
};

Renderer::Impl::Impl(const RendererDesc& desc) :
    window_extent_{ desc.extent.x, desc.extent.y },
    vk_instance_{ create_instance(desc) },
    vk_surface_{ vk_instance_, desc.window },
    vk_device_{ create_device() },
    vk_queue_{ vk_device_.get_queue(vk_queue_family_index_) },
    vk_staging_cmd_pool_{ vk_device_, VK_COMMAND_POOL_CREATE_TRANSIENT_BIT, vk_queue_family_index_ },
    vk_cmd_pool_{ vk_device_, VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, vk_queue_family_index_ },
    vk_memory_allocator_{ vk_instance_, vk_device_, VULKAN_API_VERSION },
    vk_surface_format_{ choose_swapchain_surface_format() },
    vk_swapchain_{ vk_device_, vk_surface_, vk_surface_format_, SWAPCHAIN_IMAGE_COUNT, window_extent_ },
    vk_desc_set_layout_{ vk_device_, std::span{ &desc_set_layout_binding, 1 } },
    vk_pipeline_{ create_pipeline() },
    vk_cmd_buffers_{ vk_cmd_pool_.allocate_command_buffers(NUM_FRAMES_IN_FLIGHT) },
    vk_descriptor_pool_{ vk_device_, NUM_FRAMES_IN_FLIGHT },
    vk_desc_sets_{ vk_descriptor_pool_.allocate_descriptor_sets(vk_desc_set_layout_, NUM_FRAMES_IN_FLIGHT) }
{
    create_depth_image();

    vk_uniform_buffers_.reserve(NUM_FRAMES_IN_FLIGHT);
    vk_present_semaphores_.reserve(NUM_FRAMES_IN_FLIGHT);
    vk_draw_fences_.reserve(NUM_FRAMES_IN_FLIGHT);
    for (uint32_t i = 0; i < NUM_FRAMES_IN_FLIGHT; ++i) {
        vk_uniform_buffers_.emplace_back(vk_memory_allocator_,
                                         static_cast<VkDeviceSize>(sizeof(FrameUniforms)),
                                         VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                                         VMA_ALLOCATION_CREATE_MAPPED_BIT | VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT);
        vk_present_semaphores_.emplace_back(vk_device_);
        vk_draw_fences_.emplace_back(vk_device_, true);
    }

    for (uint32_t i = 0; i < NUM_FRAMES_IN_FLIGHT; ++i) {
        const VkDescriptorBufferInfo desc_buffer_info = {
            .buffer = vk_uniform_buffers_[i],
            .offset = 0,
            .range = VK_WHOLE_SIZE
        };
        const VkWriteDescriptorSet write_desc_set = {
            .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
            .dstSet = vk_desc_sets_[i],
            .dstBinding = 0,
            .dstArrayElement = 0,
            .descriptorCount = 1,
            .descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
            .pBufferInfo = &desc_buffer_info
        };
        vkUpdateDescriptorSets(vk_device_, 1, &write_desc_set, 0, nullptr);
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

void Renderer::Impl::render(const FrameDesc& frame) {
    if (swapchain_out_of_date_ && !recreate_swapchain()) {
        return;
    }

    vk_draw_fences_[frame_index_].wait();

    auto next_image = vk_swapchain_.acquire_next_image(vk_present_semaphores_[frame_index_]);
    if (next_image.should_recreate_swapchain) {
        swapchain_out_of_date_ = true;
        return;
    }

    const auto& current_cmd_buffer = vk_cmd_buffers_[frame_index_];
    record_cmd_buffer(current_cmd_buffer, next_image.image, next_image.image_view, vk_desc_sets_[frame_index_], frame.draws);

    const glm::mat4 projection = make_projection(frame.camera, vk_swapchain_.get_extent());
    const FrameUniforms uniforms{
        .view_projection = projection * frame.camera.view,
        .sun_direction = glm::normalize(frame.sun.direction),
        .sun_radiance = frame.sun.color * frame.sun.intensity
    };
    vk_uniform_buffers_[frame_index_].copy_memory_to_allocation(&uniforms, sizeof(FrameUniforms));

    vk_draw_fences_[frame_index_].reset();

    vk_queue_.submit(current_cmd_buffer,
                     &vk_present_semaphores_[frame_index_],
                     VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                     next_image.render_finished_semaphore,
                     &vk_draw_fences_[frame_index_]);

    if (vk_queue_.present(vk_swapchain_,
                          *next_image.render_finished_semaphore,
                          next_image.image_index)) {
        swapchain_out_of_date_ = true;
    }

    frame_index_ = (frame_index_ + 1) % NUM_FRAMES_IN_FLIGHT;
}

vlk::PhysicalDevice Renderer::Impl::choose_physical_device_and_queue_family() {
    auto physical_devices = vk_instance_.get_physical_devices();
    for (auto& physical_device : physical_devices) {
        // TODO(Kostu): Device scoring
        auto physical_device_props = physical_device.get_properties();
        auto physical_device_extensions = physical_device.get_extension_properties();
        auto queue_family_props = physical_device.get_queue_family_properties();

        bool is_suitable = (physical_device_props.apiVersion >= VK_API_VERSION_1_3);

        bool has_graphics_capable_queue = false;
        for (auto [idx, queue_family] : std::views::enumerate(queue_family_props)) {
            if ((queue_family.queueFlags & VK_QUEUE_GRAPHICS_BIT) &&
                (queue_family.queueFlags & VK_QUEUE_TRANSFER_BIT) &&
                physical_device.get_surface_support(static_cast<uint32_t>(idx), vk_surface_))
            {
                has_graphics_capable_queue = true;
                vk_queue_family_index_ = static_cast<uint32_t>(idx);
                break;
            }
        }
        is_suitable = is_suitable && has_graphics_capable_queue;

        bool found = true;
        for (auto& extension : required_device_extensions) {
            auto it = std::ranges::find_if(physical_device_extensions, [extension](auto& ext) { return std::strcmp(ext.extensionName, extension) == 0; });
            found = found && it != physical_device_extensions.end();
        }
        is_suitable = is_suitable && found;

        const VkFormatProperties depth_format_props = physical_device.get_format_properties(DEPTH_FORMAT);
        is_suitable = is_suitable && (depth_format_props.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT);

        if (is_suitable) {
            return physical_device;
        }
    }

    throw std::runtime_error("Failed to pick Vulkan physical device.");
}

vlk::Device Renderer::Impl::create_device() {
    auto physical_device = choose_physical_device_and_queue_family();

    float queue_priority = 1.0f;
    VkDeviceQueueCreateInfo queue_create_info = {};
    queue_create_info.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    queue_create_info.queueFamilyIndex = vk_queue_family_index_;
    queue_create_info.queueCount = 1;
    queue_create_info.pQueuePriorities = &queue_priority;

    VkPhysicalDeviceVulkan13Features vlk13_features = {};
    vlk13_features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES;
    vlk13_features.dynamicRendering = VK_TRUE;
    vlk13_features.synchronization2 = VK_TRUE;

    VkPhysicalDeviceVulkan11Features vlk11_features = {};
    vlk11_features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES;
    vlk11_features.shaderDrawParameters = VK_TRUE;
    vlk11_features.pNext = &vlk13_features;

    return { physical_device, std::span{ &queue_create_info, 1 }, std::span{ required_device_extensions }, &vlk11_features };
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
    create_depth_image();

    swapchain_out_of_date_ = false;
    return true;
}

void Renderer::Impl::create_depth_image() {
    vk_depth_image_.emplace(vk_memory_allocator_,
                            vk_device_,
                            DEPTH_FORMAT,
                            vk_swapchain_.get_extent(),
                            VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
                            VK_IMAGE_ASPECT_DEPTH_BIT);
}

vlk::Pipeline Renderer::Impl::create_pipeline() const {
    vlk::ShaderModule shader_module{ vk_device_, shaders::simple_spv };

    std::vector<VkPipelineShaderStageCreateInfo> stages(2);
    stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].module = shader_module;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].pName = "vert_main";
    stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].module = shader_module;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].pName = "frag_main";

    const VkVertexInputBindingDescription vertex_binding_description = {
        .binding = 0,
        .stride = sizeof(Vertex),
        .inputRate = VK_VERTEX_INPUT_RATE_VERTEX
    };

    std::array<VkVertexInputAttributeDescription, 3> vertex_attribute_descriptions = {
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
        },
        VkVertexInputAttributeDescription{
            .location = 2,
            .binding = 0,
            .format = VK_FORMAT_R32G32B32_SFLOAT,
            .offset = offsetof(Vertex, color)
        }
    };

    return { vk_device_,
             stages,
             vk_surface_format_.format,
             DEPTH_FORMAT,
             VK_COMPARE_OP_GREATER,
             vertex_binding_description,
             vertex_attribute_descriptions,
             vk_desc_set_layout_,
             std::span{ &draw_constants_range, 1 } };
}

void Renderer::Impl::upload_to_buffer(const vlk::Buffer& dst_buffer, const void* data, VkDeviceSize size) {
    vlk::Buffer staging_buffer{ vk_memory_allocator_,
                                size,
                                VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                                VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT };
    staging_buffer.copy_memory_to_allocation(data, size);

    auto staging_cmd_buffers = vk_staging_cmd_pool_.allocate_command_buffers(1);

    auto& staging_cmd_buffer = staging_cmd_buffers[0];
    staging_cmd_buffer.begin(VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT);
    staging_cmd_buffer.copy_buffer(staging_buffer, dst_buffer);
    staging_cmd_buffer.end();

    vk_queue_.submit(staging_cmd_buffer);
    vk_queue_.wait_idle();

    vk_staging_cmd_pool_.free_command_buffers(staging_cmd_buffers);
}

void Renderer::Impl::record_cmd_buffer(const vlk::CommandBuffer& cmd_buffer,
                                       VkImage image,
                                       VkImageView image_view,
                                       VkDescriptorSet desc_set,
                                       std::span<const Draw> draws) {
    const VkExtent2D frame_extent = vk_swapchain_.get_extent();

    cmd_buffer.begin();

    transition_image_layout(cmd_buffer,
                            image,
                            VK_IMAGE_LAYOUT_UNDEFINED,
                            VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                            {},
                            VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                            VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                            VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                            VK_IMAGE_ASPECT_COLOR_BIT);

    // The single depth image is shared by all frames in flight, so this barrier also orders this
    // frame's depth writes after the previous frame's.
    transition_image_layout(cmd_buffer,
                            *vk_depth_image_,
                            VK_IMAGE_LAYOUT_UNDEFINED,
                            VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                            VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                            VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                            VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                            VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                            VK_IMAGE_ASPECT_DEPTH_BIT);

    const VkClearValue clear_color = { .color = { 0.0f, 0.0f, 0.0f, 1.0f } };
    const VkClearValue clear_depth = { .depthStencil = { REVERSE_Z_FAR_DEPTH, 0 } };
    cmd_buffer.begin_rendering(clear_color, image_view, clear_depth, vk_depth_image_->get_view(), frame_extent);

    cmd_buffer.bind_pipeline(vk_pipeline_, VK_PIPELINE_BIND_POINT_GRAPHICS);

    VkViewport viewport = { 0.0f, 0.0f, static_cast<float>(frame_extent.width), static_cast<float>(frame_extent.height), 0.0f, 1.0f };
    vkCmdSetViewport(cmd_buffer, 0, 1, &viewport);
    VkRect2D scissor = { { 0, 0 }, frame_extent };
    vkCmdSetScissor(cmd_buffer, 0, 1, &scissor);

    vkCmdBindDescriptorSets(cmd_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, vk_pipeline_.get_layout(), 0, 1, &desc_set, 0, nullptr);

    for (const Draw& draw : draws) {
        const GpuMesh& mesh = meshes_.at(draw.mesh.index);

        const DrawConstants constants{ .model = draw.transform };
        vkCmdPushConstants(cmd_buffer, vk_pipeline_.get_layout(), draw_constants_range.stageFlags, 0, sizeof(DrawConstants), &constants);

        const VkBuffer vertex_buffer = mesh.vertex_buffer;
        const VkDeviceSize offset = 0;
        vkCmdBindVertexBuffers(cmd_buffer, 0, 1, &vertex_buffer, &offset);
        vkCmdBindIndexBuffer(cmd_buffer, mesh.index_buffer, 0, VK_INDEX_TYPE_UINT32);

        vkCmdDrawIndexed(cmd_buffer, mesh.index_count, 1, 0, 0, 0);
    }

    cmd_buffer.end_rendering();

    transition_image_layout(cmd_buffer,
        image,
        VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
        VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
        VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
        {},
        VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
        VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT,
        VK_IMAGE_ASPECT_COLOR_BIT);

    cmd_buffer.end();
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

void Renderer::render(const FrameDesc& frame) {
    impl_->render(frame);
}

}
