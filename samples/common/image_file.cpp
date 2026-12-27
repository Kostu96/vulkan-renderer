#include "image_file.hpp"

#include <SDL3/SDL.h>

#include <cstddef>
#include <cstring>
#include <format>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace samples {

namespace {

constexpr int RGBA_BYTES_PER_PIXEL = 4;

using SurfacePtr = std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)>;

std::string to_utf8(const std::filesystem::path& path) {
    const std::u8string text = path.u8string();
    return { text.begin(), text.end() };
}

}

void write_png(const std::filesystem::path& path, const vkr::CapturedImage& image) {
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path());
    }

    // SDL_SavePNG only reads an RGBA32 surface's pixels, so wrapping the const data is safe.
    const int width = static_cast<int>(image.extent.x);
    const SurfacePtr surface{ SDL_CreateSurfaceFrom(width, static_cast<int>(image.extent.y), SDL_PIXELFORMAT_RGBA32,
                                                    const_cast<std::uint8_t*>(image.pixels.data()),
                                                    width * RGBA_BYTES_PER_PIXEL),
                              SDL_DestroySurface };
    if (!surface || !SDL_SavePNG(surface.get(), to_utf8(path).c_str())) {
        throw std::runtime_error{ std::format("Failed to write '{}': {}", path.string(), SDL_GetError()) };
    }
}

vkr::CapturedImage read_png(const std::filesystem::path& path) {
    const SurfacePtr loaded{ SDL_LoadPNG(to_utf8(path).c_str()), SDL_DestroySurface };
    const SurfacePtr rgba{ loaded ? SDL_ConvertSurface(loaded.get(), SDL_PIXELFORMAT_RGBA32) : nullptr, SDL_DestroySurface };
    if (!rgba) {
        throw std::runtime_error{ std::format("Failed to read '{}': {}", path.string(), SDL_GetError()) };
    }

    const std::size_t row_size = static_cast<std::size_t>(rgba->w) * RGBA_BYTES_PER_PIXEL;
    vkr::CapturedImage image{
        .extent = { static_cast<unsigned>(rgba->w), static_cast<unsigned>(rgba->h) },
        .pixels = std::vector<std::uint8_t>(row_size * static_cast<std::size_t>(rgba->h))
    };
    const auto* rows = static_cast<const std::uint8_t*>(rgba->pixels);
    for (std::size_t y = 0; y < static_cast<std::size_t>(rgba->h); ++y) {
        std::memcpy(image.pixels.data() + y * row_size, rows + y * static_cast<std::size_t>(rgba->pitch), row_size);
    }

    return image;
}

}
