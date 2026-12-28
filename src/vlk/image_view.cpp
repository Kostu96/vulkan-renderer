#include "vlk/image_view.hpp"
#include "vlk/device.hpp"

#include <stdexcept>
#include <utility>

namespace vlk {

ImageView::ImageView(const Device& device,
                     VkImage image,
                     VkFormat format,
                     VkImageViewType view_type,
                     const VkImageSubresourceRange& range) :
    device_{ device }
{
    const VkImageViewCreateInfo create_info = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
        .image = image,
        .viewType = view_type,
        .format = format,
        .subresourceRange = range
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
