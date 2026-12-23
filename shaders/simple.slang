struct VertexInput {
    float3 position;
    float3 normal;
};

struct VertexOutput {
    float4 position : SV_Position;
    float3 normal;
    nointerpolation uint material_index;
};

struct FrameUniforms {
    float4x4 view_projection;
    float3 sun_direction;
    float3 sun_radiance;
};

struct DrawData {
    float4x4 model;
    uint material_index;
};

struct Material {
    float3 base_color;
};

static const float3 AMBIENT_RADIANCE = float3(0.05, 0.05, 0.05);

[[vk::binding(0, 0)]]
ConstantBuffer<FrameUniforms> frame;

[[vk::binding(1, 0)]]
StructuredBuffer<DrawData> draws;

[[vk::binding(2, 0)]]
StructuredBuffer<Material> materials;

// Transforms by the cofactor matrix: the inverse transpose of the model's 3x3 part scaled by its
// determinant. The scale disappears after normalization, so normals stay perpendicular to surfaces
// under non-uniform scale without a separate normal matrix.
float3 transform_normal(float4x4 model, float3 normal) {
    const float3 x_axis = mul(model, float4(1.0, 0.0, 0.0, 0.0)).xyz;
    const float3 y_axis = mul(model, float4(0.0, 1.0, 0.0, 0.0)).xyz;
    const float3 z_axis = mul(model, float4(0.0, 0.0, 1.0, 0.0)).xyz;
    return cross(y_axis, z_axis) * normal.x + cross(z_axis, x_axis) * normal.y + cross(x_axis, y_axis) * normal.z;
}

// The renderer passes each draw's index as firstInstance, so the instance index selects its DrawData.
[shader("vertex")]
VertexOutput vert_main(VertexInput input, uint draw_index : SV_VulkanInstanceID) {
    const DrawData draw = draws[draw_index];

    VertexOutput output;
    float4 world_position = mul(draw.model, float4(input.position, 1.0));
    output.position = mul(frame.view_projection, world_position);
    output.normal = transform_normal(draw.model, input.normal);
    output.material_index = draw.material_index;
    return output;
}

[shader("fragment")]
float4 frag_main(VertexOutput input) : SV_Target {
    const Material material = materials[input.material_index];
    const float3 normal = normalize(input.normal);
    const float n_dot_l = max(dot(normal, -frame.sun_direction), 0.0);
    const float3 radiance = frame.sun_radiance * n_dot_l + AMBIENT_RADIANCE;
    return float4(material.base_color * radiance, 1.0);
}
