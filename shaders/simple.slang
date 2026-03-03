struct VertexInput {
    float2 position;
    float3 color;
};

struct VertexOutput {
    float4 position : SV_Position;
    float3 color;
};

struct UniformBuffer {
    float4x4 mvp;
};

ConstantBuffer<UniformBuffer> ubo;

[shader("vertex")]
VertexOutput vert_main(VertexInput input) {
    VertexOutput output;
    output.position = mul(ubo.mvp, float4(input.position, 0.0, 1.0));
    output.color = input.color;
    return output;
}

[shader("fragment")]
float4 frag_main(VertexOutput input) : SV_Target {
    return float4(input.color, 1.0);
}
