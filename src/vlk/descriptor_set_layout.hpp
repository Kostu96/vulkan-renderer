#pragma once
#include "utils/non_copyable.hpp"

#include <volk/volk.h>

#include <span>

namespace vlk {

class Device;

class DescriptorSetLayout final :
    NonCopyable {
public:
    DescriptorSetLayout(const Device& device,
                        std::span<const VkDescriptorSetLayoutBinding> bindings);

    DescriptorSetLayout(DescriptorSetLayout&& other) noexcept :
        device_{ other.device_ },
        handle_{ std::exchange(other.handle_, VK_NULL_HANDLE) } {}

    ~DescriptorSetLayout();

    const VkDescriptorSetLayout* ptr() const noexcept { return &handle_; }

    operator VkDescriptorSetLayout() const noexcept { return handle_; }
private:
    const Device& device_;
    VkDescriptorSetLayout handle_ = VK_NULL_HANDLE;
};

}
