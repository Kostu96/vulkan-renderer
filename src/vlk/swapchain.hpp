#pragma once
#include "utils/non_copyable.hpp"
#include "vlk/image_view.hpp"
#include "vlk/semaphore.hpp"

#include <volk/volk.h>

#include <vector>

namespace vlk {

class Device;
class Surface;

class Swapchain final :
    NonCopyable {
public:
    Swapchain(const Device& device,
              const Surface& surface,
              VkSurfaceFormatKHR format,
              uint32_t image_count,
              VkExtent2D window_extent);

    ~Swapchain();

    // Returns false and leaves the swapchain untouched when the window has zero area (e.g. minimised).
    // The caller must make sure the GPU no longer uses the current swapchain images.
    bool recreate(VkExtent2D window_extent);

    const VkSwapchainKHR* ptr() const noexcept { return &handle_; }

    VkExtent2D get_extent() const noexcept { return extent_; }

    VkImageUsageFlags get_image_usage() const noexcept { return image_usage_; }

    struct NextImage {
        VkImage image;
        VkImageView image_view;
        const Semaphore* render_finished_semaphore;
        uint32_t image_index;
        bool should_recreate_swapchain;
    };
    NextImage acquire_next_image(const Semaphore& semaphore) const;

    operator VkSwapchainKHR() const noexcept { return handle_; }
private:
    void create(const VkSurfaceCapabilitiesKHR& surface_caps, VkExtent2D extent, VkSwapchainKHR old_swapchain);
    void destroy_image_resources() noexcept;

    const Device& device_;
    const Surface& surface_;
    VkSurfaceFormatKHR format_;
    VkPresentModeKHR present_mode_;
    uint32_t requested_image_count_;
    VkExtent2D extent_ = {};
    VkImageUsageFlags image_usage_ = 0;
    VkSwapchainKHR handle_ = VK_NULL_HANDLE;
    std::vector<VkImage> images_;
    std::vector<ImageView> image_views_;
    std::vector<Semaphore> render_finished_semaphores_;
};

}
