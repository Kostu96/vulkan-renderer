#include "vlk/descriptor_pool.hpp"
#include "vlk/device.hpp"
#include "vlk/descriptor_set_layout.hpp"

#include <stdexcept>

namespace vlk {

DescriptorPool::DescriptorPool(const Device& device, uint32_t count) :
    device_{ device }
{
    const VkDescriptorPoolSize pool_size = {
        .type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
        .descriptorCount = count
    };
    const VkDescriptorPoolCreateInfo create_info = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
        .maxSets = count,
        .poolSizeCount = 1,
        .pPoolSizes = &pool_size
    };
    VkResult result = vkCreateDescriptorPool(device, &create_info, nullptr, &handle_);
    if (result != VK_SUCCESS) {
        throw std::runtime_error{ "Failed to create Vulkan descriptor pool." };
    }
}

DescriptorPool::~DescriptorPool() {
    vkDestroyDescriptorPool(device_, handle_, nullptr);
}

std::vector<VkDescriptorSet> DescriptorPool::allocate_descriptor_sets(std::span<const DescriptorSetLayout> layouts) const {
    std::vector<VkDescriptorSetLayout> vk_layouts;
    vk_layouts.reserve(layouts.size());
    for (VkDescriptorSetLayout layout : layouts) {
        vk_layouts.push_back(layout);
    }
    
    const VkDescriptorSetAllocateInfo alloc_info = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
        .descriptorPool = handle_,
        .descriptorSetCount = static_cast<uint32_t>(vk_layouts.size()),
        .pSetLayouts = vk_layouts.data()
    };
    std::vector<VkDescriptorSet> vk_handles(vk_layouts.size());
    VkResult result = vkAllocateDescriptorSets(device_, &alloc_info, vk_handles.data());
    if (result != VK_SUCCESS) {
        throw std::runtime_error{ "Failed to allocate Vulkan descriptor sets." };
    }

    return vk_handles;
}

void DescriptorPool::free_descriptor_sets(std::span<const VkDescriptorSet> desc_sets) const {
    vkFreeDescriptorSets(device_, handle_, static_cast<uint32_t>(desc_sets.size()), desc_sets.data());
}

}
