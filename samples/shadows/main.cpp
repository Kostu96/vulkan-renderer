#include "meshes.hpp"
#include "sample.hpp"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <cmath>
#include <memory>
#include <vector>

namespace {

// World axes: X east, Y north, Z up. The camera looks north into a yard; the sun stands in the
// south-west, behind the camera's left shoulder, so shadows fall away from the camera.

// One loop of the sun, the vehicle and the camera.
constexpr float loop_seconds = 10.0f;

// The sun swings from high to grazing and back, so the loop shows crisp, long and acne-prone shadows.
constexpr float highest_sun_elevation_degrees = 50.0f;
constexpr float lowest_sun_elevation_degrees = 10.0f;
constexpr float sun_azimuth_degrees = 215.0f;
constexpr float sun_azimuth_drift_degrees = 10.0f;

constexpr glm::vec3 ground_albedo{ 0.20f, 0.21f, 0.14f };
// Far enough that the plane's edge lies within a pixel of the horizon, as in the sky sample.
constexpr float ground_half_size = 10000.0f;

// A row of posts on the west side, running north past where shadows will end; their shadows fall
// towards the middle of the view.
constexpr int fence_posts = 24;
constexpr float fence_post_spacing = 3.0f;

// The vehicle drives east and west in front of the shed.
constexpr float vehicle_travel = 6.0f;
constexpr glm::vec3 vehicle_size{ 4.0f, 1.8f, 1.4f };

// Shorter than the renderer's default, so the far fence posts show where shadows end.
constexpr float shadow_distance = 30.0f;

float loop_phase(float time_seconds) {
    return glm::two_pi<float>() * time_seconds / loop_seconds;
}

float sun_elevation(float time_seconds) {
    const float swing = 0.5f + 0.5f * std::cos(loop_phase(time_seconds));
    return glm::radians(glm::mix(lowest_sun_elevation_degrees, highest_sun_elevation_degrees, swing));
}

// Makes up for half of the light the ground loses as the sun sinks, so the low sun stays readable
// without hiding that it is weaker.
float exposure(float time_seconds) {
    return std::sqrt(std::sin(glm::radians(highest_sun_elevation_degrees)) / std::sin(sun_elevation(time_seconds)));
}

glm::vec3 direction_to_sun(float time_seconds) {
    const float elevation = sun_elevation(time_seconds);
    const float azimuth = glm::radians(sun_azimuth_degrees + sun_azimuth_drift_degrees * std::sin(loop_phase(time_seconds)));
    return { std::sin(azimuth) * std::cos(elevation), std::cos(azimuth) * std::cos(elevation), std::sin(elevation) };
}

// A unit cube scaled to size with its bottom face centered on base, tilted about its own X axis.
glm::mat4 box(glm::vec3 base, glm::vec3 size, float tilt_degrees = 0.0f) {
    glm::mat4 transform = glm::translate(glm::mat4(1.0f), base);
    transform = glm::rotate(transform, glm::radians(tilt_degrees), glm::vec3(1.0f, 0.0f, 0.0f));
    transform = glm::scale(transform, size);
    return glm::translate(transform, glm::vec3(0.0f, 0.0f, 0.5f));
}

class ShadowsSample final : public samples::Sample {
public:
    explicit ShadowsSample(vkr::Renderer& renderer) {
        const vkr::MeshHandle ground = samples::create_ground_mesh(renderer, ground_half_size);
        const vkr::MeshHandle sphere = samples::create_sphere_mesh(renderer, 1.0f, 48, 96);
        const vkr::MeshHandle cube = samples::create_cube_mesh(renderer);

        const vkr::MaterialHandle grass = renderer.create_material({ .base_color = ground_albedo, .roughness = 1.0f });
        const vkr::MaterialHandle barn_red = renderer.create_material({ .base_color = { 0.45f, 0.12f, 0.08f }, .roughness = 0.8f });
        const vkr::MaterialHandle galvanized_steel = renderer.create_material({ .base_color = { 0.56f, 0.57f, 0.58f }, .roughness = 0.5f, .metallic = 1.0f });
        const vkr::MaterialHandle weathered_wood = renderer.create_material({ .base_color = { 0.35f, 0.30f, 0.25f }, .roughness = 0.9f });
        const vkr::MaterialHandle rough_white = renderer.create_material({ .base_color = glm::vec3(0.8f), .roughness = 0.6f });
        const vkr::MaterialHandle grey_concrete = renderer.create_material({ .base_color = glm::vec3(0.5f), .roughness = 0.7f });
        const vkr::MaterialHandle vehicle_paint = renderer.create_material({ .base_color = { 0.1f, 0.2f, 0.5f }, .roughness = 0.35f });

        // A shed open to the south, so the camera sees in: back wall, side walls and an overhanging roof.
        const glm::vec3 shed{ 4.5f, 7.0f, 0.0f };
        draws_ = {
            vkr::Draw{ .mesh = ground, .material = grass },
            vkr::Draw{ .mesh = cube, .material = barn_red, .transform = box(shed + glm::vec3(0.0f, 2.0f, 0.0f), { 5.0f, 0.2f, 3.0f }) },
            vkr::Draw{ .mesh = cube, .material = barn_red, .transform = box(shed + glm::vec3(-2.4f, 0.0f, 0.0f), { 0.2f, 4.0f, 3.0f }) },
            vkr::Draw{ .mesh = cube, .material = barn_red, .transform = box(shed + glm::vec3(2.4f, 0.0f, 0.0f), { 0.2f, 4.0f, 3.0f }) },
            vkr::Draw{ .mesh = cube, .material = galvanized_steel, .transform = box(shed + glm::vec3(0.0f, -0.3f, 3.0f), { 5.6f, 5.0f, 0.1f }) },
            // A thin pole shows whether its shadow stays attached at the base.
            vkr::Draw{ .mesh = cube, .material = weathered_wood, .transform = box({ -0.5f, 3.5f, 0.0f }, { 0.15f, 0.15f, 4.0f }) },
            // A sphere and a ramp: surfaces that turn away from the sun gradually, where acne appears first.
            vkr::Draw{ .mesh = sphere, .material = rough_white, .transform = glm::translate(glm::mat4(1.0f), glm::vec3(-3.0f, 5.5f, 1.0f)) },
            vkr::Draw{ .mesh = cube, .material = grey_concrete, .transform = box({ -3.5f, -3.5f, 0.0f }, { 2.0f, 3.0f, 0.2f }, 30.0f) }
        };
        for (int post = 0; post < fence_posts; ++post) {
            const glm::vec3 base{ -9.5f, -6.0f + fence_post_spacing * static_cast<float>(post), 0.0f };
            draws_.push_back({ .mesh = cube, .material = weathered_wood, .transform = box(base, { 0.12f, 0.12f, 1.2f }) });
        }
        draws_.push_back({ .mesh = cube, .material = vehicle_paint });
    }

