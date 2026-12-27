#pragma once
#include "utils/non_copyable.hpp"

#include "vlk/vma.hpp"

namespace vlk {

class MemoryAllocator;

class Buffer final :
    NonCopyable {
public:
    Buffer(const vlk::MemoryAllocator& allocator,
           VkDeviceSize size,
           VkBufferUsageFlags usage,
           VmaAllocationCreateFlags flags);

    Buffer(Buffer&& other) noexcept;

    ~Buffer();

    void copy_memory_to_allocation(const void* memory, VkDeviceSize size, VkDeviceSize offset = 0) const;

    void copy_allocation_to_memory(void* memory, VkDeviceSize size, VkDeviceSize offset = 0) const;

    VkDeviceSize get_size() const noexcept { return size_; }

    void* get_mapped_ptr() const noexcept { return mapped_ptr_; }

    VkBuffer* ptr() noexcept { return &buffer_; }

    operator VkBuffer() const noexcept { return buffer_; }
private:
    const vlk::MemoryAllocator& allocator_;
    VkBuffer buffer_ = VK_NULL_HANDLE;
    VmaAllocation allocation_ = nullptr;
    VkDeviceSize size_ = 0;
    void* mapped_ptr_ = nullptr;
};

}
