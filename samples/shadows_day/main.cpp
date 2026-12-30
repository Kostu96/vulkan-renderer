#include "farmyard.hpp"
#include "sample.hpp"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <cmath>
#include <memory>

namespace {

// The camera looks north into the farmyard; the sun stands in the south-west, behind the camera's left
// shoulder, so shadows fall away from the camera.

// One loop of the sun, the vehicle and the camera.
constexpr float loop_seconds = 10.0f;

// The sun swings from high to grazing and back, so the loop shows crisp, long and acne-prone shadows.
constexpr float highest_sun_elevation_degrees = 50.0f;
constexpr float lowest_sun_elevation_degrees = 10.0f;
constexpr float sun_azimuth_degrees = 215.0f;
constexpr float sun_azimuth_drift_degrees = 10.0f;

// The vehicle drives east and west in front of the shed.
constexpr float vehicle_travel = 6.0f;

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
    return { std::sin(azimuth) * std::cos(elevation), std::sin(elevation), -std::cos(azimuth) * std::cos(elevation) };
}

class ShadowsDaySample final : public samples::Sample {
public:
    explicit ShadowsDaySample(vkr::Renderer& renderer) :
        scene_{ samples::farmyard::create_scene(renderer) }
    {}

    vkr::FrameDesc build_frame(float time_seconds) override {
        const float vehicle_x = -vehicle_travel * std::cos(loop_phase(time_seconds));
        scene_.draws[scene_.vehicle].transform = samples::farmyard::vehicle_transform(vehicle_x);

        // A slow sideways dolly, to judge by eye whether shadow edges crawl when the camera moves.
        // Raised, looking down, so the ground where most shadows fall is not foreshortened.
        const glm::vec3 eye{ 1.5f * std::sin(loop_phase(time_seconds)), 5.0f, 11.0f };
        const glm::vec3 forward{ 0.0f, -0.33f, -1.0f };

        return {
            .camera = {
                .view = glm::lookAt(eye, eye + forward, glm::vec3(0.0f, 1.0f, 0.0f)),
                .vertical_fov_radians = glm::radians(55.0f),
                .near_plane = 0.1f,
                .exposure = exposure(time_seconds),
                .bloom_strength = samples::BLOOM_STRENGTH
            },
            .sun = { .light = { .direction = -direction_to_sun(time_seconds), .color = { 1.0f, 0.93f, 0.82f }, .intensity = 3.0f },
                     .angular_radius = glm::radians(0.5f), .casts_shadows = true, .shadow_distance = shadow_distance },
            // Dimmer than a real afternoon sky, so the sun dominates and shadows read clearly.
            .sky = { .zenith_radiance = { 0.03f, 0.06f, 0.15f }, .horizon_radiance = { 0.12f, 0.14f, 0.17f },
                     .ground_albedo = samples::farmyard::ground_albedo },
            .draws = scene_.draws
        };
    }
private:
    samples::farmyard::Scene scene_;
};

}

namespace samples {

const char* sample_title() {
    return "Shadows: day";
}

std::unique_ptr<Sample> create_sample(vkr::Renderer& renderer) {
    return std::make_unique<ShadowsDaySample>(renderer);
}

}
