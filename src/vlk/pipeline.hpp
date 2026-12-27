#pragma once
#include "utils/non_copyable.hpp"

#include <volk/volk.h>

#include <span>

namespace vlk {

class DescriptorSetLayout;
class Device;

struct GraphicsPipelineDesc {
    std::span<const VkPipelineShaderStageCreateInfo> stages;
    std::span<const VkVertexInputBindingDescription> vertex_bindings;
    std::span<const VkVertexInputAttributeDescription> vertex_attributes;
    VkCullModeFlags cull_mode = VK_CULL_MODE_BACK_BIT;
    VkFormat color_attachment_format = VK_FORMAT_UNDEFINED;
    // VK_FORMAT_UNDEFINED means no depth attachment, which also disables the depth test.
    VkFormat depth_attachment_format = VK_FORMAT_UNDEFINED;
    VkCompareOp depth_compare_op = VK_COMPARE_OP_ALWAYS;
    bool depth_write = true;
    std::span<const VkPushConstantRange> push_constant_ranges;
};

class Pipeline final :
    NonCopyable {
public:
    Pipeline(const Device& device, const DescriptorSetLayout& desc_set_layout, const GraphicsPipelineDesc& desc);

    ~Pipeline();

    const VkPipelineLayout get_layout() const noexcept { return layout_; }

    operator VkPipeline() const noexcept { return handle_; }
private:
    const Device& device_;
    VkPipeline handle_ = VK_NULL_HANDLE;
    VkPipelineLayout layout_ = VK_NULL_HANDLE;
};

}
