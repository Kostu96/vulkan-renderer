#include "vlk/image.hpp"
#include "vlk/memory_allocator.hpp"

#include <stdexcept>
#include <utility>

namespace vlk {

Image::Image(const MemoryAllocator& allocator,
             const Device& device,
             VkFormat format,
             VkExtent2D extent,
             VkImageUsageFlags usage,
             VkImageAspectFlags aspect,
             uint32_t mip_levels) :
    image_{ allocator, format, extent, usage, mip_levels }
{
    views_.reserve(mip_levels);
    for (uint32_t mip_level = 0; mip_level < mip_levels; ++mip_level) {
        views_.emplace_back(device, image_.handle, format, aspect, mip_level);
    }
}

Image::AllocatedImage::AllocatedImage(const MemoryAllocator& allocator,
                                      VkFormat format,
                                      VkExtent2D extent,
                                      VkImageUsageFlags usage,
                                      uint32_t mip_levels) :
    allocator{ allocator }
{
    const VkImageCreateInfo image_create_info = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
        .imageType = VK_IMAGE_TYPE_2D,
        .format = format,
        .extent = { extent.width, extent.height, 1 },
        .mipLevels = mip_levels,
        .arrayLayers = 1,
        .samples = VK_SAMPLE_COUNT_1_BIT,
        .tiling = VK_IMAGE_TILING_OPTIMAL,
        .usage = usage,
        .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
        .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED
    };
    const VmaAllocationCreateInfo alloc_create_info = {
        .flags = VMA_ALLOCATION_CREATE_DEDICATED_MEMORY_BIT,
        .usage = VMA_MEMORY_USAGE_AUTO
    };
    VkResult result = vmaCreateImage(allocator, &image_create_info, &alloc_create_info, &handle, &allocation, nullptr);
    if (result != VK_SUCCESS) {
        throw std::runtime_error{ "Failed to create image." };
    }
}

Image::AllocatedImage::AllocatedImage(AllocatedImage&& other) noexcept :
    allocator{ other.allocator },
    handle{ std::exchange(other.handle, VK_NULL_HANDLE) },
    allocation{ std::exchange(other.allocation, nullptr) } {}

Image::AllocatedImage::~AllocatedImage() {
    vmaDestroyImage(allocator, handle, allocation);
}

}
