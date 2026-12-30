#include "image_file.hpp"
#include "sample.hpp"
#include "sdl_window.hpp"
#include "utf8_path.hpp"

#define SDL_MAIN_USE_CALLBACKS
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <iostream>
#include <limits>
#include <memory>
#include <optional>
#include <print>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace {

// The samples still lay out their scenes with Z up. This turns a frame by -90 degrees about X into the
// renderer's Y-up world; the matrix entries are 0 and +-1, so the conversion is exact.
const glm::mat4 Z_UP_TO_Y_UP{ glm::vec4{ 1.0f, 0.0f, 0.0f, 0.0f }, glm::vec4{ 0.0f, 0.0f, -1.0f, 0.0f },
                              glm::vec4{ 0.0f, 1.0f, 0.0f, 0.0f }, glm::vec4{ 0.0f, 0.0f, 0.0f, 1.0f } };
const glm::mat4 Y_UP_TO_Z_UP = glm::transpose(Z_UP_TO_Y_UP);

glm::vec3 to_y_up_point(glm::vec3 point) {
    return Z_UP_TO_Y_UP * glm::vec4{ point, 1.0f };
}

glm::vec3 to_y_up_direction(glm::vec3 direction) {
    return Z_UP_TO_Y_UP * glm::vec4{ direction, 0.0f };
}

vkr::FrameDesc to_y_up(vkr::FrameDesc frame) {
    static std::vector<vkr::Draw> draws;
    static std::vector<vkr::PointLight> point_lights;
    static std::vector<vkr::SpotLight> spot_lights;

    draws.assign(frame.draws.begin(), frame.draws.end());
    for (vkr::Draw& draw : draws) {
        draw.transform = Z_UP_TO_Y_UP * draw.transform;
    }
    point_lights.assign(frame.point_lights.begin(), frame.point_lights.end());
    for (vkr::PointLight& light : point_lights) {
        light.position = to_y_up_point(light.position);
    }
    spot_lights.assign(frame.spot_lights.begin(), frame.spot_lights.end());
    for (vkr::SpotLight& light : spot_lights) {
        light.position = to_y_up_point(light.position);
        light.direction = to_y_up_direction(light.direction);
    }

    frame.camera.view = frame.camera.view * Y_UP_TO_Z_UP;
    frame.sun.light.direction = to_y_up_direction(frame.sun.light.direction);
    frame.draws = draws;
    frame.point_lights = point_lights;
    frame.spot_lights = spot_lights;
    return frame;
}

// Capturing runs advance time by a fixed step per frame, so a given frame always shows the same scene.
constexpr float CAPTURE_TIME_STEP_SECONDS = 1.0f / 60.0f;

// Drivers round shading slightly differently and may rasterize silhouette pixels differently, so a
// comparison accepts small channel differences and a small share of differing pixels. Lavapipe differs
// from the GPU that rendered the references by at most 1, except on edges: there drivers may cover one
// MSAA sample more or less, which shifts a whole row of an almost horizontal edge. Where the reference's
// 3x3 neighbourhood spans more than EDGE_CONTRAST in a channel, a pixel is therefore compared with the
// range the neighbourhood covers instead of with the reference pixel.
constexpr int CHANNEL_TOLERANCE = 4;
constexpr int EDGE_CONTRAST = 16;
constexpr double MAX_DIFFERING_PIXEL_FRACTION = 0.0001;

constexpr std::size_t RGBA_CHANNELS = 4;

struct Options {
    int window_width = 1440;
    int window_height = 900;
    std::optional<int> frame_limit;
    std::optional<int> warmup_frames;
    std::optional<std::filesystem::path> screenshot_path;
    std::optional<std::filesystem::path> reference_path;
    std::optional<vkr::SkyGradient> sky_gradient;
    std::optional<int> shadow_map_size;
    std::optional<int> msaa_samples;

    bool captures() const noexcept { return screenshot_path || reference_path; }
};

int parse_int(std::string_view option, std::string_view text, int minimum) {
    int value = 0;
    const char* const end = text.data() + text.size();
    const auto [parsed_end, error] = std::from_chars(text.data(), end, value);
    if (error != std::errc{} || parsed_end != end || value < minimum) {
        throw std::invalid_argument{ std::format("{} expects an integer of at least {}, got '{}'.", option, minimum, text) };
    }

    return value;
}

int parse_positive_int(std::string_view option, std::string_view text) {
    return parse_int(option, text, 1);
}

