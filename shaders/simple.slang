struct VertexInput {
    float3 position;
    float3 normal;
    float3 color;
};

struct VertexOutput {
    float4 position : SV_Position;
    float3 normal;
    float3 color;
};

struct FrameUniforms {
    float4x4 view_projection;
    float3 sun_direction;
    float3 sun_radiance;
};

struct DrawConstants {
    float4x4 model;
};

static const float3 AMBIENT_RADIANCE = float3(0.05, 0.05, 0.05);

ConstantBuffer<FrameUniforms> frame;

[[vk::push_constant]]
ConstantBuffer<DrawConstants> draw;

// Transforms by the cofactor matrix: the inverse transpose of the model's 3x3 part scaled by its
// determinant. The scale disappears after normalization, so normals stay perpendicular to surfaces
// under non-uniform scale without a separate normal matrix.
float3 transform_normal(float4x4 model, float3 normal) {
    const float3 x_axis = mul(model, float4(1.0, 0.0, 0.0, 0.0)).xyz;
    const float3 y_axis = mul(model, float4(0.0, 1.0, 0.0, 0.0)).xyz;
    const float3 z_axis = mul(model, float4(0.0, 0.0, 1.0, 0.0)).xyz;
    return cross(y_axis, z_axis) * normal.x + cross(z_axis, x_axis) * normal.y + cross(x_axis, y_axis) * normal.z;
}

[shader("vertex")]
VertexOutput vert_main(VertexInput input) {
    VertexOutput output;
    float4 world_position = mul(draw.model, float4(input.position, 1.0));
    output.position = mul(frame.view_projection, world_position);
    output.normal = transform_normal(draw.model, input.normal);
    output.color = input.color;
    return output;
}

[shader("fragment")]
float4 frag_main(VertexOutput input) : SV_Target {
    const float3 normal = normalize(input.normal);
    const float n_dot_l = max(dot(normal, -frame.sun_direction), 0.0);
    const float3 radiance = frame.sun_radiance * n_dot_l + AMBIENT_RADIANCE;
    return float4(input.color * radiance, 1.0);
}