    vkr::FrameDesc build_frame(float time_seconds) override {
        const float vehicle_x = -vehicle_travel * std::cos(loop_phase(time_seconds));
        draws_.back().transform = box({ vehicle_x, 0.0f, 0.0f }, vehicle_size);

        // A slow sideways dolly, to judge by eye whether shadow edges crawl when the camera moves.
        // Raised, looking down, so the ground where most shadows fall is not foreshortened.
        const glm::vec3 eye{ 1.5f * std::sin(loop_phase(time_seconds)), -11.0f, 5.0f };
        const glm::vec3 forward{ 0.0f, 1.0f, -0.33f };

        return {
            .camera = {
                .view = glm::lookAt(eye, eye + forward, glm::vec3(0.0f, 0.0f, 1.0f)),
                .vertical_fov_radians = glm::radians(55.0f),
                .near_plane = 0.1f,
                .exposure = exposure(time_seconds),
                .bloom_strength = samples::BLOOM_STRENGTH
            },
            .sun = { .light = { .direction = -direction_to_sun(time_seconds), .color = { 1.0f, 0.93f, 0.82f }, .intensity = 3.0f },
                     .angular_radius = glm::radians(0.5f), .casts_shadows = true, .shadow_distance = shadow_distance },
            // Dimmer than a real afternoon sky, so the sun dominates and shadows read clearly.
            .sky = { .zenith_radiance = { 0.03f, 0.06f, 0.15f }, .horizon_radiance = { 0.12f, 0.14f, 0.17f }, .ground_albedo = ground_albedo },
            .draws = draws_
        };
    }
private:
    std::vector<vkr::Draw> draws_;
};

}

namespace samples {

const char* sample_title() {
    return "Shadows";
}

std::unique_ptr<Sample> create_sample(vkr::Renderer& renderer) {
    return std::make_unique<ShadowsSample>(renderer);
}

}
