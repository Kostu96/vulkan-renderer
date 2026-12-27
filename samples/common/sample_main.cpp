#include "sample.hpp"
#include "sdl_window.hpp"

#define SDL_MAIN_USE_CALLBACKS
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <chrono>
#include <iostream>
#include <memory>
#include <print>
#include <stdexcept>

namespace {

struct App {
    samples::WindowPtr window;
    vkr::Renderer renderer;
    std::unique_ptr<samples::Sample> sample;
    std::chrono::steady_clock::time_point start_time = std::chrono::steady_clock::now();
    bool minimized = false;
};

App* create_app() {
    auto window = samples::create_window(samples::sample_title(), 1440, 900);

    vkr::RendererDesc desc{
        .app_name = samples::sample_title(),
        .window = samples::get_window_handle(window.get()),
        .extent = samples::get_window_extent(window.get()),
#ifndef NDEBUG
        .enable_validation = true
#endif
    };
    vkr::Renderer renderer{ desc };
    auto sample = samples::create_sample(renderer);

    return new App{ std::move(window), std::move(renderer), std::move(sample) };
}

void render_frame(App& app) {
    const float time = std::chrono::duration<float>(std::chrono::steady_clock::now() - app.start_time).count();
    app.sample->render(app.renderer, time);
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
