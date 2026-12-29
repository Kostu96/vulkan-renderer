// Must match MAX_SHADOW_VIEWS in renderer.cpp.
static const uint MAX_SHADOW_VIEWS = 4;

struct ShadowView {
    // World space to the clip space of the view's shadow map layer.
    float4x4 view_projection;
    // How far a receiver moves along its normal before it looks up its depth, in world units.
    float normal_offset;
};

struct FrameUniforms {
    float4x4 view_projection;
    float4x4 inverse_view_projection;
    float3 camera_position;
    float3 sun_direction;
    float sun_angular_radius;
    float3 sun_irradiance;
    float3 sun_disk_radiance;
    float3 sun_glow_radiance;
    float sun_glow_angular_radius;
    float3 sky_zenith_radiance;
    float3 sky_horizon_radiance;
    float3 ground_radiance;
    // Irradiance from the sky and the ground on surfaces facing up, sideways and down.
    float3 ambient_irradiance_up;
    float3 ambient_irradiance_side;
    float3 ambient_irradiance_down;
    // One per shadow map layer.
    ShadowView shadow_views[MAX_SHADOW_VIEWS];
    // The sun's cascades are the first shadow views; 0 means the sun casts no shadows.
    uint sun_shadow_cascade_count;
    uint local_light_count;
};

[[vk::binding(0, 0)]]
ConstantBuffer<FrameUniforms> frame;
