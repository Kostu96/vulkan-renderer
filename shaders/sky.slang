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

// Compares chords between unit vectors instead of angles: acos(dot) loses most of its precision this
// close to 1.
bool inside_sun_disk(float3 direction) {
    const float chord_to_sun = length(direction + frame.sun_direction);
    return chord_to_sun <= 2.0 * sin(0.5 * frame.sun_angular_radius);
}

[shader("fragment")]
float4 frag_main(VertexOutput input) : SV_Target {
    const float3 direction = normalize(input.view_direction);
    float3 radiance = sky_radiance(direction);
    if (direction.z >= 0.0 && inside_sun_disk(direction)) {
        radiance += frame.sun_disk_radiance;
    }

    return float4(min(radiance, HDR_MAX), 1.0);
}
