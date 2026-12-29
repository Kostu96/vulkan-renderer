#include "vlk/command_buffer.hpp"

#include "vlk/buffer.hpp"
#include "vlk/command_pool.hpp"
#include "vlk/device.hpp"
#include "vlk/pipeline.hpp"

#include <stdexcept>

namespace vlk {

void CommandBuffer::begin(VkCommandBufferUsageFlags flags) const {
    const VkCommandBufferBeginInfo info = {
           .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
           .flags = flags
    };
    VkResult result = vkBeginCommandBuffer(handle_, &info);
    if (result != VK_SUCCESS) {
        throw std::runtime_error{ "Failed to begin Vulkan command buffer." };
    }
}

void CommandBuffer::end() const {
    VkResult result = vkEndCommandBuffer(handle_);
    if (result != VK_SUCCESS) {
        throw std::runtime_error{ "Failed to end Vulkan command buffer." };
    }
}

void CommandBuffer::begin_rendering(VkExtent2D render_extent,
                                    VkImageView image_view,
                                    VkAttachmentLoadOp load_op,
                                    VkImageView depth_image_view,
                                    VkClearValue clear_depth,
                                    VkImageView resolve_image_view) const noexcept {
    const bool resolve = resolve_image_view != VK_NULL_HANDLE;
    const VkRenderingAttachmentInfo attachment_info = {
        .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
        .imageView = image_view,
        .imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
        .resolveMode = resolve ? VK_RESOLVE_MODE_AVERAGE_BIT : VK_RESOLVE_MODE_NONE,
        .resolveImageView = resolve_image_view,
        .resolveImageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
        .loadOp = load_op,
        .storeOp = resolve ? VK_ATTACHMENT_STORE_OP_DONT_CARE : VK_ATTACHMENT_STORE_OP_STORE
    };

    const VkRenderingAttachmentInfo depth_attachment_info = {
        .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
        .imageView = depth_image_view,
        .imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
        .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
        .storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE,
        .clearValue = clear_depth
    };

    const VkRenderingInfo rendering_info = {
        .sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
        .renderArea = {.offset = { 0, 0 }, .extent = render_extent },
        .layerCount = 1,
        .colorAttachmentCount = 1,
        .pColorAttachments = &attachment_info,
        .pDepthAttachment = depth_image_view != VK_NULL_HANDLE ? &depth_attachment_info : nullptr
    };
    vkCmdBeginRendering(handle_, &rendering_info);
}

void CommandBuffer::begin_depth_only_rendering(VkExtent2D render_extent, VkImageView depth_image_view, VkClearValue clear_depth) const noexcept {
    const VkRenderingAttachmentInfo depth_attachment_info = {
        .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
        .imageView = depth_image_view,
        .imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
        .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
        .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
        .clearValue = clear_depth
    };

    const VkRenderingInfo rendering_info = {
        .sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
        .renderArea = { .offset = { 0, 0 }, .extent = render_extent },
        .layerCount = 1,
        .pDepthAttachment = &depth_attachment_info
    };
    vkCmdBeginRendering(handle_, &rendering_info);
}

void CommandBuffer::end_rendering() const noexcept {
    vkCmdEndRendering(handle_);
}

void CommandBuffer::bind_pipeline(const Pipeline& pipeline, VkPipelineBindPoint bind_point) const noexcept {
    vkCmdBindPipeline(handle_, bind_point, pipeline);
}

void CommandBuffer::copy_buffer(const Buffer& src_buffer, const Buffer& dst_buffer, VkDeviceSize dst_offset) const noexcept {
    const VkBufferCopy region{ 0, dst_offset, src_buffer.get_size() };
    vkCmdCopyBuffer(handle_, src_buffer, dst_buffer, 1, &region);
}

}
