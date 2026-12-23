#include "vlk/shader_module.hpp"
#include "vlk/device.hpp"

#include <stdexcept>

namespace vlk {

ShaderModule::ShaderModule(const Device& device, std::span<const std::uint32_t> spirv) :
    device_{ device }
{
    constexpr std::uint32_t spirv_magic = 0x07230203;
    if (spirv.empty() || spirv[0] != spirv_magic) {
        throw std::runtime_error{ "Not a valid SPIR-V module." };
    }

    const VkShaderModuleCreateInfo create_info = {
        .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
        .codeSize = spirv.size_bytes(),
        .pCode = spirv.data()
    };
    VkResult result = vkCreateShaderModule(device, &create_info, nullptr, &handle_);
    if (result != VK_SUCCESS) {
        throw std::runtime_error{ "Failed to create Vulkan shader module." };
    }
}

ShaderModule::~ShaderModule() {
    vkDestroyShaderModule(device_, handle_, nullptr);
}

}
