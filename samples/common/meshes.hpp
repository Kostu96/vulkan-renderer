#pragma once
#include <vkr/renderer.hpp>

#include <cstdint>

namespace samples {

// A cube with edges of length 1 centered on the origin, with a flat normal per face.
vkr::MeshHandle create_cube_mesh(vkr::Renderer& renderer);

// A square in the XY plane centered on the origin, facing up (+Z).
vkr::MeshHandle create_ground_mesh(vkr::Renderer& renderer, float half_size);

// Rings run from the north pole (+Z) to the south pole. Seams duplicate vertices so each ring closes.
vkr::MeshHandle create_sphere_mesh(vkr::Renderer& renderer, float radius, std::uint32_t rings, std::uint32_t segments);

}
