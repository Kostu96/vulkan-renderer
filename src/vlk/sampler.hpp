#pragma once
#include "utils/non_copyable.hpp"

#include <volk/volk.h>

namespace vlk {

class Device;

struct SamplerDesc {
    VkFilter filter = VK_FILTER_LINEAR;
    VkSamplerMipmapMode mipmap_mode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    VkSamplerAddressMode address_mode = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
};

class Sampler final :
    NonCopyable {
public:
    Sampler(const Device& device, const SamplerDesc& desc);

    Sampler(Sampler&& other) noexcept;

    ~Sampler();

    operator VkSampler() const noexcept { return handle_; }
private:
    const Device& device_;
    VkSampler handle_ = VK_NULL_HANDLE;
};

}
