#include "vlk/sampler.hpp"
#include "vlk/device.hpp"

#include <stdexcept>
#include <utility>

namespace vlk {

Sampler::Sampler(const Device& device, const SamplerDesc& desc) :
    device_{ device }
{
    const VkSamplerCreateInfo create_info = {
        .sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
        .magFilter = desc.filter,
        .minFilter = desc.filter,
        .mipmapMode = desc.mipmap_mode,
        .addressModeU = desc.address_mode,
        .addressModeV = desc.address_mode,
        .addressModeW = desc.address_mode,
        .compareEnable = desc.compare_op.has_value(),
        .compareOp = desc.compare_op.value_or(VK_COMPARE_OP_NEVER),
        .maxLod = VK_LOD_CLAMP_NONE
    };
    VkResult result = vkCreateSampler(device_, &create_info, nullptr, &handle_);
    if (result != VK_SUCCESS) {
        throw std::runtime_error{ "Failed to create Vulkan sampler." };
    }
}

Sampler::Sampler(Sampler&& other) noexcept :
    device_{ other.device_ },
    handle_{ std::exchange(other.handle_, VK_NULL_HANDLE) } {}

Sampler::~Sampler() {
    vkDestroySampler(device_, handle_, nullptr);
}

}
