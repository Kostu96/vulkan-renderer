#pragma once
#include "vkr/window_handle.hpp"

#include <glm/glm.hpp>

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace vkr {

// World space is right-handed with Z up, as in Blender.

struct Vertex {
    glm::vec3 position;
    glm::vec3 normal;
};

struct MeshHandle {
    std::uint32_t index;
};

// Metallic-roughness parameters with the same meaning as in glTF.
struct Material {
    glm::vec3 base_color{ 1.0f };
    float roughness = 0.5f;
    float metallic = 0.0f;
    // Radiance the surface gives off by itself, in the units of the sky's radiance, so that lamps and
    // headlights can be seen. It does not light other surfaces; pair it with a light for that.
    glm::vec3 emissive{ 0.0f };
};

struct MaterialHandle {
    std::uint32_t index;
};

struct Draw {
    MeshHandle mesh;
    MaterialHandle material;
    glm::mat4 transform{ 1.0f };
};

struct Camera {
    glm::mat4 view{ 1.0f };
    float vertical_fov_radians = glm::radians(60.0f);
    float near_plane = 0.1f;
    // Scales scene radiance before tonemapping.
    float exposure = 1.0f;
    // How far the image blends towards a wide blur of itself, so bright light glows into its
    // surroundings, as glare in an eye or a lens. 0 is off; a few percent looks natural.
    float bloom_strength = 0.0f;
};

struct DirectionalLight {
    // The direction the light travels in, from the light towards the scene.
    glm::vec3 direction{ 0.0f, 0.0f, -1.0f };
    glm::vec3 color{ 1.0f };
    // Irradiance on a surface facing the light. A white diffuse surface facing it reflects intensity / pi.
    float intensity = 1.0f;
};

// A directional light that the sky also shows as a disk, as bright as its irradiance spread over the
// disk. An angular radius of 0 draws no disk. Around the disk the sky shows a glow of scattered light,
// which does not light the scene.
struct CelestialLight {
    DirectionalLight light;
    // Half the angle the disk spans; the default is the real sun's.
    float angular_radius = glm::radians(0.265f);
    // Added to the sky at the disk's edge, fading to 0 at glow_angular_radius from the disk's center.
    glm::vec3 glow_radiance{ 0.0f };
    float glow_angular_radius = glm::radians(10.0f);
    // Whether objects block this light from the surfaces behind them.
    bool casts_shadows = false;
    // How far from the camera shadows reach. A shorter distance spreads the shadow map over less of the
    // scene, so nearby shadows get sharper.
    float shadow_distance = 60.0f;
};

// A light shining equally in all directions from a point. Like a real one, it lights a surface with
// intensity / distance^2, but it fades smoothly to nothing at its range, so it stops where the scene
// needs it to.
struct PointLight {
    glm::vec3 position{ 0.0f };
    glm::vec3 color{ 1.0f };
    // Irradiance on a surface 1 m away, facing the light.
    float intensity = 1.0f;
    // Must be greater than 0.
    float range = 10.0f;
};

// A point light that shines only into a cone around its direction, like a headlight.
struct SpotLight {
    glm::vec3 position{ 0.0f };
    // The direction the light shines in.
    glm::vec3 direction{ 0.0f, 0.0f, -1.0f };
    glm::vec3 color{ 1.0f };
    // Irradiance on a surface 1 m away on the cone's axis, facing the light. Independent of the cone's
    // width: a narrower cone does not make the light brighter.
    float intensity = 1.0f;
    // Must be greater than 0.
    float range = 10.0f;
    // Angles from the direction: full intensity within the inner angle, fading to 0 at the outer angle.
    // 0 <= inner_cone_angle <= outer_cone_angle <= pi.
    float inner_cone_angle = 0.0f;
    float outer_cone_angle = glm::radians(45.0f);
};

// The sky blends from the horizon color to the zenith color with elevation; it lights the scene and
// fills the background. The ground below the horizon reflects the sun and the sky.
struct Sky {
    glm::vec3 zenith_radiance{ 0.05f };
    glm::vec3 horizon_radiance{ 0.05f };
    glm::vec3 ground_albedo{ 0.2f };
};

// How the sky blends from the horizon color (0) to the zenith color (1) with z = sin(elevation).
enum class SkyGradient {
    // 1 - (1 - z)^3: a low horizon band, almost all zenith color above 30 degrees.
    Cubic,
    // sqrt(z): changes gradually all the way up.
    SquareRoot,
    // z: the horizon color reaches high, a hazy look.
    Linear
};

struct FrameDesc {
    Camera camera;
    CelestialLight sun;
    Sky sky;
    std::span<const Draw> draws;
    // At most 64 point and spot lights together.
    std::span<const PointLight> point_lights;
    std::span<const SpotLight> spot_lights;
};

// 8-bit RGBA pixels as presented (sRGB-encoded), rows from top to bottom.
struct CapturedImage {
    glm::uvec2 extent{ 0, 0 };
    std::vector<std::uint8_t> pixels;
};

struct RendererDesc {
    std::string app_name;
    WindowHandle window;
    glm::uvec2 extent{ 0, 0 };
    SkyGradient sky_gradient = SkyGradient::Cubic;
    // Width and height of the shadow map in texels.
    std::uint32_t shadow_map_size = 2048;
    // Samples per pixel for anti-aliasing (MSAA); 1 turns it off. Lowered to the highest count the
    // device supports.
    std::uint32_t msaa_samples = 4;
    bool enable_validation = false;
};

class Renderer final {
public:
    explicit Renderer(const RendererDesc& desc);
    ~Renderer();

    Renderer(Renderer&&) noexcept;
    Renderer& operator=(Renderer&&) noexcept;
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    void resize(glm::uvec2 extent);

    MeshHandle create_mesh(std::span<const Vertex> vertices, std::span<const std::uint32_t> indices);

    MaterialHandle create_material(const Material& material);

    void render(const FrameDesc& frame);

    // Renders like render() and returns the presented image, waiting for the GPU to finish the frame.
    // Returns std::nullopt when no frame could be rendered, for example while the window is minimised.
    std::optional<CapturedImage> render_and_capture(const FrameDesc& frame);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}
