#include "sdl_window.hpp"

#include <vkr/renderer.hpp>

#define SDL_MAIN_USE_CALLBACKS
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <glm/gtc/matrix_transform.hpp>

#include <array>
#include <chrono>
#include <iostream>
#include <print>
#include <stdexcept>

namespace {

constexpr std::array<vkr::Vertex, 4> quad_vertices = {
    vkr::Vertex{ { -0.5f, -0.5f, 0.0f }, { 1.0f, 0.0f, 0.0f } },
    vkr::Vertex{ {  0.5f, -0.5f, 0.0f }, { 0.0f, 1.0f, 0.0f } },
    vkr::Vertex{ {  0.5f,  0.5f, 0.0f }, { 0.0f, 0.0f, 1.0f } },
    vkr::Vertex{ { -0.5f,  0.5f, 0.0f }, { 1.0f, 1.0f, 0.0f } }
};

constexpr std::array<std::uint32_t, 6> quad_indices = {
    0, 1, 2, 2, 3, 0
};

struct App {
    samples::WindowPtr window;
    vkr::Renderer renderer;
    vkr::MeshHandle quad;
    std::chrono::steady_clock::time_point start_time = std::chrono::steady_clock::now();
    bool minimized = false;
};

App* create_app() {
    auto window = samples::create_window("Quad", 1440, 900);

    vkr::RendererDesc desc{
        .app_name = "Quad",
        .window = samples::get_window_handle(window.get()),
        .extent = samples::get_window_extent(window.get()),
#ifndef NDEBUG
        .enable_validation = true
#endif
    };
    vkr::Renderer renderer{ desc };
    vkr::MeshHandle quad = renderer.create_mesh(quad_vertices, quad_indices);

    return new App{ std::move(window), std::move(renderer), quad };
}

void render_frame(App& app) {
    const float time = std::chrono::duration<float>(std::chrono::steady_clock::now() - app.start_time).count();
    const glm::uvec2 extent = samples::get_window_extent(app.window.get());

    const vkr::Draw draw{
        .mesh = app.quad,
        .transform = glm::rotate(glm::mat4(1.0f), time * glm::radians(90.0f), glm::vec3(0.0f, 0.0f, 1.0f))
    };

    vkr::FrameDesc frame{
        .view = glm::lookAt(glm::vec3(2.0f, 2.0f, 2.0f), glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(0.0f, 0.0f, 1.0f)),
        .projection = glm::perspective(glm::radians(45.0f),
                                       static_cast<float>(extent.x) / static_cast<float>(extent.y),
                                       0.1f, 10.0f),
        .draws = std::span{ &draw, 1 }
    };
    frame.projection[1][1] *= -1;

    app.renderer.render(frame);
}

}

SDL_AppResult SDL_AppInit(void** appstate, int argc, char* argv[]) {
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::println(std::cerr, "SDL_Init failed: {}.", SDL_GetError());
        return SDL_APP_FAILURE;
    }

    try {
        *appstate = create_app();
    }
    catch (const std::exception& e) {
        std::println(std::cerr, "{}", e.what());
        return SDL_APP_FAILURE;
    }

    return SDL_APP_CONTINUE;
}

SDL_AppResult SDL_AppEvent(void* appstate, SDL_Event* event) {
    App* app = static_cast<App*>(appstate);

    switch (event->type) {
    case SDL_EVENT_QUIT:
    case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
        return SDL_APP_SUCCESS;
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
        app->renderer.resize({ static_cast<unsigned>(event->window.data1), static_cast<unsigned>(event->window.data2) });
        break;
    case SDL_EVENT_WINDOW_MINIMIZED:
        app->minimized = true;
        break;
    case SDL_EVENT_WINDOW_RESTORED:
    case SDL_EVENT_WINDOW_MAXIMIZED:
        app->minimized = false;
        break;
    }

    return SDL_APP_CONTINUE;
}

SDL_AppResult SDL_AppIterate(void* appstate) {
    App* app = static_cast<App*>(appstate);
    if (app->minimized) {
        SDL_WaitEvent(nullptr);
        return SDL_APP_CONTINUE;
    }

    try {
        render_frame(*app);
    }
    catch (const std::exception& e) {
        std::println(std::cerr, "{}", e.what());
        return SDL_APP_FAILURE;
    }

    return SDL_APP_CONTINUE;
}

void SDL_AppQuit(void* appstate, SDL_AppResult result) {
    delete static_cast<App*>(appstate);
}
