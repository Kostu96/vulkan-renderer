#pragma once
#include "utils/non_copyable.hpp"

#include <volk/volk.h>

#include <span>
#include <vector>

namespace vlk {

class DescriptorSetLayout;
class Device;

class DescriptorPool final :
    NonCopyable {
public:
    DescriptorPool(const Device& device, uint32_t max_sets, std::span<const VkDescriptorPoolSize> pool_sizes);

    ~DescriptorPool();

    std::vector<VkDescriptorSet> allocate_descriptor_sets(const DescriptorSetLayout& layout, uint32_t count) const;

    void free_descriptor_sets(std::span<const VkDescriptorSet> desc_sets) const;

    operator VkDescriptorPool() const noexcept { return handle_; }
private:
    const Device& device_;
    VkDescriptorPool handle_ = VK_NULL_HANDLE;
};

}
