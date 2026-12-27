#pragma once
#include <vkr/renderer.hpp>

#include <filesystem>

namespace samples {

void write_png(const std::filesystem::path& path, const vkr::CapturedImage& image);

vkr::CapturedImage read_png(const std::filesystem::path& path);

}
