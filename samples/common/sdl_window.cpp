#include "sdl_window.hpp"

#include <SDL3/SDL.h>

#include <format>
#include <stdexcept>

namespace samples {

WindowPtr create_window(const char* title, int width, int height) {
    WindowPtr window{ SDL_CreateWindow(title, width, height, SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_RESIZABLE),
                      SDL_DestroyWindow };
    if (!window) {
        throw std::runtime_error{ std::format("Window creation failed: {}", SDL_GetError()) };
    }

    return window;
}

vkr::WindowHandle get_window_handle(SDL_Window* window) {
    SDL_PropertiesID props = SDL_GetWindowProperties(window);

#if defined(_WIN32)
    vkr::WindowHandle handle{
        .hinstance = SDL_GetPointerProperty(props, SDL_PROP_WINDOW_WIN32_INSTANCE_POINTER, nullptr),
        .hwnd = SDL_GetPointerProperty(props, SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr)
    };
    if (!handle.hinstance || !handle.hwnd) {
        throw std::runtime_error{ "Failed to get Win32 window handle from SDL." };
    }

    return handle;
#endif
}

glm::uvec2 get_window_extent(SDL_Window* window) {
    int width = 0;
    int height = 0;
    if (!SDL_GetWindowSizeInPixels(window, &width, &height)) {
        throw std::runtime_error{ std::format("Failed to get window size: {}", SDL_GetError()) };
    }

    return { static_cast<unsigned>(width), static_cast<unsigned>(height) };
}

}
