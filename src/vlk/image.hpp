#pragma once
#include "utils/non_copyable.hpp"

#include "vlk/image_view.hpp"
#include "vlk/vma.hpp"

#include <vector>

namespace vlk {

class Device;
class MemoryAllocator;

class Image final :
    NonCopyable {
public:
    Image(const MemoryAllocator& allocator,
          const Device& device,
          VkFormat format,
          VkExtent2D extent,
          VkImageUsageFlags usage,
          VkImageAspectFlags aspect,
          uint32_t mip_levels = 1);

    Image(Image&& other) noexcept = default;

    VkImageView get_view(uint32_t mip_level = 0) const noexcept { return views_[mip_level]; }

    operator VkImage() const noexcept { return image_.handle; }
private:
    struct AllocatedImage final :
        NonCopyable {
        AllocatedImage(const MemoryAllocator& allocator,
                       VkFormat format,
                       VkExtent2D extent,
                       VkImageUsageFlags usage,
                       uint32_t mip_levels);

        AllocatedImage(AllocatedImage&& other) noexcept;

        ~AllocatedImage();

        const MemoryAllocator& allocator;
        VkImage handle = VK_NULL_HANDLE;
        VmaAllocation allocation = nullptr;
    };

    AllocatedImage image_;
    std::vector<ImageView> views_;
};

}
