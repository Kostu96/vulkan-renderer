import draw_data;
import frame_uniforms;
import sky_lighting;

struct VertexInput {
    float3 position;
    float3 normal;
};

struct VertexOutput {
    float4 position : SV_Position;
    float3 world_position;
    float3 normal;
    nointerpolation uint material_index;
};

struct Material {
    float3 base_color;
    float roughness;
    float metallic;
};

static const float PI = 3.14159265359;
// Reflectance at normal incidence of common dielectrics (index of refraction around 1.5).
static const float DIELECTRIC_F0 = 0.04;
// Keeps alpha^2 representable and the sun's highlight wider than a pixel.
static const float MIN_ROUGHNESS = 0.045;

[[vk::binding(2, 0)]]
StructuredBuffer<Material> materials;

[[vk::binding(3, 0)]]
Sampler2DArrayShadow shadow_map;

// Each tap compares the 2x2 texels around it and blends the results by distance. Taps one texel apart
// in a square of this radius overlap into a filter over (2 * radius + 2)^2 texels whose weights fall
// off towards its edge, so shadow edges soften over a few texels instead of one.
static const int SHADOW_FILTER_RADIUS = 1;

// The share of the sun's light that reaches the point, 1 outside the shadow map.
float sun_visibility(float3 world_position, float3 normal, float n_dot_l) {
    if (frame.sun_shadow_cascade_count == 0) {
        return 1.0;
    }

    // Light grazing the surface needs the largest offset, light facing it none.
    const ShadowView view = frame.shadow_views[0];
    const float3 receiver_position = world_position + normal * (view.normal_offset * (1.0 - n_dot_l));

    // Orthographic, so w is 1.
    const float3 shadow_position = mul(view.view_projection, float4(receiver_position, 1.0)).xyz;
    const float2 uv = shadow_position.xy * 0.5 + 0.5;
    if (any(uv < 0.0) || any(uv > 1.0) || shadow_position.z > 1.0) {
        return 1.0;
    }

    float width;
    float height;
    float layers;
    shadow_map.GetDimensions(width, height, layers);
    const float2 texel_size = 1.0 / float2(width, height);

    float visibility = 0.0;
    for (int y = -SHADOW_FILTER_RADIUS; y <= SHADOW_FILTER_RADIUS; ++y) {
        for (int x = -SHADOW_FILTER_RADIUS; x <= SHADOW_FILTER_RADIUS; ++x) {
            const float2 tap_uv = uv + float2(x, y) * texel_size;
            visibility += shadow_map.SampleCmpLevelZero(float3(tap_uv, 0.0), shadow_position.z);
        }
    }

    const int taps_per_side = 2 * SHADOW_FILTER_RADIUS + 1;
    return visibility / float(taps_per_side * taps_per_side);
}

// Transforms by the cofactor matrix: the inverse transpose of the model's 3x3 part scaled by its
// determinant. The scale disappears after normalization, so normals stay perpendicular to surfaces
// under non-uniform scale without a separate normal matrix.
float3 transform_normal(float4x4 model, float3 normal) {
    const float3 x_axis = mul(model, float4(1.0, 0.0, 0.0, 0.0)).xyz;
    const float3 y_axis = mul(model, float4(0.0, 1.0, 0.0, 0.0)).xyz;
    const float3 z_axis = mul(model, float4(0.0, 0.0, 1.0, 0.0)).xyz;
    return cross(y_axis, z_axis) * normal.x + cross(z_axis, x_axis) * normal.y + cross(x_axis, y_axis) * normal.z;
}

// GGX (Trowbridge-Reitz) normal distribution function.
float distribution_ggx(float n_dot_h, float alpha) {
    const float alpha2 = alpha * alpha;
    const float f = (n_dot_h * alpha2 - n_dot_h) * n_dot_h + 1.0;
    return alpha2 / (PI * f * f);
}

