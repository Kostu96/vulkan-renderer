#pragma once

namespace vkr {

#if defined(_WIN32)
struct WindowHandle {
    void* hinstance = nullptr;
    void* hwnd = nullptr;
};
#else
#error "vulkan-renderer: only Windows is supported for now"
#endif

}
