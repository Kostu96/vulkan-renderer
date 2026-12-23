#pragma once
#include "utils/non_copyable.hpp"

#include "vlk/image_view.hpp"
#include "vlk/vma.hpp"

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
          VkImageAspectFlags aspect);

    Image(Image&& other) noexcept = default;

    VkImageView get_view() const noexcept { return view_; }

    operator VkImage() const noexcept { return image_.handle; }
private:
    struct AllocatedImage final :
        NonCopyable {
        AllocatedImage(const MemoryAllocator& allocator,
                       VkFormat format,
                       VkExtent2D extent,
                       VkImageUsageFlags usage);

        AllocatedImage(AllocatedImage&& other) noexcept;

        ~AllocatedImage();

        const MemoryAllocator& allocator;
        VkImage handle = VK_NULL_HANDLE;
        VmaAllocation allocation = nullptr;
    };

    AllocatedImage image_;
    ImageView view_;
};

}
