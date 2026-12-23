struct VertexInput {
    float2 position;
    float3 color;
};

struct VertexOutput {
    float4 position : SV_Position;
    float3 color;
};

struct FrameUniforms {
    float4x4 view_projection;
};

struct DrawConstants {
    float4x4 model;
};

ConstantBuffer<FrameUniforms> frame;

[[vk::push_constant]]
ConstantBuffer<DrawConstants> draw;

[shader("vertex")]
VertexOutput vert_main(VertexInput input) {
    VertexOutput output;
    float4 world_position = mul(draw.model, float4(input.position, 0.0, 1.0));
    output.position = mul(frame.view_projection, world_position);
    output.color = input.color;
    return output;
}

[shader("fragment")]
float4 frag_main(VertexOutput input) : SV_Target {
    return float4(input.color, 1.0);
}
