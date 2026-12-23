#include "vlk/swapchain.hpp"
#include "vlk/device.hpp"
#include "vlk/physical_device.hpp"
#include "vlk/surface.hpp"

#include <algorithm>
#include <limits>
#include <stdexcept>

namespace vlk {

namespace {

VkPresentModeKHR choose_present_mode(const PhysicalDevice& physical_device, VkSurfaceKHR surface) {
    auto present_modes = physical_device.get_surface_present_modes(surface);
    if (std::ranges::any_of(present_modes,
                            [](auto& mode) { return mode == VK_PRESENT_MODE_MAILBOX_KHR; })) {
        return VK_PRESENT_MODE_MAILBOX_KHR;
    }
    return VK_PRESENT_MODE_FIFO_KHR;
}

bool has_zero_area(VkExtent2D extent) {
    return extent.width == 0 || extent.height == 0;
}

}

Swapchain::Swapchain(const Device& device,
                     const Surface& surface,
                     VkSurfaceFormatKHR format,
                     uint32_t image_count,
                     VkExtent2D window_extent) :
    device_{ device },
    surface_{ surface },
    format_{ format },
    present_mode_{ choose_present_mode(device.get_physical_device(), surface) },
    requested_image_count_{ image_count }
{
    const auto surface_caps = device_.get_physical_device().get_surface_capabilities(surface_);
    const VkExtent2D extent = surface_.get_extent(surface_caps, window_extent);
    if (has_zero_area(extent)) {
        throw std::runtime_error{ "Cannot create a swapchain for a window with zero area." };
    }

    create(surface_caps, extent, VK_NULL_HANDLE);
}

Swapchain::~Swapchain() {
    destroy_image_resources();
    vkDestroySwapchainKHR(device_, handle_, nullptr);
}

bool Swapchain::recreate(VkExtent2D window_extent) {
    const auto surface_caps = device_.get_physical_device().get_surface_capabilities(surface_);
    const VkExtent2D extent = surface_.get_extent(surface_caps, window_extent);
    if (has_zero_area(extent)) {
        return false;
    }

    const VkSwapchainKHR old_swapchain = handle_;
    destroy_image_resources();
    create(surface_caps, extent, old_swapchain);
    vkDestroySwapchainKHR(device_, old_swapchain, nullptr);

    return true;
}

Swapchain::NextImage Swapchain::acquire_next_image(const Semaphore& semaphore) const {
    NextImage next_image = {};
    VkResult result = vkAcquireNextImageKHR(device_, handle_, std::numeric_limits<uint64_t>::max(), semaphore, VK_NULL_HANDLE, &next_image.image_index);
    if (result == VK_ERROR_OUT_OF_DATE_KHR) {
        next_image.should_recreate_swapchain = true;
        return next_image;
    }
    if (result != VK_SUCCESS && result != VK_SUBOPTIMAL_KHR) {
        throw std::runtime_error{ "Failed to acquire swapchain image." };
    }

    next_image.image = images_[next_image.image_index];
    next_image.image_view = image_views_[next_image.image_index];
    next_image.render_finished_semaphore = &render_finished_semaphores_[next_image.image_index];

    return next_image;
}

void Swapchain::create(const VkSurfaceCapabilitiesKHR& surface_caps, VkExtent2D extent, VkSwapchainKHR old_swapchain) {
    uint32_t actual_image_count = std::max(requested_image_count_, surface_caps.minImageCount);
    actual_image_count = (surface_caps.maxImageCount > 0 && actual_image_count > surface_caps.maxImageCount) ? surface_caps.maxImageCount : actual_image_count;

    const VkSwapchainCreateInfoKHR swapchain_create_info = {
        .sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR,
        .surface = surface_,
        .minImageCount = actual_image_count,
        .imageFormat = format_.format,
        .imageColorSpace = format_.colorSpace,
        .imageExtent = extent,
        .imageArrayLayers = 1,
        .imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
        .imageSharingMode = VK_SHARING_MODE_EXCLUSIVE,
        .preTransform = surface_caps.currentTransform,
        .compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR,
        .presentMode = present_mode_,
        .clipped = VK_TRUE,
        .oldSwapchain = old_swapchain
    };
    VkResult result = vkCreateSwapchainKHR(device_, &swapchain_create_info, nullptr, &handle_);
    if (result != VK_SUCCESS) {
        throw std::runtime_error{ "Failed to create Vulkan swapchain." };
    }
    extent_ = extent;

    result = vkGetSwapchainImagesKHR(device_, handle_, &actual_image_count, nullptr);
    if (result != VK_SUCCESS) {
        throw std::runtime_error{ "Failed to query swapchain images count." };
    }

    images_.resize(actual_image_count);
    result = vkGetSwapchainImagesKHR(device_, handle_, &actual_image_count, images_.data());
    if (result != VK_SUCCESS) {
        throw std::runtime_error{ "Failed to get swapchain images." };
    }

    VkImageViewCreateInfo image_view_create_info = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
        .viewType = VK_IMAGE_VIEW_TYPE_2D,
        .format = format_.format,
        .subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 }
    };
    image_views_.reserve(images_.size());
    render_finished_semaphores_.reserve(images_.size());
    for (auto image : images_) {
        image_view_create_info.image = image;
        VkImageView view;
        // TODO(Kostu96): ImageView RAII wrapper
        result = vkCreateImageView(device_, &image_view_create_info, nullptr, &view);
        if (result != VK_SUCCESS) {
            throw std::runtime_error{ "Failed to create swapchain image view." };
        }
        image_views_.push_back(view);
        render_finished_semaphores_.emplace_back(device_);
    }
}

void Swapchain::destroy_image_resources() noexcept {
    for (auto& image_view : image_views_) {
        vkDestroyImageView(device_, image_view, nullptr);
    }
    image_views_.clear();
    images_.clear();
    render_finished_semaphores_.clear();
}

}
