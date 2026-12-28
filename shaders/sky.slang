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

[shader("fragment")]
float4 frag_main(VertexOutput input) : SV_Target {
    return float4(sky_radiance(normalize(input.view_direction)), 1.0);
}
