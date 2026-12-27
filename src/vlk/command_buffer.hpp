#pragma once
#include "utils/non_copyable.hpp"

#include <volk/volk.h>

#include <optional>

namespace vlk {

class Buffer;
class Pipeline;

class CommandBuffer final :
    NonCopyable {
public:
    void begin(VkCommandBufferUsageFlags flags = {}) const;

    void end() const;

    // Without clear_color the color attachment's previous contents are undefined, for passes that
    // overwrite every pixel. Without depth_image_view the pass has no depth attachment.
    void begin_rendering(VkExtent2D render_extent,
                         VkImageView image_view,
                         std::optional<VkClearValue> clear_color,
                         VkImageView depth_image_view = VK_NULL_HANDLE,
                         VkClearValue clear_depth = {}) const noexcept;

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
