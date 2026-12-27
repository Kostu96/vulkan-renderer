#pragma once
#include <vkr/renderer.hpp>

#include <memory>

namespace samples {

class Sample {
public:
    virtual ~Sample() = default;

    virtual void render(vkr::Renderer& renderer, float time_seconds) = 0;
};

// Each sample defines these; sample_main.cpp runs the SDL application around them.
const char* sample_title();
std::unique_ptr<Sample> create_sample(vkr::Renderer& renderer);

}
