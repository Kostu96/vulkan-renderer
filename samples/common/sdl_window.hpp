#pragma once
#include <vkr/window_handle.hpp>

#include <glm/glm.hpp>

#include <memory>

struct SDL_Window;

namespace samples {

using WindowPtr = std::unique_ptr<SDL_Window, void(*)(SDL_Window*)>;

WindowPtr create_window(const char* title, int width, int height);

vkr::WindowHandle get_window_handle(SDL_Window* window);

glm::uvec2 get_window_extent(SDL_Window* window);

}
