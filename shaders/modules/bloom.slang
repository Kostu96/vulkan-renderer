// Push constants shared by the bloom downsample and upsample passes.
struct BloomConstants {
    float2 source_texel_size;
    float2 target_texel_size;
    // Nonzero for the first downsample, which reads the HDR image.
    uint karis_average;
    float upsample_weight;
};

// A 3x3 tent filter (weights 1-2-1 by 1-2-1) around uv, one source texel apart.
float3 bloom_tent_filter(Sampler2D source, float2 uv, float2 texel_size) {
    float3 sum = 0.0;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            const float weight = float((2 - abs(x)) * (2 - abs(y)));
            sum += weight * source.SampleLevel(uv + float2(x, y) * texel_size, 0.0).rgb;
        }
    }
    return sum / 16.0;
}
