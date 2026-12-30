#include "meshes.hpp"

#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace samples {

namespace {

constexpr glm::vec3 pos_x{  1.0f,  0.0f,  0.0f };
constexpr glm::vec3 neg_x{ -1.0f,  0.0f,  0.0f };
constexpr glm::vec3 pos_y{  0.0f,  1.0f,  0.0f };
constexpr glm::vec3 neg_y{  0.0f, -1.0f,  0.0f };
constexpr glm::vec3 pos_z{  0.0f,  0.0f,  1.0f };
constexpr glm::vec3 neg_z{  0.0f,  0.0f, -1.0f };

// Each face is wound counter-clockwise when seen from outside the cube.
constexpr std::array<vkr::Vertex, 24> cube_vertices = {
    vkr::Vertex{ {  0.5f, -0.5f,  0.5f }, pos_x },
    vkr::Vertex{ {  0.5f, -0.5f, -0.5f }, pos_x },
    vkr::Vertex{ {  0.5f,  0.5f, -0.5f }, pos_x },
    vkr::Vertex{ {  0.5f,  0.5f,  0.5f }, pos_x },

    vkr::Vertex{ { -0.5f, -0.5f, -0.5f }, neg_x },
    vkr::Vertex{ { -0.5f, -0.5f,  0.5f }, neg_x },
    vkr::Vertex{ { -0.5f,  0.5f,  0.5f }, neg_x },
    vkr::Vertex{ { -0.5f,  0.5f, -0.5f }, neg_x },

    vkr::Vertex{ { -0.5f,  0.5f,  0.5f }, pos_y },
    vkr::Vertex{ {  0.5f,  0.5f,  0.5f }, pos_y },
    vkr::Vertex{ {  0.5f,  0.5f, -0.5f }, pos_y },
    vkr::Vertex{ { -0.5f,  0.5f, -0.5f }, pos_y },

    vkr::Vertex{ { -0.5f, -0.5f, -0.5f }, neg_y },
    vkr::Vertex{ {  0.5f, -0.5f, -0.5f }, neg_y },
    vkr::Vertex{ {  0.5f, -0.5f,  0.5f }, neg_y },
    vkr::Vertex{ { -0.5f, -0.5f,  0.5f }, neg_y },

    vkr::Vertex{ { -0.5f, -0.5f,  0.5f }, pos_z },
    vkr::Vertex{ {  0.5f, -0.5f,  0.5f }, pos_z },
    vkr::Vertex{ {  0.5f,  0.5f,  0.5f }, pos_z },
    vkr::Vertex{ { -0.5f,  0.5f,  0.5f }, pos_z },

    vkr::Vertex{ {  0.5f, -0.5f, -0.5f }, neg_z },
    vkr::Vertex{ { -0.5f, -0.5f, -0.5f }, neg_z },
    vkr::Vertex{ { -0.5f,  0.5f, -0.5f }, neg_z },
    vkr::Vertex{ {  0.5f,  0.5f, -0.5f }, neg_z }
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

}

vkr::MeshHandle create_cube_mesh(vkr::Renderer& renderer) {
    return renderer.create_mesh(cube_vertices, cube_indices);
}

vkr::MeshHandle create_ground_mesh(vkr::Renderer& renderer, float half_size) {
    const std::array vertices = {
        vkr::Vertex{ { -half_size, 0.0f,  half_size }, pos_y },
        vkr::Vertex{ {  half_size, 0.0f,  half_size }, pos_y },
        vkr::Vertex{ {  half_size, 0.0f, -half_size }, pos_y },
        vkr::Vertex{ { -half_size, 0.0f, -half_size }, pos_y }
    };
    constexpr std::array<std::uint32_t, 6> indices = { 0, 1, 2, 2, 3, 0 };
    return renderer.create_mesh(vertices, indices);
}

vkr::MeshHandle create_sphere_mesh(vkr::Renderer& renderer, float radius, std::uint32_t rings, std::uint32_t segments) {
    std::vector<vkr::Vertex> vertices;
    for (std::uint32_t ring = 0; ring <= rings; ++ring) {
        const float polar = glm::pi<float>() * static_cast<float>(ring) / static_cast<float>(rings);
        for (std::uint32_t segment = 0; segment <= segments; ++segment) {
            const float azimuth = glm::two_pi<float>() * static_cast<float>(segment) / static_cast<float>(segments);
            const glm::vec3 normal{ std::sin(polar) * std::cos(azimuth), std::cos(polar), -std::sin(polar) * std::sin(azimuth) };
            vertices.push_back({ .position = normal * radius, .normal = normal });
        }
    }

    std::vector<std::uint32_t> indices;
    for (std::uint32_t ring = 0; ring < rings; ++ring) {
        for (std::uint32_t segment = 0; segment < segments; ++segment) {
            const std::uint32_t top_left = ring * (segments + 1) + segment;
            const std::uint32_t bottom_left = top_left + segments + 1;
            indices.insert(indices.end(), { top_left, bottom_left, bottom_left + 1,
                                            top_left, bottom_left + 1, top_left + 1 });
        }
    }

    return renderer.create_mesh(vertices, indices);
}

}
