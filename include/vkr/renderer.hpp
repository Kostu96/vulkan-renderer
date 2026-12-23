#pragma once
#include "vkr/window_handle.hpp"

#include <glm/glm.hpp>

#include <cstdint>
#include <memory>
#include <span>
#include <string>

namespace vkr {

struct Vertex {
    glm::vec3 position;
    glm::vec3 color;
};

struct MeshHandle {
    std::uint32_t index;
};

struct Draw {
    MeshHandle mesh;
    glm::mat4 transform{ 1.0f };
};

struct Camera {
    glm::mat4 view{ 1.0f };
    float vertical_fov_radians = glm::radians(60.0f);
    float near_plane = 0.1f;
};

struct FrameDesc {
    Camera camera;
    std::span<const Draw> draws;
};

struct RendererDesc {
    std::string app_name;
    WindowHandle window;
    glm::uvec2 extent{ 0, 0 };
    bool enable_validation = false;
};

class Renderer final {
public:
    explicit Renderer(const RendererDesc& desc);
    ~Renderer();

    Renderer(Renderer&&) noexcept;
    Renderer& operator=(Renderer&&) noexcept;
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    void resize(glm::uvec2 extent);

    MeshHandle create_mesh(std::span<const Vertex> vertices, std::span<const std::uint32_t> indices);

    void render(const FrameDesc& frame);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}
