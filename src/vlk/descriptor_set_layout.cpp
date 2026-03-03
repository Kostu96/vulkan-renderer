#include "vlk/descriptor_set_layout.hpp"
#include "vlk/device.hpp"

#include <stdexcept>

namespace vlk {

DescriptorSetLayout::DescriptorSetLayout(const Device& device,
                                         std::span<const VkDescriptorSetLayoutBinding> bindings) :
    device_{ device }
{
    const VkDescriptorSetLayoutCreateInfo create_info = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
        .bindingCount = static_cast<uint32_t>(bindings.size()),
        .pBindings = bindings.data()
    };
    VkResult result = vkCreateDescriptorSetLayout(device, &create_info, nullptr, &handle_);
    if (result != VK_SUCCESS) {
        throw std::runtime_error{ "Failed to create Vulkan descriptor set layout." };
    }
}

DescriptorSetLayout::~DescriptorSetLayout() {
    vkDestroyDescriptorSetLayout(device_, handle_, nullptr);
}

}