vkr::SkyGradient parse_sky_gradient(std::string_view option, std::string_view text) {
    if (text == "cubic") {
        return vkr::SkyGradient::Cubic;
    }
    if (text == "square-root") {
        return vkr::SkyGradient::SquareRoot;
    }
    if (text == "linear") {
        return vkr::SkyGradient::Linear;
    }

    throw std::invalid_argument{ std::format("{} expects cubic, square-root or linear, got '{}'.", option, text) };
}

Options parse_options(int argc, char* argv[]) {
    Options options;
    for (int i = 1; i < argc; ++i) {
        const std::string_view option = argv[i];
        const auto next_value = [&]() -> std::string_view {
            if (i + 1 == argc) {
                throw std::invalid_argument{ std::format("{} needs a value.", option) };
            }
            return argv[++i];
        };

        if (option == "--width") {
            options.window_width = parse_positive_int(option, next_value());
        }
        else if (option == "--height") {
            options.window_height = parse_positive_int(option, next_value());
        }
        else if (option == "--frames") {
            options.frame_limit = parse_positive_int(option, next_value());
        }
        else if (option == "--warmup-frames") {
            options.warmup_frames = parse_int(option, next_value(), 0);
        }
        else if (option == "--screenshot") {
            options.screenshot_path = samples::path_from_utf8(next_value());
        }
        else if (option == "--compare") {
            options.reference_path = samples::path_from_utf8(next_value());
        }
        else if (option == "--sky-gradient") {
            options.sky_gradient = parse_sky_gradient(option, next_value());
        }
        else if (option == "--shadow-map-size") {
            options.shadow_map_size = parse_positive_int(option, next_value());
        }
        else if (option == "--msaa") {
            options.msaa_samples = parse_positive_int(option, next_value());
        }
        else {
            throw std::invalid_argument{ std::format("Unknown argument '{}'.", option) };
        }
    }

    if (options.captures() && !options.frame_limit) {
        throw std::invalid_argument{ "--screenshot and --compare capture the last frame, so they need --frames." };
    }
    if (options.warmup_frames && !options.captures()) {
        throw std::invalid_argument{ "--warmup-frames skips to the captured frame, so it needs --screenshot or --compare." };
    }

    return options;
}

int channel_at(const vkr::CapturedImage& image, uint32_t x, uint32_t y, std::size_t channel) {
    return image.pixels[(static_cast<std::size_t>(y) * image.extent.x + x) * RGBA_CHANNELS + channel];
}

int pixel_difference(const vkr::CapturedImage& image, const vkr::CapturedImage& reference, glm::uvec2 pixel) {
    int direct_difference = 0;
    for (std::size_t channel = 0; channel < RGBA_CHANNELS; ++channel) {
        direct_difference = std::max(direct_difference, std::abs(channel_at(image, pixel.x, pixel.y, channel) - channel_at(reference, pixel.x, pixel.y, channel)));
    }
    // The neighbourhood contains the reference pixel, so it can only lower a difference.
    if (direct_difference <= CHANNEL_TOLERANCE) {
        return direct_difference;
    }

    bool on_edge = false;
    int neighbourhood_difference = 0;
    for (std::size_t channel = 0; channel < RGBA_CHANNELS; ++channel) {
        int low = std::numeric_limits<int>::max();
        int high = std::numeric_limits<int>::min();
        for (uint32_t y = pixel.y > 0 ? pixel.y - 1 : 0; y <= std::min(pixel.y + 1, reference.extent.y - 1); ++y) {
            for (uint32_t x = pixel.x > 0 ? pixel.x - 1 : 0; x <= std::min(pixel.x + 1, reference.extent.x - 1); ++x) {
                low = std::min(low, channel_at(reference, x, y, channel));
                high = std::max(high, channel_at(reference, x, y, channel));
            }
        }

        const int value = channel_at(image, pixel.x, pixel.y, channel);
        on_edge = on_edge || high - low > EDGE_CONTRAST;
        neighbourhood_difference = std::max({ neighbourhood_difference, low - value, value - high });
    }
    return on_edge ? neighbourhood_difference : direct_difference;
}

