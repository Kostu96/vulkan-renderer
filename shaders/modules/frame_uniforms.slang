struct FrameUniforms {
    float4x4 view_projection;
    float3 camera_position;
    float3 sun_direction;
    float3 sun_irradiance;
    float3 sky_radiance;
};

[[vk::binding(0, 0)]]
ConstantBuffer<FrameUniforms> frame;
