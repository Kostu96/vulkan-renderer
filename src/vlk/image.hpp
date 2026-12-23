#pragma once
#include "utils/non_copyable.hpp"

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

    ~Image();

    VkImageView get_view() const noexcept { return view_; }

    operator VkImage() const noexcept { return handle_; }
private:
    const MemoryAllocator& allocator_;
    const Device& device_;
    VkImage handle_ = VK_NULL_HANDLE;
    VmaAllocation allocation_ = nullptr;
    VkImageView view_ = VK_NULL_HANDLE;
};

}
