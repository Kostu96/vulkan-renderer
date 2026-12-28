#include "meshes.hpp"
#include "sample.hpp"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <array>
#include <cmath>
#include <memory>

namespace {

// World axes: X east, Y north, Z up.

constexpr float start_hour = 4.0f;
constexpr float hours_per_second = 1.0f;
constexpr float hours_per_day = 24.0f;

// The sun moves as on an equinox at this latitude: it rises in the east at 06:00, peaks in the south
// at 90 degrees minus the latitude and sets in the west at 18:00.
constexpr float latitude_degrees = 35.0f;

// Twice the real sun's size, for a stylized look.
const float sun_angular_radius = glm::radians(0.5f);

glm::vec3 direction_to_sun(float hour) {
    const float hour_angle = (hour - 12.0f) / hours_per_day * glm::two_pi<float>();
    const float latitude = glm::radians(latitude_degrees);
    const float cos_hour_angle = std::cos(hour_angle);
    return { -std::sin(hour_angle), -cos_hour_angle * std::sin(latitude), cos_hour_angle * std::cos(latitude) };
}

// The look at one sun elevation. Exposure is in stops, so it changes evenly from night to day.
struct SkyKey {
    float sun_elevation_degrees;
    glm::vec3 zenith_radiance;
    glm::vec3 horizon_radiance;
    glm::vec3 sun_color;
    float sun_intensity;
    glm::vec3 glow_radiance;
    float glow_angular_radius_degrees;
    float exposure_stops;
};

constexpr std::array sky_keys = {
    SkyKey{ -12.0f, { 0.004f, 0.006f, 0.015f }, { 0.006f, 0.008f, 0.016f }, { 1.0f, 0.45f, 0.2f }, 0.0f, { 0.0f, 0.0f, 0.0f }, 30.0f, 3.0f },
    SkyKey{ -4.0f, { 0.012f, 0.022f, 0.06f }, { 0.10f, 0.06f, 0.05f }, { 1.0f, 0.45f, 0.2f }, 0.0f, { 0.12f, 0.05f, 0.03f }, 35.0f, 1.5f },
    SkyKey{ 0.0f, { 0.03f, 0.06f, 0.14f }, { 0.32f, 0.17f, 0.08f }, { 1.0f, 0.45f, 0.2f }, 0.0f, { 0.9f, 0.4f, 0.15f }, 30.0f, 0.7f },
    SkyKey{ 10.0f, { 0.045f, 0.09f, 0.21f }, { 0.30f, 0.25f, 0.20f }, { 1.0f, 0.75f, 0.5f }, 2.0f, { 0.8f, 0.55f, 0.3f }, 20.0f, 0.25f },
    SkyKey{ 30.0f, { 0.05f, 0.10f, 0.25f }, { 0.25f, 0.28f, 0.32f }, { 1.0f, 0.97f, 0.92f }, 3.0f, { 0.4f, 0.38f, 0.33f }, 10.0f, 0.0f }
};

SkyKey mix(const SkyKey& a, const SkyKey& b, float t) {
    return {
        .sun_elevation_degrees = glm::mix(a.sun_elevation_degrees, b.sun_elevation_degrees, t),
        .zenith_radiance = glm::mix(a.zenith_radiance, b.zenith_radiance, t),
        .horizon_radiance = glm::mix(a.horizon_radiance, b.horizon_radiance, t),
        .sun_color = glm::mix(a.sun_color, b.sun_color, t),
        .sun_intensity = glm::mix(a.sun_intensity, b.sun_intensity, t),
        .glow_radiance = glm::mix(a.glow_radiance, b.glow_radiance, t),
        .glow_angular_radius_degrees = glm::mix(a.glow_angular_radius_degrees, b.glow_angular_radius_degrees, t),
        .exposure_stops = glm::mix(a.exposure_stops, b.exposure_stops, t)
    };
}

SkyKey sky_key_for_elevation(float elevation_degrees) {
    if (elevation_degrees <= sky_keys.front().sun_elevation_degrees) {
        return sky_keys.front();
    }

    for (std::size_t i = 1; i < sky_keys.size(); ++i) {
        const SkyKey& below = sky_keys[i - 1];
        const SkyKey& above = sky_keys[i];
        if (elevation_degrees <= above.sun_elevation_degrees) {
            const float t = (elevation_degrees - below.sun_elevation_degrees) / (above.sun_elevation_degrees - below.sun_elevation_degrees);
            return mix(below, above, t);
        }
    }

    return sky_keys.back();
}

// The ground plane uses the sky's ground albedo and reaches far enough that its edge lies within a
// pixel of the horizon, so it meets the ground the sky pass draws below the horizon without a seam.
constexpr glm::vec3 ground_albedo{ 0.20f, 0.21f, 0.14f };
constexpr float ground_half_size = 10000.0f;

vkr::MeshHandle create_ground_mesh(vkr::Renderer& renderer) {
    constexpr glm::vec3 up{ 0.0f, 0.0f, 1.0f };
    constexpr std::array vertices = {
        vkr::Vertex{ { -ground_half_size, -ground_half_size, 0.0f }, up },
        vkr::Vertex{ {  ground_half_size, -ground_half_size, 0.0f }, up },
        vkr::Vertex{ {  ground_half_size,  ground_half_size, 0.0f }, up },
        vkr::Vertex{ { -ground_half_size,  ground_half_size, 0.0f }, up }
    };
    constexpr std::array<std::uint32_t, 6> indices = { 0, 1, 2, 2, 3, 0 };
    return renderer.create_mesh(vertices, indices);
}

glm::mat4 placed(glm::vec3 position, glm::vec3 scale, float z_rotation_degrees = 0.0f) {
    const glm::mat4 translated = glm::translate(glm::mat4(1.0f), position);
    const glm::mat4 rotated = glm::rotate(translated, glm::radians(z_rotation_degrees), glm::vec3(0.0f, 0.0f, 1.0f));
    return glm::scale(rotated, scale);
}

// The scene is laid out looking north, then turned to face east-southeast (clockwise from north), where
// the sun rises and climbs through the morning, so the sun is in view from sunrise until about 08:40.
constexpr float view_heading_degrees = 115.0f;

const glm::mat4 layout_to_world = glm::rotate(glm::mat4(1.0f), glm::radians(-view_heading_degrees), glm::vec3(0.0f, 0.0f, 1.0f));

class SkySample final : public samples::Sample {
public:
    explicit SkySample(vkr::Renderer& renderer) {
        const vkr::MeshHandle ground = create_ground_mesh(renderer);
        const vkr::MeshHandle cube = samples::create_cube_mesh(renderer);
        const vkr::MeshHandle sphere = samples::create_sphere_mesh(renderer, 1.0f, 48, 96);

        const vkr::MaterialHandle ground_material = renderer.create_material({ .base_color = ground_albedo, .roughness = 1.0f });
        const vkr::MaterialHandle mirror_steel = renderer.create_material({ .base_color = { 0.56f, 0.57f, 0.58f }, .roughness = 0.05f, .metallic = 1.0f });
        const vkr::MaterialHandle rough_white = renderer.create_material({ .base_color = glm::vec3(0.8f), .roughness = 0.9f });
        const vkr::MaterialHandle orange_paint = renderer.create_material({ .base_color = { 0.9f, 0.3f, 0.05f }, .roughness = 0.3f });
        const vkr::MaterialHandle grey_concrete = renderer.create_material({ .base_color = glm::vec3(0.5f), .roughness = 0.7f });

        draws_ = {
            vkr::Draw{ .mesh = ground, .material = ground_material },
            vkr::Draw{ .mesh = sphere, .material = mirror_steel, .transform = placed({ -1.8f, 0.5f, 1.0f }, glm::vec3(1.0f)) },
            vkr::Draw{ .mesh = sphere, .material = rough_white, .transform = placed({ 1.9f, 1.0f, 0.8f }, glm::vec3(0.8f)) },
            vkr::Draw{ .mesh = cube, .material = orange_paint, .transform = placed({ 0.2f, -2.2f, 0.5f }, glm::vec3(1.0f), 30.0f) },
            vkr::Draw{ .mesh = cube, .material = grey_concrete, .transform = placed({ 4.2f, 3.5f, 2.0f }, { 0.6f, 0.6f, 4.0f }) }
        };
        for (vkr::Draw& draw : draws_) {
            draw.transform = layout_to_world * draw.transform;
        }
    }

