#include "vlk/pipeline_layout.hpp"
#include "vlk/descriptor_set_layout.hpp"
#include "vlk/device.hpp"

#include <stdexcept>

namespace vlk {

PipelineLayout::PipelineLayout(const Device& device,
                               const DescriptorSetLayout& desc_set_layout,
                               std::span<const VkPushConstantRange> push_constant_ranges) :
    device_{ device }
{
    const VkPipelineLayoutCreateInfo create_info = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
        .setLayoutCount = 1,
        .pSetLayouts = desc_set_layout.ptr(),
        .pushConstantRangeCount = static_cast<uint32_t>(push_constant_ranges.size()),
        .pPushConstantRanges = push_constant_ranges.data()
    };
    VkResult result = vkCreatePipelineLayout(device, &create_info, nullptr, &handle_);
    if (result != VK_SUCCESS) {
        throw std::runtime_error{ "Failed to create Vulkan pipeline layout." };
    }
}

PipelineLayout::~PipelineLayout() {
    vkDestroyPipelineLayout(device_, handle_, nullptr);
}

}
