import frame_uniforms;
import fullscreen_triangle;

[shader("vertex")]
float4 vert_main(uint vertex_index : SV_VulkanVertexID) : SV_Position {
    return fullscreen_triangle_position(vertex_index);
}

[shader("fragment")]
float4 frag_main() : SV_Target {
    return float4(frame.sky_radiance, 1.0);
}
