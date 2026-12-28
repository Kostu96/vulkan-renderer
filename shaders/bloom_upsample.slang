import bloom;
import fullscreen_triangle;

struct VertexOutput {
    float4 position : SV_Position;
};

[[vk::binding(0, 0)]]
Sampler2D source;

[[vk::push_constant]]
ConstantBuffer<BloomConstants> constants;

[shader("vertex")]
VertexOutput vert_main(uint vertex_index : SV_VulkanVertexID) {
    VertexOutput output;
    output.position = fullscreen_triangle_position(vertex_index);
    return output;
}

// The pipeline blends with premultiplied alpha, so the target becomes
// lerp(target, upsampled, upsample_weight).
[shader("fragment")]
float4 frag_main(VertexOutput input) : SV_Target {
    const float2 uv = input.position.xy * constants.target_texel_size;
    const float3 upsampled = bloom_tent_filter(source, uv, constants.source_texel_size);
    return float4(upsampled * constants.upsample_weight, constants.upsample_weight);
}
