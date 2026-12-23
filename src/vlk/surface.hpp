#pragma once
#include "utils/non_copyable.hpp"
#include "vkr/window_handle.hpp"

#include <volk/volk.h>

#include <span>

namespace vlk {

class Instance;

class Surface final :
    NonCopyable {
public:
    Surface(const Instance& instance, const vkr::WindowHandle& window);

    Surface(Surface&& other) noexcept;

    ~Surface();

    // Used when the surface leaves the extent up to the swapchain, e.g. on Wayland.
    VkExtent2D get_extent(const VkSurfaceCapabilitiesKHR& surface_caps, VkExtent2D window_extent) const noexcept;

    operator VkSurfaceKHR() const noexcept { return handle_; }

    static std::span<const char* const> get_required_instance_extensions() noexcept;
private:
    const Instance& instance_;
    VkSurfaceKHR handle_ = VK_NULL_HANDLE;
};

}
