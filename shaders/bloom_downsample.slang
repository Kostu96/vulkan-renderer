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

float3 tap(float2 uv, float2 offset) {
    return source.SampleLevel(uv + offset * constants.source_texel_size, 0.0).rgb;
}

float luminance(float3 color) {
    return dot(color, float3(0.2126, 0.7152, 0.0722));
}

// Jimenez's 13-tap downsample (Next Generation Post Processing in Call of Duty: Advanced Warfare,
// 2014): five overlapping 2x2 boxes, each the average of 4 source texels through one bilinear tap.
// The Karis average weights each box by 1 / (1 + luminance), so a single very bright texel cannot
// spread into a flickering square.
[shader("fragment")]
float4 frag_main(VertexOutput input) : SV_Target {
    const float2 uv = input.position.xy * constants.target_texel_size;

    const float3 a = tap(uv, float2(-2.0, -2.0));
    const float3 b = tap(uv, float2( 0.0, -2.0));
    const float3 c = tap(uv, float2( 2.0, -2.0));
    const float3 d = tap(uv, float2(-1.0, -1.0));
    const float3 e = tap(uv, float2( 1.0, -1.0));
    const float3 f = tap(uv, float2(-2.0,  0.0));
    const float3 g = tap(uv, float2( 0.0,  0.0));
    const float3 h = tap(uv, float2( 2.0,  0.0));
    const float3 i = tap(uv, float2(-1.0,  1.0));
    const float3 j = tap(uv, float2( 1.0,  1.0));
    const float3 k = tap(uv, float2(-2.0,  2.0));
    const float3 l = tap(uv, float2( 0.0,  2.0));
    const float3 m = tap(uv, float2( 2.0,  2.0));

    const float3 boxes[5] = {
        (d + e + i + j) * 0.25,
        (a + b + f + g) * 0.25,
        (b + c + g + h) * 0.25,
        (f + g + k + l) * 0.25,
        (g + h + l + m) * 0.25
    };
    const float box_weights[5] = { 0.5, 0.125, 0.125, 0.125, 0.125 };

    float3 sum = 0.0;
    float weight_sum = 0.0;
    for (int box = 0; box < 5; ++box) {
        float weight = box_weights[box];
        if (constants.karis_average != 0) {
            weight /= 1.0 + luminance(boxes[box]);
        }
        sum += weight * boxes[box];
        weight_sum += weight;
    }
    return float4(sum / weight_sum, 1.0);
}
