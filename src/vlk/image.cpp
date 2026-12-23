#include "vlk/image.hpp"
#include "vlk/device.hpp"
#include "vlk/memory_allocator.hpp"

#include <stdexcept>

namespace vlk {

Image::Image(const MemoryAllocator& allocator,
             const Device& device,
             VkFormat format,
             VkExtent2D extent,
             VkImageUsageFlags usage,
             VkImageAspectFlags aspect) :
    allocator_{ allocator },
    device_{ device }
{
    const VkImageCreateInfo image_create_info = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
        .imageType = VK_IMAGE_TYPE_2D,
        .format = format,
        .extent = { extent.width, extent.height, 1 },
        .mipLevels = 1,
        .arrayLayers = 1,
        .samples = VK_SAMPLE_COUNT_1_BIT,
        .tiling = VK_IMAGE_TILING_OPTIMAL,
        .usage = usage,
        .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
        .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED
    };
    const VmaAllocationCreateInfo alloc_create_info = {
        .flags = VMA_ALLOCATION_CREATE_DEDICATED_MEMORY_BIT,
        .usage = VMA_MEMORY_USAGE_AUTO,
        .priority = 1.0f
    };
    VkResult result = vmaCreateImage(allocator_, &image_create_info, &alloc_create_info, &handle_, &allocation_, nullptr);
    if (result != VK_SUCCESS) {
        throw std::runtime_error{ "Failed to create image." };
    }

    const VkImageViewCreateInfo view_create_info = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
        .image = handle_,
        .viewType = VK_IMAGE_VIEW_TYPE_2D,
        .format = format,
        .subresourceRange = { aspect, 0, 1, 0, 1 }
    };
    result = vkCreateImageView(device_, &view_create_info, nullptr, &view_);
    if (result != VK_SUCCESS) {
        vmaDestroyImage(allocator_, handle_, allocation_);
        throw std::runtime_error{ "Failed to create image view." };
    }
}

Image::~Image() {
    vkDestroyImageView(device_, view_, nullptr);
    vmaDestroyImage(allocator_, handle_, allocation_);
}

}
