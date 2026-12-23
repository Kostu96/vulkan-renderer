#pragma once
#include "utils/non_copyable.hpp"

#include <volk/volk.h>

#include <span>

namespace vlk {

class DescriptorSetLayout;
class Device;

class Pipeline final :
    NonCopyable {
public:
    Pipeline(const Device& device,
             std::span<const VkPipelineShaderStageCreateInfo> stages,
             VkFormat color_attachment_format,
             VkFormat depth_attachment_format,
             VkCompareOp depth_compare_op,
             const VkVertexInputBindingDescription& vertex_binding_desc,
             std::span<const VkVertexInputAttributeDescription> vertex_attribute_descs,
             const DescriptorSetLayout& desc_set_layout,
             std::span<const VkPushConstantRange> push_constant_ranges = {});

    ~Pipeline();

    const VkPipelineLayout get_layout() const noexcept { return layout_; }

    operator VkPipeline() const noexcept { return handle_; }
private:
    const Device& device_;
    VkPipeline handle_ = VK_NULL_HANDLE;
    VkPipelineLayout layout_ = VK_NULL_HANDLE;
};

}
