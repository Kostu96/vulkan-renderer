#include "image_file.hpp"

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include <stb_image.h>
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

#include <format>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <vector>

namespace samples {

namespace {

constexpr int RGBA_CHANNELS = 4;

}

void write_png(const std::filesystem::path& path, const vkr::CapturedImage& image) {
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path());
    }

    std::ofstream file{ path, std::ios::binary };
    const auto write_to_file = [](void* context, void* data, int size) {
        static_cast<std::ofstream*>(context)->write(static_cast<const char*>(data), size);
    };
    const int width = static_cast<int>(image.extent.x);
    const int height = static_cast<int>(image.extent.y);
    const bool written = stbi_write_png_to_func(write_to_file, &file, width, height, RGBA_CHANNELS,
                                                image.pixels.data(), width * RGBA_CHANNELS) != 0;
    if (!written || !file) {
        throw std::runtime_error{ std::format("Failed to write '{}'.", path.string()) };
    }
}

vkr::CapturedImage read_png(const std::filesystem::path& path) {
    std::ifstream file{ path, std::ios::binary };
    if (!file.is_open()) {
        throw std::runtime_error{ std::format("Failed to open '{}'.", path.string()) };
    }
    const std::vector<unsigned char> contents{ std::istreambuf_iterator<char>{ file }, std::istreambuf_iterator<char>{} };

    int width = 0;
    int height = 0;
    int file_channels = 0;
    stbi_uc* pixels = stbi_load_from_memory(contents.data(), static_cast<int>(contents.size()),
                                            &width, &height, &file_channels, RGBA_CHANNELS);
    if (!pixels) {
        throw std::runtime_error{ std::format("Failed to decode '{}': {}.", path.string(), stbi_failure_reason()) };
    }

    vkr::CapturedImage image{
        .extent = { static_cast<unsigned>(width), static_cast<unsigned>(height) },
        .pixels = std::vector<std::uint8_t>(pixels, pixels + static_cast<std::size_t>(width) * height * RGBA_CHANNELS)
    };
    stbi_image_free(pixels);
    return image;
}

}