    vkr::FrameDesc build_frame(float time_seconds) override {
        const float hour = std::fmod(start_hour + time_seconds * hours_per_second, hours_per_day);
        const glm::vec3 to_sun = direction_to_sun(hour);
        const SkyKey key = sky_key_for_elevation(glm::degrees(std::asin(to_sun.z)));

        // Eye height, looking slightly up so the horizon sits in the lower third.
        const glm::vec3 eye = layout_to_world * glm::vec4(0.0f, -8.0f, 1.7f, 1.0f);
        const glm::vec3 forward = layout_to_world * glm::vec4(0.0f, 1.0f, 0.155f, 0.0f);
        return {
            .camera = {
                .view = glm::lookAt(eye, eye + forward, glm::vec3(0.0f, 0.0f, 1.0f)),
                .vertical_fov_radians = glm::radians(50.0f),
                .near_plane = 0.1f,
                .exposure = std::exp2(key.exposure_stops),
                .bloom_strength = samples::BLOOM_STRENGTH
            },
            .sun = { .light = { .direction = -to_sun, .color = key.sun_color, .intensity = key.sun_intensity }, .angular_radius = sun_angular_radius,
                     .glow_radiance = key.glow_radiance, .glow_angular_radius = glm::radians(key.glow_angular_radius_degrees) },
            .sky = { .zenith_radiance = key.zenith_radiance, .horizon_radiance = key.horizon_radiance, .ground_albedo = ground_albedo },
            .draws = draws_
        };
    }
private:
    std::array<vkr::Draw, 5> draws_;
};

}

namespace samples {

const char* sample_title() {
    return "Sky";
}

std::unique_ptr<Sample> create_sample(vkr::Renderer& renderer) {
    return std::make_unique<SkySample>(renderer);
}

}
