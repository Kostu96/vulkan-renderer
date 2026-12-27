#include "vlk/buffer.hpp"
#include "vlk/memory_allocator.hpp"

#include <stdexcept>
#include <utility>

namespace vlk {

Buffer::Buffer(const vlk::MemoryAllocator& allocator,
               VkDeviceSize size,
               VkBufferUsageFlags usage,
               VmaAllocationCreateFlags flags) :
    allocator_{ allocator },
    size_{ size }
{
    const VkBufferCreateInfo buffer_create_info = {
            .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
            .size = size,
            .usage = usage
    };
    const VmaAllocationCreateInfo alloc_create_info = {
        .flags = flags,
        .usage = VMA_MEMORY_USAGE_AUTO
    };
    VmaAllocationInfo alloc_info;
    VkResult result = vmaCreateBuffer(allocator, &buffer_create_info, &alloc_create_info, &buffer_, &allocation_, &alloc_info);
    if (result != VK_SUCCESS) {
        throw std::runtime_error{ "Failed to create buffer." };
    }

    mapped_ptr_ = alloc_info.pMappedData;
}

Buffer::Buffer(Buffer&& other) noexcept :
    allocator_{ other.allocator_ },
    buffer_{ std::exchange(other.buffer_, VK_NULL_HANDLE) },
    allocation_{ std::exchange(other.allocation_, nullptr) },
    size_{ std::exchange(other.size_, 0) },
    mapped_ptr_{ std::exchange(other.mapped_ptr_, nullptr) } {}

Buffer::~Buffer() {
    vmaDestroyBuffer(allocator_, buffer_, allocation_);
}

void Buffer::copy_memory_to_allocation(const void* memory,
                                       VkDeviceSize size,
                                       VkDeviceSize offset) const {
    VkResult result = vmaCopyMemoryToAllocation(allocator_, memory, allocation_, offset, size);
    if (result != VK_SUCCESS) {
        throw std::runtime_error{ "Failed to copy memory to allocation." };
    }
}

void Buffer::copy_allocation_to_memory(void* memory,
                                       VkDeviceSize size,
                                       VkDeviceSize offset) const {
    VkResult result = vmaCopyAllocationToMemory(allocator_, allocation_, offset, memory, size);
    if (result != VK_SUCCESS) {
        throw std::runtime_error{ "Failed to copy allocation to memory." };
    }
}

}
