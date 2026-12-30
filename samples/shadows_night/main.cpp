#include "farmyard.hpp"
#include "sample.hpp"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <array>
#include <cmath>
#include <memory>

namespace {

// A moonless night in the farmyard: no sun, a dim sky that keeps silhouettes readable, a lamp under
// the shed's roof and the vehicle's headlights. The lights cast no shadows yet, so the lamp also lights
// the ground outside the shed's side walls.

// One loop of the vehicle: from the east end of its track towards the fence and back.
constexpr float loop_seconds = 8.0f;
constexpr float vehicle_east_x = 6.0f;
constexpr float vehicle_west_x = -3.0f;

constexpr float exposure = 10.0f;
constexpr glm::vec3 zenith_radiance{ 0.0015f, 0.0025f, 0.006f };
constexpr glm::vec3 horizon_radiance{ 0.003f, 0.004f, 0.006f };

constexpr glm::vec3 lamp_position = samples::farmyard::shed_position + glm::vec3(0.0f, samples::farmyard::shed_height - 0.4f, -0.5f);
constexpr glm::vec3 lamp_color{ 1.0f, 0.75f, 0.45f };
constexpr float lamp_intensity = 1.5f;
constexpr float lamp_range = 6.0f;
constexpr float bulb_size = 0.15f;
// Bright enough to bloom at this exposure.
constexpr float bulb_radiance = 20.0f;

// The headlights sit at the vehicle's west end and point slightly down. They are turned north of
// straight ahead, further than real headlights, so the beams also reach the sphere and the fence.
constexpr float headlight_turn_degrees = 20.0f;
constexpr glm::vec3 headlight_color{ 1.0f, 0.92f, 0.78f };
constexpr float headlight_intensity = 20.0f;
constexpr float headlight_range = 25.0f;
constexpr float headlight_height = 0.9f;
constexpr float headlight_spacing = 1.2f;
constexpr glm::vec3 headlight_lens_size{ 0.04f, 0.2f, 0.3f };
constexpr float headlight_lens_radiance = 30.0f;

float vehicle_x(float time_seconds) {
    const float swing = 0.5f + 0.5f * std::cos(glm::two_pi<float>() * time_seconds / loop_seconds);
    return glm::mix(vehicle_west_x, vehicle_east_x, swing);
}

class ShadowsNightSample final : public samples::Sample {
public:
    explicit ShadowsNightSample(vkr::Renderer& renderer) :
        scene_{ samples::farmyard::create_scene(renderer) }
    {
        const vkr::MaterialHandle bulb = renderer.create_material({ .base_color = glm::vec3(1.0f), .emissive = bulb_radiance * lamp_color });
        const vkr::MaterialHandle lens = renderer.create_material({ .base_color = glm::vec3(1.0f), .emissive = headlight_lens_radiance * headlight_color });

        scene_.draws.push_back({ .mesh = scene_.cube, .material = bulb,
                                 .transform = samples::farmyard::box(lamp_position - glm::vec3(0.0f, 0.5f * bulb_size, 0.0f), glm::vec3(bulb_size)) });
        first_lens_ = scene_.draws.size();
        for (std::size_t side = 0; side < spot_lights_.size(); ++side) {
            scene_.draws.push_back({ .mesh = scene_.cube, .material = lens });
        }
    }

    vkr::FrameDesc build_frame(float time_seconds) override {
        const float x = vehicle_x(time_seconds);
        scene_.draws[scene_.vehicle].transform = samples::farmyard::vehicle_transform(x);

        const float turn = glm::radians(headlight_turn_degrees);
        const glm::vec3 headlight_direction = glm::normalize(glm::vec3(-std::cos(turn), -0.12f, -std::sin(turn)));
        for (std::size_t side = 0; side < spot_lights_.size(); ++side) {
            const float z = (side == 0 ? 0.5f : -0.5f) * headlight_spacing;
            const glm::vec3 lens_center{ x - 0.5f * samples::farmyard::vehicle_size.x, headlight_height, z };
            scene_.draws[first_lens_ + side].transform =
                samples::farmyard::box(lens_center - glm::vec3(0.0f, 0.5f * headlight_lens_size.y, 0.0f), headlight_lens_size);
            // Just outside the lens, so the lens's own faces don't hide the light.
            spot_lights_[side] = { .position = lens_center - glm::vec3(headlight_lens_size.x, 0.0f, 0.0f),
                                   .direction = headlight_direction,
                                   .color = headlight_color,
                                   .intensity = headlight_intensity,
                                   .range = headlight_range,
                                   .inner_cone_angle = glm::radians(10.0f),
                                   .outer_cone_angle = glm::radians(25.0f) };
        }

        // West of and behind the day camera, so both the fence the headlights point at and the shed are
        // in view.
        const glm::vec3 eye{ -2.5f, 5.5f, 14.0f };
        const glm::vec3 forward{ -0.05f, -0.33f, -1.0f };

        return {
            .camera = {
                .view = glm::lookAt(eye, eye + forward, glm::vec3(0.0f, 1.0f, 0.0f)),
                .vertical_fov_radians = glm::radians(55.0f),
                .near_plane = 0.1f,
                .exposure = exposure,
                .bloom_strength = samples::BLOOM_STRENGTH
            },
            .sun = { .light = { .intensity = 0.0f }, .angular_radius = 0.0f },
            .sky = { .zenith_radiance = zenith_radiance, .horizon_radiance = horizon_radiance,
                     .ground_albedo = samples::farmyard::ground_albedo },
            .draws = scene_.draws,
            .point_lights = point_lights_,
            .spot_lights = spot_lights_
        };
    }
private:
    samples::farmyard::Scene scene_;
    std::size_t first_lens_ = 0;
    std::array<vkr::PointLight, 1> point_lights_{
        vkr::PointLight{ .position = lamp_position, .color = lamp_color, .intensity = lamp_intensity, .range = lamp_range }
    };
    std::array<vkr::SpotLight, 2> spot_lights_{};
};

}

namespace samples {

const char* sample_title() {
    return "Shadows: night";
}

std::unique_ptr<Sample> create_sample(vkr::Renderer& renderer) {
    return std::make_unique<ShadowsNightSample>(renderer);
}

}
