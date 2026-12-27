#include "sample.hpp"
#include "sdl_window.hpp"

#define SDL_MAIN_USE_CALLBACKS
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <charconv>
#include <chrono>
#include <format>
#include <iostream>
#include <memory>
#include <optional>
#include <print>
#include <stdexcept>
#include <string_view>

namespace {

struct Options {
    int window_width = 1440;
    int window_height = 900;
    std::optional<int> frame_limit;
};

int parse_positive_int(std::string_view option, std::string_view text) {
    int value = 0;
    const char* const end = text.data() + text.size();
    const auto [parsed_end, error] = std::from_chars(text.data(), end, value);
    if (error != std::errc{} || parsed_end != end || value <= 0) {
        throw std::invalid_argument{ std::format("{} expects a positive integer, got '{}'.", option, text) };
    }

    return value;
}

Options parse_options(int argc, char* argv[]) {
    Options options;
    for (int i = 1; i < argc; ++i) {
        const std::string_view option = argv[i];
        const auto next_value = [&] {
            if (i + 1 == argc) {
                throw std::invalid_argument{ std::format("{} needs a value.", option) };
            }
            return parse_positive_int(option, argv[++i]);
        };

        if (option == "--width") {
            options.window_width = next_value();
        }
        else if (option == "--height") {
            options.window_height = next_value();
        }
        else if (option == "--frames") {
            options.frame_limit = next_value();
        }
        else {
            throw std::invalid_argument{ std::format("Unknown argument '{}'.", option) };
        }
    }

    return options;
}

struct App {
    samples::WindowPtr window;
    vkr::Renderer renderer;
    std::unique_ptr<samples::Sample> sample;
    std::optional<int> frame_limit;
    std::chrono::steady_clock::time_point start_time = std::chrono::steady_clock::now();
    int frames_rendered = 0;
    bool minimized = false;
};

App* create_app(const Options& options) {
    auto window = samples::create_window(samples::sample_title(), options.window_width, options.window_height);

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

    return new App{ std::move(window), std::move(renderer), std::move(sample), options.frame_limit };
}

void render_frame(App& app) {
    const float time = std::chrono::duration<float>(std::chrono::steady_clock::now() - app.start_time).count();
    app.sample->render(app.renderer, time);
}

}

SDL_AppResult SDL_AppInit(void** appstate, int argc, char* argv[]) {
    Options options;
    try {
        options = parse_options(argc, argv);
    }
    catch (const std::invalid_argument& e) {
        std::println(std::cerr, "{}\nUsage: {} [--width <n>] [--height <n>] [--frames <n>]", e.what(), argv[0]);
        return SDL_APP_FAILURE;
    }

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::println(std::cerr, "SDL_Init failed: {}.", SDL_GetError());
        return SDL_APP_FAILURE;
    }

    try {
        *appstate = create_app(options);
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

    ++app->frames_rendered;
    if (app->frame_limit && app->frames_rendered >= *app->frame_limit) {
        return SDL_APP_SUCCESS;
    }

    return SDL_APP_CONTINUE;
}

void SDL_AppQuit(void* appstate, SDL_AppResult result) {
    delete static_cast<App*>(appstate);
}
