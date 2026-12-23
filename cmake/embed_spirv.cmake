# Usage: cmake -DINPUT=<file.spv> -DOUTPUT=<file.hpp> -DSYMBOL=<name> -P embed_spirv.cmake
foreach(var INPUT OUTPUT SYMBOL)
    if(NOT DEFINED ${var})
        message(FATAL_ERROR "embed_spirv.cmake: ${var} is not set")
    endif()
endforeach()

file(READ "${INPUT}" hex HEX)

string(LENGTH "${hex}" hex_length)
math(EXPR remainder "${hex_length} % 8")
if(hex_length EQUAL 0 OR NOT remainder EQUAL 0)
    message(FATAL_ERROR "embed_spirv.cmake: ${INPUT} is not a sequence of 32-bit words")
endif()

# SPIR-V words are stored little-endian; reverse each 4-byte group into a 0x-prefixed word.
string(REGEX REPLACE "(..)(..)(..)(..)" "0x\\4\\3\\2\\1, " words "${hex}")
string(REPEAT "0x[0-9a-f]+, " 8 eight_words)
string(REGEX REPLACE "(${eight_words})" "\\1\n    " words "${words}")

file(WRITE "${OUTPUT}"
"#pragma once
#include <cstdint>

namespace vkr::shaders {

inline constexpr std::uint32_t ${SYMBOL}[] = {
    ${words}
};

}
")
