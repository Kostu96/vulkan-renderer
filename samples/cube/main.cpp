#include "meshes.hpp"
#include "sample.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <array>
#include <memory>

namespace {

class CubeSample final : public samples::Sample {
public:
    explicit CubeSample(vkr::Renderer& renderer) :
        cube_{ samples::create_cube_mesh(renderer) },
        orange_paint_{ renderer.create_material({ .base_color = { 0.9f, 0.3f, 0.05f }, .roughness = 0.3f }) },
        steel_{ renderer.create_material({ .base_color = { 0.56f, 0.57f, 0.58f }, .roughness = 0.35f, .metallic = 1.0f }) } {}

    vkr::FrameDesc build_frame(float time_seconds) override {
        const glm::mat4 spinning = glm::rotate(glm::mat4(1.0f), time_seconds * glm::radians(45.0f), glm::normalize(glm::vec3(1.0f, 1.0f, -1.0f)));

        const glm::mat4 orbit = glm::rotate(glm::mat4(1.0f), time_seconds * glm::radians(60.0f), glm::vec3(0.0f, 1.0f, 0.0f));
        const glm::mat4 orbiting = glm::scale(glm::translate(orbit, glm::vec3(1.2f, 0.0f, 0.0f)), glm::vec3(0.4f));

        // The orbiting cube is drawn last, so only the depth test hides it while it is behind the spinning one.
        draws_ = {
            vkr::Draw{ .mesh = cube_, .material = orange_paint_, .transform = spinning },
            vkr::Draw{ .mesh = cube_, .material = steel_, .transform = orbiting }
        };

        return {
            .camera = {
                .view = glm::lookAt(glm::vec3(3.0f, 2.0f, -3.0f), glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f)),
                .vertical_fov_radians = glm::radians(45.0f),
                .near_plane = 0.1f,
                .bloom_strength = samples::BLOOM_STRENGTH
            },
            .sun = { .light = { .direction = { -0.5f, -1.0f, 0.3f }, .intensity = 3.0f } },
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
