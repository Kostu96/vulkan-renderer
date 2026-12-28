#pragma once
#include "utils/non_copyable.hpp"

#include <volk/volk.h>

#include <span>

namespace vlk {

class Device;
class PipelineLayout;

struct GraphicsPipelineDesc {
    std::span<const VkPipelineShaderStageCreateInfo> stages;
    std::span<const VkVertexInputBindingDescription> vertex_bindings;
    std::span<const VkVertexInputAttributeDescription> vertex_attributes;
    VkCullModeFlags cull_mode = VK_CULL_MODE_BACK_BIT;
    // VK_FORMAT_UNDEFINED means no color attachment.
    VkFormat color_attachment_format = VK_FORMAT_UNDEFINED;
    // VK_FORMAT_UNDEFINED means no depth attachment, which also disables the depth test.
    VkFormat depth_attachment_format = VK_FORMAT_UNDEFINED;
    VkCompareOp depth_compare_op = VK_COMPARE_OP_ALWAYS;
    bool depth_write = true;
    // Clamps depth to the viewport's range instead of clipping geometry at the near and far planes.
    // Needs the depthClamp device feature.
    bool depth_clamp = false;
    // Blends the output over the attachment: rgb = src.rgb + dst.rgb * (1 - src.a).
    bool premultiplied_alpha_blend = false;
};

class Pipeline final :
    NonCopyable {
public:
    Pipeline(const Device& device, const PipelineLayout& layout, const GraphicsPipelineDesc& desc);

    ~Pipeline();

    operator VkPipeline() const noexcept { return handle_; }
private:
    const Device& device_;
    VkPipeline handle_ = VK_NULL_HANDLE;
};

}
