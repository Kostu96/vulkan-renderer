#pragma once
#include "utils/non_copyable.hpp"

#include <volk/volk.h>

#include <span>

namespace vlk {

class DescriptorSetLayout;
class Device;

class PipelineLayout final :
    NonCopyable {
public:
    PipelineLayout(const Device& device,
                   const DescriptorSetLayout& desc_set_layout,
                   std::span<const VkPushConstantRange> push_constant_ranges = {});

    ~PipelineLayout();

    operator VkPipelineLayout() const noexcept { return handle_; }
private:
    const Device& device_;
    VkPipelineLayout handle_ = VK_NULL_HANDLE;
};

}
