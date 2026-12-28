#include "vlk/image_view.hpp"
#include "vlk/device.hpp"

#include <stdexcept>
#include <utility>

namespace vlk {

ImageView::ImageView(const Device& device,
                     VkImage image,
                     VkFormat format,
                     VkImageAspectFlags aspect,
                     uint32_t mip_level) :
    device_{ device }
{
    const VkImageViewCreateInfo create_info = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
        .image = image,
        .viewType = VK_IMAGE_VIEW_TYPE_2D,
        .format = format,
        .subresourceRange = { aspect, mip_level, 1, 0, 1 }
    };
    VkResult result = vkCreateImageView(device_, &create_info, nullptr, &handle_);
    if (result != VK_SUCCESS) {
        throw std::runtime_error{ "Failed to create image view." };
    }
}

ImageView::ImageView(ImageView&& other) noexcept :
    device_{ other.device_ },
    handle_{ std::exchange(other.handle_, VK_NULL_HANDLE) } {}

ImageView::~ImageView() {
    vkDestroyImageView(device_, handle_, nullptr);
}

}
