#include "sample.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <memory>

namespace {

constexpr glm::vec3 pos_x{  1.0f,  0.0f,  0.0f };
constexpr glm::vec3 neg_x{ -1.0f,  0.0f,  0.0f };
constexpr glm::vec3 pos_y{  0.0f,  1.0f,  0.0f };
constexpr glm::vec3 neg_y{  0.0f, -1.0f,  0.0f };
constexpr glm::vec3 pos_z{  0.0f,  0.0f,  1.0f };
constexpr glm::vec3 neg_z{  0.0f,  0.0f, -1.0f };

// Each face is wound counter-clockwise when seen from outside the cube.
constexpr std::array<vkr::Vertex, 24> cube_vertices = {
    vkr::Vertex{ {  0.5f, -0.5f, -0.5f }, pos_x },
    vkr::Vertex{ {  0.5f,  0.5f, -0.5f }, pos_x },
    vkr::Vertex{ {  0.5f,  0.5f,  0.5f }, pos_x },
    vkr::Vertex{ {  0.5f, -0.5f,  0.5f }, pos_x },

    vkr::Vertex{ { -0.5f,  0.5f, -0.5f }, neg_x },
    vkr::Vertex{ { -0.5f, -0.5f, -0.5f }, neg_x },
    vkr::Vertex{ { -0.5f, -0.5f,  0.5f }, neg_x },
    vkr::Vertex{ { -0.5f,  0.5f,  0.5f }, neg_x },

    vkr::Vertex{ {  0.5f,  0.5f, -0.5f }, pos_y },
    vkr::Vertex{ { -0.5f,  0.5f, -0.5f }, pos_y },
    vkr::Vertex{ { -0.5f,  0.5f,  0.5f }, pos_y },
    vkr::Vertex{ {  0.5f,  0.5f,  0.5f }, pos_y },

    vkr::Vertex{ { -0.5f, -0.5f, -0.5f }, neg_y },
    vkr::Vertex{ {  0.5f, -0.5f, -0.5f }, neg_y },
    vkr::Vertex{ {  0.5f, -0.5f,  0.5f }, neg_y },
    vkr::Vertex{ { -0.5f, -0.5f,  0.5f }, neg_y },

    vkr::Vertex{ { -0.5f, -0.5f,  0.5f }, pos_z },
    vkr::Vertex{ {  0.5f, -0.5f,  0.5f }, pos_z },
    vkr::Vertex{ {  0.5f,  0.5f,  0.5f }, pos_z },
    vkr::Vertex{ { -0.5f,  0.5f,  0.5f }, pos_z },

    vkr::Vertex{ { -0.5f,  0.5f, -0.5f }, neg_z },
    vkr::Vertex{ {  0.5f,  0.5f, -0.5f }, neg_z },
    vkr::Vertex{ {  0.5f, -0.5f, -0.5f }, neg_z },
    vkr::Vertex{ { -0.5f, -0.5f, -0.5f }, neg_z }
};

constexpr std::array<std::uint32_t, 36> cube_indices = [] {
    std::array<std::uint32_t, 36> indices{};
    for (std::uint32_t face = 0; face < 6; ++face) {
        const std::uint32_t base = face * 4;
        const std::array<std::uint32_t, 6> quad = { base, base + 1, base + 2, base + 2, base + 3, base };
        std::ranges::copy(quad, indices.begin() + face * 6);
    }
    return indices;
}();

class CubeSample final : public samples::Sample {
public:
    explicit CubeSample(vkr::Renderer& renderer) :
        cube_{ renderer.create_mesh(cube_vertices, cube_indices) },
        orange_paint_{ renderer.create_material({ .base_color = { 0.9f, 0.3f, 0.05f }, .roughness = 0.3f }) },
        steel_{ renderer.create_material({ .base_color = { 0.56f, 0.57f, 0.58f }, .roughness = 0.35f, .metallic = 1.0f }) } {}

    vkr::FrameDesc build_frame(float time_seconds) override {
        const glm::mat4 spinning = glm::rotate(glm::mat4(1.0f), time_seconds * glm::radians(45.0f), glm::normalize(glm::vec3(1.0f, 1.0f, 1.0f)));

        const glm::mat4 orbit = glm::rotate(glm::mat4(1.0f), time_seconds * glm::radians(60.0f), glm::vec3(0.0f, 0.0f, 1.0f));
        const glm::mat4 orbiting = glm::scale(glm::translate(orbit, glm::vec3(1.2f, 0.0f, 0.0f)), glm::vec3(0.4f));

        // The orbiting cube is drawn last, so only the depth test hides it while it is behind the spinning one.
        draws_ = {
            vkr::Draw{ .mesh = cube_, .material = orange_paint_, .transform = spinning },
            vkr::Draw{ .mesh = cube_, .material = steel_, .transform = orbiting }
        };

        return {
            .camera = {
                .view = glm::lookAt(glm::vec3(3.0f, 3.0f, 2.0f), glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(0.0f, 0.0f, 1.0f)),
                .vertical_fov_radians = glm::radians(45.0f),
                .near_plane = 0.1f
            },
            .sun = { .direction = { -0.5f, -0.3f, -1.0f }, .intensity = 3.0f },
            .sky = { .zenith_radiance = { 0.05f, 0.10f, 0.25f }, .horizon_radiance = { 0.25f, 0.28f, 0.32f } },
            .draws = draws_
        };
    }
private:
    vkr::MeshHandle cube_;
    vkr::MaterialHandle orange_paint_;
    vkr::MaterialHandle steel_;
    std::array<vkr::Draw, 2> draws_;
};

}

namespace samples {

const char* sample_title() {
    return "Cube";
}

std::unique_ptr<Sample> create_sample(vkr::Renderer& renderer) {
    return std::make_unique<CubeSample>(renderer);
}

}
