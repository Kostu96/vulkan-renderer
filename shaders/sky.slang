import frame_uniforms;
import fullscreen_triangle;
import sky_lighting;

struct VertexOutput {
    float4 position : SV_Position;
    float3 view_direction;
};

// At depth 0 the infinite reverse-Z projection unprojects to a point with w = 0: a world-space
// direction. It is linear across the triangle, so it can be interpolated and normalized per pixel.
[shader("vertex")]
VertexOutput vert_main(uint vertex_index : SV_VulkanVertexID) {
    VertexOutput output;
    output.position = fullscreen_triangle_position(vertex_index);
    output.view_direction = mul(frame.inverse_view_projection, output.position).xyz;
    return output;
}

// The largest finite value of the 16-bit float HDR image. A brighter sun would store infinity, which
// the tonemapper turns into NaN.
static const float HDR_MAX = 65504.0;

// How steeply the glow falls off from the disk's edge.
static const float GLOW_FALLOFF = 4.0;

// The disk and its glow. Angles come from the chord between the unit vectors: acos(dot) loses most of
// its precision near the disk, where the dot product is close to 1.
float3 sun_radiance(float3 direction) {
    const float chord_to_sun = length(direction + frame.sun_direction);
    if (chord_to_sun <= 2.0 * sin(0.5 * frame.sun_angular_radius)) {
        return frame.sun_disk_radiance + frame.sun_glow_radiance;
    }

    const float angle_to_sun = 2.0 * asin(min(0.5 * chord_to_sun, 1.0));
    const float glow_width = max(frame.sun_glow_angular_radius - frame.sun_angular_radius, 1e-6);
    const float glow_position = saturate((angle_to_sun - frame.sun_angular_radius) / glow_width);
    return frame.sun_glow_radiance * pow(1.0 - glow_position, GLOW_FALLOFF);
}

[shader("fragment")]
float4 frag_main(VertexOutput input) : SV_Target {
    const float3 direction = normalize(input.view_direction);
    float3 radiance = sky_radiance(direction);
    if (direction.z >= 0.0) {
        radiance += sun_radiance(direction);
    }

    return float4(min(radiance, HDR_MAX), 1.0);
}