bool matches_reference(const vkr::CapturedImage& image, const std::filesystem::path& reference_path) {
    const vkr::CapturedImage reference = samples::read_png(reference_path);
    if (reference.extent != image.extent) {
        std::println(std::cerr, "The image is {}x{}, but the reference '{}' is {}x{}.",
                     image.extent.x, image.extent.y, samples::path_to_utf8(reference_path), reference.extent.x, reference.extent.y);
        return false;
    }

    std::size_t differing_pixels = 0;
    int largest_difference = 0;
    for (uint32_t y = 0; y < image.extent.y; ++y) {
        for (uint32_t x = 0; x < image.extent.x; ++x) {
            const int difference = pixel_difference(image, reference, { x, y });
            largest_difference = std::max(largest_difference, difference);
            if (difference > CHANNEL_TOLERANCE) {
                ++differing_pixels;
            }
        }
    }

    const std::size_t pixel_count = image.pixels.size() / RGBA_CHANNELS;
    const double differing_fraction = static_cast<double>(differing_pixels) / static_cast<double>(pixel_count);
    const bool matches = differing_fraction <= MAX_DIFFERING_PIXEL_FRACTION;
    std::println(matches ? std::cout : std::cerr,
                 "{} '{}': {} of {} pixels ({:.2f}%) differ by more than {}, the largest channel difference is {}.",
                 matches ? "Matches" : "Does not match", samples::path_to_utf8(reference_path), differing_pixels, pixel_count,
                 differing_fraction * 100.0, CHANNEL_TOLERANCE, largest_difference);
    return matches;
}

bool save_and_check_capture(const Options& options, const vkr::CapturedImage& image) {
    if (options.screenshot_path) {
        samples::write_png(*options.screenshot_path, image);
    }

    return !options.reference_path || matches_reference(image, *options.reference_path);
}

struct App {
    samples::WindowPtr window;
    vkr::Renderer renderer;
    std::unique_ptr<samples::Sample> sample;
    Options options;
    std::chrono::steady_clock::time_point start_time = std::chrono::steady_clock::now();
    int frame_index = 0;
    bool minimized = false;
};

// Every frame's scene depends only on its time, so a capture can skip the frames before its warm-up.
int first_frame_index(const Options& options) {
    if (!options.warmup_frames) {
        return 0;
    }

    return std::max(0, *options.frame_limit - 1 - *options.warmup_frames);
}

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
    if (options.sky_gradient) {
        desc.sky_gradient = *options.sky_gradient;
    }
    if (options.shadow_map_size) {
        desc.shadow_map_size = static_cast<std::uint32_t>(*options.shadow_map_size);
    }
    if (options.msaa_samples) {
        desc.msaa_samples = static_cast<std::uint32_t>(*options.msaa_samples);
    }
    vkr::Renderer renderer{ desc };
    auto sample = samples::create_sample(renderer);

    App* app = new App{ std::move(window), std::move(renderer), std::move(sample), options };
    app->frame_index = first_frame_index(options);
    return app;
}

float frame_time_seconds(const App& app) {
    if (app.options.captures()) {
        return static_cast<float>(app.frame_index) * CAPTURE_TIME_STEP_SECONDS;
    }

    return std::chrono::duration<float>(std::chrono::steady_clock::now() - app.start_time).count();
}

}

SDL_AppResult SDL_AppInit(void** appstate, int argc, char* argv[]) {
    Options options;
    try {
        options = parse_options(argc, argv);
    }
    catch (const std::invalid_argument& e) {
        std::println(std::cerr, "{}\nUsage: {} [--width <n>] [--height <n>] [--sky-gradient cubic|square-root|linear] [--shadow-map-size <n>] [--msaa <n>] [--frames <n> [--warmup-frames <n>] [--screenshot <png>] [--compare <png>]]",
                     e.what(), argv[0]);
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

    const bool is_last_frame = app->options.frame_limit && app->frame_index + 1 >= *app->options.frame_limit;
    try {
        const vkr::FrameDesc frame = to_y_up(app->sample->build_frame(frame_time_seconds(*app)));
        if (is_last_frame && app->options.captures()) {
            const auto image = app->renderer.render_and_capture(frame);
            if (!image) {
                return SDL_APP_CONTINUE;
            }
            return save_and_check_capture(app->options, *image) ? SDL_APP_SUCCESS : SDL_APP_FAILURE;
        }
        app->renderer.render(frame);
    }
    catch (const std::exception& e) {
        std::println(std::cerr, "{}", e.what());
        return SDL_APP_FAILURE;
    }

    ++app->frame_index;
    return is_last_frame ? SDL_APP_SUCCESS : SDL_APP_CONTINUE;
}

void SDL_AppQuit(void* appstate, SDL_AppResult result) {
    delete static_cast<App*>(appstate);
}
