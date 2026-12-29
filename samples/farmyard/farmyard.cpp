#include "farmyard.hpp"
#include "meshes.hpp"

#include <glm/gtc/matrix_transform.hpp>

namespace samples::farmyard {

namespace {

// Far enough that the plane's edge lies within a pixel of the horizon, as in the sky sample.
constexpr float ground_half_size = 10000.0f;

// A row of posts on the west side, running north past where shadows will end; their shadows fall
// towards the middle of the view.
constexpr int fence_posts = 24;
constexpr float fence_post_spacing = 3.0f;

}

Scene create_scene(vkr::Renderer& renderer) {
    const vkr::MeshHandle ground = create_ground_mesh(renderer, ground_half_size);
    const vkr::MeshHandle sphere = create_sphere_mesh(renderer, 1.0f, 48, 96);
    const vkr::MeshHandle cube = create_cube_mesh(renderer);

    const vkr::MaterialHandle grass = renderer.create_material({ .base_color = ground_albedo, .roughness = 1.0f });
    const vkr::MaterialHandle barn_red = renderer.create_material({ .base_color = { 0.45f, 0.12f, 0.08f }, .roughness = 0.8f });
    const vkr::MaterialHandle galvanized_steel = renderer.create_material({ .base_color = { 0.56f, 0.57f, 0.58f }, .roughness = 0.5f, .metallic = 1.0f });
    const vkr::MaterialHandle weathered_wood = renderer.create_material({ .base_color = { 0.35f, 0.30f, 0.25f }, .roughness = 0.9f });
    const vkr::MaterialHandle rough_white = renderer.create_material({ .base_color = glm::vec3(0.8f), .roughness = 0.6f });
    const vkr::MaterialHandle grey_concrete = renderer.create_material({ .base_color = glm::vec3(0.5f), .roughness = 0.7f });
    const vkr::MaterialHandle vehicle_paint = renderer.create_material({ .base_color = { 0.1f, 0.2f, 0.5f }, .roughness = 0.35f });

    // A shed open to the south, so the camera sees in: back wall, side walls and an overhanging roof.
    const glm::vec3 shed = shed_position;
    Scene scene{
        .draws = {
            vkr::Draw{ .mesh = ground, .material = grass },
            vkr::Draw{ .mesh = cube, .material = barn_red, .transform = box(shed + glm::vec3(0.0f, 2.0f, 0.0f), { 5.0f, 0.2f, shed_height }) },
            vkr::Draw{ .mesh = cube, .material = barn_red, .transform = box(shed + glm::vec3(-2.4f, 0.0f, 0.0f), { 0.2f, 4.0f, shed_height }) },
            vkr::Draw{ .mesh = cube, .material = barn_red, .transform = box(shed + glm::vec3(2.4f, 0.0f, 0.0f), { 0.2f, 4.0f, shed_height }) },
            vkr::Draw{ .mesh = cube, .material = galvanized_steel, .transform = box(shed + glm::vec3(0.0f, -0.3f, shed_height), { 5.6f, 5.0f, 0.1f }) },
            // A thin pole shows whether its shadow stays attached at the base.
            vkr::Draw{ .mesh = cube, .material = weathered_wood, .transform = box({ -0.5f, 3.5f, 0.0f }, { 0.15f, 0.15f, 4.0f }) },
            // A sphere and a ramp: surfaces that turn away from the sun gradually, where acne appears first.
            vkr::Draw{ .mesh = sphere, .material = rough_white, .transform = glm::translate(glm::mat4(1.0f), glm::vec3(-3.0f, 5.5f, 1.0f)) },
            vkr::Draw{ .mesh = cube, .material = grey_concrete, .transform = box({ -3.5f, -3.5f, 0.0f }, { 2.0f, 3.0f, 0.2f }, 30.0f) }
        },
        .vehicle = 0,
        .cube = cube
    };
    for (int post = 0; post < fence_posts; ++post) {
        const glm::vec3 base{ -9.5f, -6.0f + fence_post_spacing * static_cast<float>(post), 0.0f };
        scene.draws.push_back({ .mesh = cube, .material = weathered_wood, .transform = box(base, { 0.12f, 0.12f, 1.2f }) });
    }
    scene.vehicle = scene.draws.size();
    scene.draws.push_back({ .mesh = cube, .material = vehicle_paint, .transform = vehicle_transform(0.0f) });
    return scene;
}

glm::mat4 box(glm::vec3 base, glm::vec3 size, float tilt_degrees) {
    glm::mat4 transform = glm::translate(glm::mat4(1.0f), base);
    transform = glm::rotate(transform, glm::radians(tilt_degrees), glm::vec3(1.0f, 0.0f, 0.0f));
    transform = glm::scale(transform, size);
    return glm::translate(transform, glm::vec3(0.0f, 0.0f, 0.5f));
}

glm::mat4 vehicle_transform(float x) {
    return box({ x, 0.0f, 0.0f }, vehicle_size);
}

}
