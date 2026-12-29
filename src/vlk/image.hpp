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
    // A 2D_ARRAY view type also creates a 2D view of each layer's first mip, to render into one layer.
    Image(const MemoryAllocator& allocator,
          const Device& device,
          VkFormat format,
          VkExtent2D extent,
          VkImageUsageFlags usage,
          VkImageAspectFlags aspect,
          uint32_t mip_levels = 1,
          uint32_t array_layers = 1,
          VkImageViewType view_type = VK_IMAGE_VIEW_TYPE_2D,
          VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT);

    Image(Image&& other) noexcept = default;

    // Views one mip level of all layers.
    VkImageView get_view(uint32_t mip_level = 0) const noexcept { return views_[mip_level]; }

    VkImageView get_layer_view(uint32_t layer) const noexcept { return layer_views_[layer]; }

    operator VkImage() const noexcept { return image_.handle; }
private:
    struct AllocatedImage final :
        NonCopyable {
        AllocatedImage(const MemoryAllocator& allocator,
                       VkFormat format,
                       VkExtent2D extent,
                       VkImageUsageFlags usage,
                       uint32_t mip_levels,
                       uint32_t array_layers,
                       VkSampleCountFlagBits samples);

        AllocatedImage(AllocatedImage&& other) noexcept;

        ~AllocatedImage();

        const MemoryAllocator& allocator;
        VkImage handle = VK_NULL_HANDLE;
        VmaAllocation allocation = nullptr;
    };

    AllocatedImage image_;
    std::vector<ImageView> views_;
    std::vector<ImageView> layer_views_;
};

}
