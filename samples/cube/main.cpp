#include "sdl_window.hpp"

#include <vkr/renderer.hpp>

#define SDL_MAIN_USE_CALLBACKS
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <iostream>
#include <print>
#include <stdexcept>

namespace {

constexpr glm::vec3 red{ 1.0f, 0.0f, 0.0f };
constexpr glm::vec3 cyan{ 0.0f, 1.0f, 1.0f };
constexpr glm::vec3 green{ 0.0f, 1.0f, 0.0f };
constexpr glm::vec3 magenta{ 1.0f, 0.0f, 1.0f };
constexpr glm::vec3 blue{ 0.0f, 0.0f, 1.0f };
constexpr glm::vec3 yellow{ 1.0f, 1.0f, 0.0f };

constexpr glm::vec3 pos_x{  1.0f,  0.0f,  0.0f };
constexpr glm::vec3 neg_x{ -1.0f,  0.0f,  0.0f };
constexpr glm::vec3 pos_y{  0.0f,  1.0f,  0.0f };
constexpr glm::vec3 neg_y{  0.0f, -1.0f,  0.0f };
constexpr glm::vec3 pos_z{  0.0f,  0.0f,  1.0f };
constexpr glm::vec3 neg_z{  0.0f,  0.0f, -1.0f };

// Each face is wound counter-clockwise when seen from outside the cube.
constexpr std::array<vkr::Vertex, 24> cube_vertices = {
    vkr::Vertex{ {  0.5f, -0.5f, -0.5f }, pos_x, red },
    vkr::Vertex{ {  0.5f,  0.5f, -0.5f }, pos_x, red },
    vkr::Vertex{ {  0.5f,  0.5f,  0.5f }, pos_x, red },
    vkr::Vertex{ {  0.5f, -0.5f,  0.5f }, pos_x, red },

    vkr::Vertex{ { -0.5f,  0.5f, -0.5f }, neg_x, cyan },
    vkr::Vertex{ { -0.5f, -0.5f, -0.5f }, neg_x, cyan },
    vkr::Vertex{ { -0.5f, -0.5f,  0.5f }, neg_x, cyan },
    vkr::Vertex{ { -0.5f,  0.5f,  0.5f }, neg_x, cyan },

    vkr::Vertex{ {  0.5f,  0.5f, -0.5f }, pos_y, green },
    vkr::Vertex{ { -0.5f,  0.5f, -0.5f }, pos_y, green },
    vkr::Vertex{ { -0.5f,  0.5f,  0.5f }, pos_y, green },
    vkr::Vertex{ {  0.5f,  0.5f,  0.5f }, pos_y, green },

    vkr::Vertex{ { -0.5f, -0.5f, -0.5f }, neg_y, magenta },
    vkr::Vertex{ {  0.5f, -0.5f, -0.5f }, neg_y, magenta },
    vkr::Vertex{ {  0.5f, -0.5f,  0.5f }, neg_y, magenta },
    vkr::Vertex{ { -0.5f, -0.5f,  0.5f }, neg_y, magenta },

    vkr::Vertex{ { -0.5f, -0.5f,  0.5f }, pos_z, blue },
    vkr::Vertex{ {  0.5f, -0.5f,  0.5f }, pos_z, blue },
    vkr::Vertex{ {  0.5f,  0.5f,  0.5f }, pos_z, blue },
    vkr::Vertex{ { -0.5f,  0.5f,  0.5f }, pos_z, blue },

    vkr::Vertex{ { -0.5f,  0.5f, -0.5f }, neg_z, yellow },
    vkr::Vertex{ {  0.5f,  0.5f, -0.5f }, neg_z, yellow },
    vkr::Vertex{ {  0.5f, -0.5f, -0.5f }, neg_z, yellow },
    vkr::Vertex{ { -0.5f, -0.5f, -0.5f }, neg_z, yellow }
};

constexpr std::array<std::uint32_t, 36> cube_indices = [] {
    std::array<std::uint32_t, 36> indices{};
    for (std::uint32_t face = 0; face < 6; ++face) {
        const std::uint32_t base = face * 4;
        const std::array<std::uint32_t, 6> quad = { base, base + 1, base + 2, base + 2, base + 3, base };
        std::ranges::copy(quad, indices.begin() + face * 6);
    }
    return indices;
}();

struct App {
    samples::WindowPtr window;
    vkr::Renderer renderer;
    vkr::MeshHandle cube;
    std::chrono::steady_clock::time_point start_time = std::chrono::steady_clock::now();
    bool minimized = false;
};

App* create_app() {
    auto window = samples::create_window("Cube", 1440, 900);

    vkr::RendererDesc desc{
        .app_name = "Cube",
        .window = samples::get_window_handle(window.get()),
        .extent = samples::get_window_extent(window.get()),
#ifndef NDEBUG
        .enable_validation = true
#endif
    };
    vkr::Renderer renderer{ desc };
    vkr::MeshHandle cube = renderer.create_mesh(cube_vertices, cube_indices);

    return new App{ std::move(window), std::move(renderer), cube };
}

void render_frame(App& app) {
    const float time = std::chrono::duration<float>(std::chrono::steady_clock::now() - app.start_time).count();

    const glm::mat4 spinning = glm::rotate(glm::mat4(1.0f), time * glm::radians(45.0f), glm::normalize(glm::vec3(1.0f, 1.0f, 1.0f)));

    const glm::mat4 orbit = glm::rotate(glm::mat4(1.0f), time * glm::radians(60.0f), glm::vec3(0.0f, 0.0f, 1.0f));
    const glm::mat4 orbiting = glm::scale(glm::translate(orbit, glm::vec3(1.2f, 0.0f, 0.0f)), glm::vec3(0.4f));

    // The orbiting cube is drawn last, so only the depth test hides it while it is behind the spinning one.
    const std::array draws = {
        vkr::Draw{ .mesh = app.cube, .transform = spinning },
        vkr::Draw{ .mesh = app.cube, .transform = orbiting }
    };

    const vkr::FrameDesc frame{
        .camera = {
            .view = glm::lookAt(glm::vec3(3.0f, 3.0f, 2.0f), glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(0.0f, 0.0f, 1.0f)),
            .vertical_fov_radians = glm::radians(45.0f),
            .near_plane = 0.1f
        },
        .sun = { .direction = { -0.5f, -0.3f, -1.0f } },
        .draws = draws
    };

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
