import bloom;
import fullscreen_triangle;

struct VertexOutput {
    float4 position : SV_Position;
};

struct TonemapConstants {
    float2 inverse_extent;
    float2 bloom_texel_size;
    float exposure;
    float bloom_strength;
};

[[vk::binding(0, 0)]]
Texture2D<float4> hdr_image;

[[vk::binding(1, 0)]]
Sampler2D bloom_image;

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

[shader("vertex")]
VertexOutput vert_main(uint vertex_index : SV_VulkanVertexID) {
    VertexOutput output;
    output.position = fullscreen_triangle_position(vertex_index);
    return output;
}

// The renderer picks a swapchain format with 8 bits per channel.
static const float OUTPUT_LEVELS = 255.0;

float3 srgb_encode(float3 color) {
    return select(color <= 0.0031308, color * 12.92, 1.055 * pow(color, 1.0 / 2.4) - 0.055);
}

float3 srgb_decode(float3 encoded) {
    return select(encoded <= 0.04045, encoded / 12.92, pow((encoded + 0.055) / 1.055, 2.4));
}

// The 8x8 Bayer matrix entry (0 to 63) for the pixel: the bits of x ^ y and x, interleaved and reversed.
uint bayer_8x8(uint2 pixel) {
    const uint x = pixel.x & 7u;
    const uint x_xor_y = x ^ (pixel.y & 7u);
    return ((x_xor_y & 1u) << 5) | ((x & 1u) << 4) | ((x_xor_y & 2u) << 2)
         | ((x & 2u) << 1) | ((x_xor_y & 4u) >> 1) | ((x & 4u) >> 2);
}

// Offsets each pixel by an ordered pattern of less than half an output level before the swapchain
// rounds to 8 bits, so smooth gradients become a fine pattern instead of visible bands. The pattern
// repeats every 8 pixels, which keeps captured PNG images small. The swapchain encodes sRGB, so the
// offset is added in encoded space and the result decoded again. Black and white stay exact: an
// offset below half a level never rounds them to the next level.
float3 dither(float3 color, uint2 pixel) {
    const float offset = (float(bayer_8x8(pixel)) + 0.5) / 64.0 - 0.5;
    return srgb_decode(srgb_encode(saturate(color)) + offset / OUTPUT_LEVELS);
}

[shader("fragment")]
float4 frag_main(VertexOutput input) : SV_Target {
    const uint2 pixel = uint2(input.position.xy);
    const float3 radiance = hdr_image.Load(int3(pixel, 0)).rgb;
    const float2 uv = input.position.xy * constants.inverse_extent;
    const float3 bloom = bloom_tent_filter(bloom_image, uv, constants.bloom_texel_size);
    const float3 bloomed = lerp(radiance, bloom, constants.bloom_strength);
    const float3 color = tonemap_pbr_neutral(bloomed * constants.exposure);
    return float4(dither(color, pixel), 1.0);
}
