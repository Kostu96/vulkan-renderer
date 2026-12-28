import draw_data;
import frame_uniforms;

struct ShadowPassConstants {
    uint shadow_view_index;
};

[[vk::push_constant]]
ConstantBuffer<ShadowPassConstants> constants;

// Depth only: the pipeline has no fragment shader, the rasterizer writes the depth.
[shader("vertex")]
float4 vert_main(float3 position, uint draw_index : SV_VulkanInstanceID) : SV_Position {
    const float4 world_position = mul(draws[draw_index].model, float4(position, 1.0));
    return mul(frame.shadow_views[constants.shadow_view_index].view_projection, world_position);
}
