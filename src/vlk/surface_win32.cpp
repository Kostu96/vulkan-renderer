#include "vlk/surface.hpp"
#include "vlk/instance.hpp"

#include <array>
#include <stdexcept>

namespace vlk {

Surface::Surface(const Instance& instance, const vkr::WindowHandle& window) :
    instance_{ instance }
{
    const VkWin32SurfaceCreateInfoKHR create_info = {
        .sType = VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR,
        .hinstance = static_cast<HINSTANCE>(window.hinstance),
        .hwnd = static_cast<HWND>(window.hwnd)
    };
    VkResult result = vkCreateWin32SurfaceKHR(instance, &create_info, nullptr, &handle_);
    if (result != VK_SUCCESS) {
        throw std::runtime_error{ "Failed to create Vulkan surface." };
    }
}

std::span<const char* const> Surface::get_required_instance_extensions() noexcept {
    static constexpr std::array<const char*, 2> extensions = {
        VK_KHR_SURFACE_EXTENSION_NAME,
        VK_KHR_WIN32_SURFACE_EXTENSION_NAME
    };
    return extensions;
}

}
