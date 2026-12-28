#pragma once
#include "utils/non_copyable.hpp"

#include <volk/volk.h>

namespace vlk {

class Device;

class ImageView final :
    NonCopyable {
public:
    ImageView(const Device& device,
              VkImage image,
              VkFormat format,
              VkImageAspectFlags aspect,
              uint32_t mip_level = 0);

    ImageView(ImageView&& other) noexcept;

    ~ImageView();

    operator VkImageView() const noexcept { return handle_; }
private:
    const Device& device_;
    VkImageView handle_ = VK_NULL_HANDLE;
};

}
