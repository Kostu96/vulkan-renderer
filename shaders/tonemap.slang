struct VertexOutput {
    float4 position : SV_Position;
};

struct TonemapConstants {
    float exposure;
};

[[vk::binding(0, 0)]]
Texture2D<float4> hdr_image;

[[vk::push_constant]]
ConstantBuffer<TonemapConstants> constants;

// Khronos PBR Neutral: keeps colors below the compression start almost unchanged and rolls
// brighter ones off towards white. https://github.com/KhronosGroup/ToneMapping
float3 tonemap_pbr_neutral(float3 color) {
    const float start_compression = 0.8 - 0.04;
    const float desaturation = 0.15;

    // Removes the ~4% white specular reflection of dielectrics from the darkest channel.
    const float darkest = min(color.r, min(color.g, color.b));
    const float offset = darkest < 0.08 ? darkest - 6.25 * darkest * darkest : 0.04;
    color -= offset;

    const float peak = max(color.r, max(color.g, color.b));
    if (peak < start_compression) {
        return color;
    }

    const float d = 1.0 - start_compression;
    const float new_peak = 1.0 - d * d / (peak + d - start_compression);
    color *= new_peak / peak;

    const float g = 1.0 - 1.0 / (desaturation * (peak - new_peak) + 1.0);
    return lerp(color, float3(new_peak), g);
}

// A single triangle with clip-space corners (-1, -1), (3, -1) and (-1, 3) covers the whole screen.
[shader("vertex")]
VertexOutput vert_main(uint vertex_index : SV_VulkanVertexID) {
    const float2 corner = float2((vertex_index << 1) & 2, vertex_index & 2);

    VertexOutput output;
    output.position = float4(corner * 2.0 - 1.0, 0.0, 1.0);
    return output;
}

[shader("fragment")]
float4 frag_main(VertexOutput input) : SV_Target {
    const float3 radiance = hdr_image.Load(int3(int2(input.position.xy), 0)).rgb;
    return float4(tonemap_pbr_neutral(radiance * constants.exposure), 1.0);
}
