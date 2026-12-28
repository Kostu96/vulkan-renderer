#include "sample.hpp"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

namespace {

struct MaterialRow {
    glm::vec3 base_color;
    float metallic;
};

// Grey plastic and steel share a base color, so the only difference between them is metallic.
constexpr std::array material_rows = {
    MaterialRow{ .base_color = { 0.9f, 0.3f, 0.05f }, .metallic = 0.0f },
    MaterialRow{ .base_color = { 0.955f, 0.637f, 0.538f }, .metallic = 1.0f },
    MaterialRow{ .base_color = { 0.56f, 0.57f, 0.58f }, .metallic = 0.0f },
    MaterialRow{ .base_color = { 0.56f, 0.57f, 0.58f }, .metallic = 1.0f }
};

constexpr int roughness_steps = 8;
constexpr float sphere_radius = 0.45f;
constexpr float sphere_spacing = 1.1f;

// Rings run from the north pole (+Z) to the south pole. Seams duplicate vertices so each ring closes.
vkr::MeshHandle create_sphere(vkr::Renderer& renderer, float radius, std::uint32_t rings, std::uint32_t segments) {
    std::vector<vkr::Vertex> vertices;
    for (std::uint32_t ring = 0; ring <= rings; ++ring) {
        const float polar = glm::pi<float>() * static_cast<float>(ring) / static_cast<float>(rings);
        for (std::uint32_t segment = 0; segment <= segments; ++segment) {
            const float azimuth = glm::two_pi<float>() * static_cast<float>(segment) / static_cast<float>(segments);
            const glm::vec3 normal{ std::sin(polar) * std::cos(azimuth), std::sin(polar) * std::sin(azimuth), std::cos(polar) };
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

class MaterialsSample final : public samples::Sample {
public:
    explicit MaterialsSample(vkr::Renderer& renderer) :
        sphere_{ create_sphere(renderer, sphere_radius, 32, 64) } {
        const float row_center = static_cast<float>(material_rows.size() - 1) / 2.0f;
        const float column_center = static_cast<float>(roughness_steps - 1) / 2.0f;

        for (std::size_t row = 0; row < material_rows.size(); ++row) {
            for (int column = 0; column < roughness_steps; ++column) {
                const vkr::MaterialHandle material = renderer.create_material({
                    .base_color = material_rows[row].base_color,
                    .roughness = static_cast<float>(column) / static_cast<float>(roughness_steps - 1),
                    .metallic = material_rows[row].metallic
                });
                const glm::vec3 position{ (static_cast<float>(column) - column_center) * sphere_spacing,
                                          0.0f,
                                          (row_center - static_cast<float>(row)) * sphere_spacing };
                draws_.push_back({ .mesh = sphere_, .material = material, .transform = glm::translate(glm::mat4(1.0f), position) });
            }
        }
    }

    vkr::FrameDesc build_frame(float) override {
        return {
            .camera = {
                .view = glm::lookAt(glm::vec3(0.0f, -13.0f, 0.0f), glm::vec3(0.0f), glm::vec3(0.0f, 0.0f, 1.0f)),
                .vertical_fov_radians = glm::radians(30.0f),
                .near_plane = 0.1f
            },
            .sun = { .direction = { 0.5f, 0.6f, -0.6f }, .intensity = 3.0f },
            .sky = { .zenith_radiance = { 0.05f, 0.10f, 0.25f }, .horizon_radiance = { 0.25f, 0.28f, 0.32f } },
            .draws = draws_
        };
    }
private:
    vkr::MeshHandle sphere_;
    std::vector<vkr::Draw> draws_;
};

}

namespace samples {

const char* sample_title() {
    return "Materials";
}

std::unique_ptr<Sample> create_sample(vkr::Renderer& renderer) {
    return std::make_unique<MaterialsSample>(renderer);
}

}
