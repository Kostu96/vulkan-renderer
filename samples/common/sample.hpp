#pragma once
#include <vkr/renderer.hpp>

#include <memory>

namespace samples {

inline constexpr float BLOOM_STRENGTH = 0.03f;

class Sample {
public:
    virtual ~Sample() = default;

    // The returned frame may refer to the sample's own storage, which must stay valid until the next call.
    virtual vkr::FrameDesc build_frame(float time_seconds) = 0;
};

// Each sample defines these; sample_main.cpp runs the SDL application around them.
const char* sample_title();
std::unique_ptr<Sample> create_sample(vkr::Renderer& renderer);

}
