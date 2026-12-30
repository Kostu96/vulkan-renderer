#pragma once
#include <vkr/renderer.hpp>

#include <glm/glm.hpp>

#include <cstddef>
#include <vector>

namespace samples::farmyard {

// World axes: X east, Y up, Z south. A yard with an open shed to the north, a fence of posts on the
// west side, a pole, a sphere, a tilted slab and a box "vehicle" that drives east and west in front of
// the shed.

inline constexpr glm::vec3 ground_albedo{ 0.20f, 0.21f, 0.14f };
// The center of the shed's floor; its open side faces south.
inline constexpr glm::vec3 shed_position{ 4.5f, 0.0f, -7.0f };
inline constexpr float shed_height = 3.0f;
inline constexpr glm::vec3 vehicle_size{ 4.0f, 1.4f, 1.8f };

struct Scene {
    std::vector<vkr::Draw> draws;
    // Index into draws of the vehicle; set its transform with vehicle_transform().
    std::size_t vehicle;
    vkr::MeshHandle cube;
};

Scene create_scene(vkr::Renderer& renderer);

// A unit cube scaled to size with its bottom face centered on base, tilted about its own X axis.
glm::mat4 box(glm::vec3 base, glm::vec3 size, float tilt_degrees = 0.0f);

// The vehicle with its center x metres east of the yard's center line.
glm::mat4 vehicle_transform(float x);

}