// Height-correlated Smith masking-shadowing for GGX divided by the Cook-Torrance denominator
// 4 * n_dot_l * n_dot_v (Heitz 2014, as formulated in Filament).
float visibility_smith_ggx_correlated(float n_dot_v, float n_dot_l, float alpha) {
    const float alpha2 = alpha * alpha;
    const float ggx_v = n_dot_l * sqrt(n_dot_v * n_dot_v * (1.0 - alpha2) + alpha2);
    const float ggx_l = n_dot_v * sqrt(n_dot_l * n_dot_l * (1.0 - alpha2) + alpha2);
    return 0.5 / (ggx_v + ggx_l);
}

float3 fresnel_schlick(float v_dot_h, float3 f0) {
    return f0 + (1.0 - f0) * pow(1.0 - v_dot_h, 5.0);
}

// Fraction of uniform incoming light that the GGX specular lobe reflects towards the viewer: an
// analytic fit of the split-sum environment BRDF (Karis 2014, "Physically Based Shading on Mobile").
float3 ambient_specular_reflectance(float3 f0, float roughness, float n_dot_v) {
    const float4 c0 = float4(-1.0, -0.0275, -0.572, 0.022);
    const float4 c1 = float4(1.0, 0.0425, 1.04, -0.04);
    const float4 r = roughness * c0 + c1;
    const float a004 = min(r.x * r.x, exp2(-9.28 * n_dot_v)) * r.x + r.y;
    const float2 scale_bias = float2(-1.04, 1.04) * a004 + r.zw;
    return f0 * scale_bias.x + scale_bias.y;
}

// Approximates the sky and ground seen through a GGX lobe around the reflection direction: the
// horizon softens over about alpha, and as alpha reaches 1 the result becomes the cosine-weighted
// average that diffuse surfaces see.
float3 ambient_specular_radiance(float3 reflection, float alpha) {
    const float sky_weight = smoothstep(-alpha, alpha, reflection.z);
    const float3 sharp = lerp(frame.ground_radiance, sky_gradient_radiance(saturate(reflection.z)), sky_weight);
    const float3 blurred = ambient_irradiance(reflection) / PI;
    return lerp(sharp, blurred, alpha);
}

[shader("vertex")]
VertexOutput vert_main(VertexInput input, uint draw_index : SV_VulkanInstanceID) {
    const DrawData draw = draws[draw_index];

    VertexOutput output;
    float4 world_position = mul(draw.model, float4(input.position, 1.0));
    output.position = mul(frame.view_projection, world_position);
    output.world_position = world_position.xyz;
    output.normal = transform_normal(draw.model, input.normal);
    output.material_index = draw.material_index;
    return output;
}

[shader("fragment")]
float4 frag_main(VertexOutput input) : SV_Target {
    const Material material = materials[input.material_index];
    const float roughness = max(material.roughness, MIN_ROUGHNESS);
    const float alpha = roughness * roughness;
    const float3 diffuse_color = material.base_color * (1.0 - material.metallic);
    const float3 f0 = lerp(float3(DIELECTRIC_F0), material.base_color, material.metallic);

    const float3 n = normalize(input.normal);
    const float3 v = normalize(frame.camera_position - input.world_position);
    const float3 l = -frame.sun_direction;
    const float3 h = normalize(v + l);

    // Interpolated normals can face slightly away from the camera near silhouettes.
    const float n_dot_v = max(dot(n, v), 1e-4);
    const float n_dot_l = saturate(dot(n, l));
    const float n_dot_h = saturate(dot(n, h));
    const float v_dot_h = saturate(dot(v, h));

    const float3 diffuse_brdf = diffuse_color / PI;
    const float3 specular_brdf = distribution_ggx(n_dot_h, alpha)
                               * visibility_smith_ggx_correlated(n_dot_v, n_dot_l, alpha)
                               * fresnel_schlick(v_dot_h, f0);
    const float3 sun = (diffuse_brdf + specular_brdf) * frame.sun_irradiance * n_dot_l * sun_visibility(input.world_position, n, n_dot_l);

    const float3 ambient_diffuse = diffuse_brdf * ambient_irradiance(n);
    const float3 ambient_specular = ambient_specular_reflectance(f0, roughness, n_dot_v)
                                  * ambient_specular_radiance(reflect(-v, n), alpha);

    return float4(sun + ambient_diffuse + ambient_specular, 1.0);
}
