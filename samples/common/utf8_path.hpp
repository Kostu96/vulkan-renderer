#pragma once
#include <filesystem>
#include <string>
#include <string_view>

namespace samples {

// SDL passes UTF-8 command-line arguments and expects UTF-8 file names, but on Windows the narrow
// strings of std::filesystem::path use the ANSI code page.
inline std::filesystem::path path_from_utf8(std::string_view text) {
    return std::u8string{ text.begin(), text.end() };
}

inline std::string path_to_utf8(const std::filesystem::path& path) {
    const std::u8string text = path.u8string();
    return { text.begin(), text.end() };
}

}
