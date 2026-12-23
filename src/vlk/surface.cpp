#include "vlk/surface.hpp"
#include "vlk/instance.hpp"

#include <algorithm>
#include <limits>
#include <utility>

namespace vlk {

Surface::Surface(Surface&& other) noexcept :
    instance_{ other.instance_ },
    handle_{ std::exchange(other.handle_, VK_NULL_HANDLE) } {}

Surface::~Surface() {
    vkDestroySurfaceKHR(instance_, handle_, nullptr);
}

VkExtent2D Surface::get_extent(const VkSurfaceCapabilitiesKHR& surface_caps, VkExtent2D window_extent) const noexcept {
    if (surface_caps.currentExtent.width != std::numeric_limits<uint32_t>::max()) {
        return surface_caps.currentExtent;
    }

    return {
        std::clamp(window_extent.width, surface_caps.minImageExtent.width, surface_caps.maxImageExtent.width),
        std::clamp(window_extent.height, surface_caps.minImageExtent.height, surface_caps.maxImageExtent.height)
    };
}

}
