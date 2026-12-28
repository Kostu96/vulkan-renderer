#include "vlk/queue.hpp"
#include "vlk/command_buffer.hpp"
#include "vlk/fence.hpp"
#include "vlk/semaphore.hpp"
#include "vlk/swapchain.hpp"

#include <stdexcept>

namespace vlk {

void Queue::submit(VkCommandBuffer cmd_buffer,
                   const Semaphore* wait_semaphore,
                   VkPipelineStageFlags2 wait_stage,
                   const Semaphore* signal_semaphore,
                   const Fence* fence) const {
    const VkSemaphoreSubmitInfo wait_info = {
        .sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO,
        .semaphore = wait_semaphore != nullptr ? *wait_semaphore : VK_NULL_HANDLE,
        .stageMask = wait_stage
    };
    const VkCommandBufferSubmitInfo cmd_buffer_info = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO,
        .commandBuffer = cmd_buffer
    };
    // Signals once all commands have finished, as vkQueueSubmit does.
    const VkSemaphoreSubmitInfo signal_info = {
        .sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO,
        .semaphore = signal_semaphore != nullptr ? *signal_semaphore : VK_NULL_HANDLE,
        .stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT
    };
    const VkSubmitInfo2 info = {
        .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2,
        .waitSemaphoreInfoCount = wait_semaphore != nullptr ? 1u : 0u,
        .pWaitSemaphoreInfos = &wait_info,
        .commandBufferInfoCount = 1,
        .pCommandBufferInfos = &cmd_buffer_info,
        .signalSemaphoreInfoCount = signal_semaphore != nullptr ? 1u : 0u,
        .pSignalSemaphoreInfos = &signal_info
    };
    VkResult result = vkQueueSubmit2(handle_, 1, &info, fence != nullptr ? *fence : VK_NULL_HANDLE);
    if (result != VK_SUCCESS) {
        throw std::runtime_error("Failed to submit to a queue.");
    }
}

bool Queue::present(const Swapchain& swapchain, const Semaphore& wait_semaphore, uint32_t image_index) const {
    const VkPresentInfoKHR info = {
        .sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR,
        .waitSemaphoreCount = 1,
        .pWaitSemaphores = wait_semaphore.ptr(),
        .swapchainCount = 1,
        .pSwapchains = swapchain.ptr(),
        .pImageIndices = &image_index,
    };
    VkResult result = vkQueuePresentKHR(handle_, &info);
    if (result != VK_SUCCESS && result != VK_SUBOPTIMAL_KHR && result != VK_ERROR_OUT_OF_DATE_KHR) {
        throw std::runtime_error("Failed to present to a queue.");
    }

    return (result == VK_SUBOPTIMAL_KHR || result == VK_ERROR_OUT_OF_DATE_KHR);
}

void Queue::wait_idle() const {
    VkResult result = vkQueueWaitIdle(handle_);
    if (result != VK_SUCCESS) {
        throw std::runtime_error("Failed to idle on a queue.");
    }
}

}
