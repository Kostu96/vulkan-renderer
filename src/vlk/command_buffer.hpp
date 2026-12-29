#pragma once
#include "utils/non_copyable.hpp"

#include <volk/volk.h>

namespace vlk {

class Buffer;
class Pipeline;

class CommandBuffer final :
    NonCopyable {
public:
    void begin(VkCommandBufferUsageFlags flags = {}) const;

    void end() const;

    // A color load_op of CLEAR clears to zero. Without depth_image_view the pass has no depth attachment.
    // With resolve_image_view the color samples are averaged into it at the end of the pass and the
    // multisampled color image itself is not stored.
    void begin_rendering(VkExtent2D render_extent,
                         VkImageView image_view,
                         VkAttachmentLoadOp load_op,
                         VkImageView depth_image_view = VK_NULL_HANDLE,
                         VkClearValue clear_depth = {},
                         VkImageView resolve_image_view = VK_NULL_HANDLE) const noexcept;

    // Clears the depth attachment and keeps what the pass renders, for a later pass to read.
    void begin_depth_only_rendering(VkExtent2D render_extent, VkImageView depth_image_view, VkClearValue clear_depth) const noexcept;

    void end_rendering() const noexcept;

    void bind_pipeline(const Pipeline& pipeline, VkPipelineBindPoint bind_point) const noexcept;

    void copy_buffer(const Buffer& src_buffer, const Buffer& dst_buffer, VkDeviceSize dst_offset = 0) const noexcept;

    const VkCommandBuffer* ptr() const noexcept { return &handle_; }

    operator VkCommandBuffer() const noexcept { return handle_; }
private:
    friend class CommandPool;

    explicit CommandBuffer(VkCommandBuffer handle) noexcept :
        handle_{ handle } {}

    VkCommandBuffer handle_ = VK_NULL_HANDLE;
};

}
