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
    float3 emissive;
    float metallic;
};

static const float PI = 3.14159265359;
// Reflectance at normal incidence of common dielectrics (index of refraction around 1.5).
static const float DIELECTRIC_F0 = 0.04;
// Keeps alpha^2 representable and the sun's highlight wider than a pixel.
static const float MIN_ROUGHNESS = 0.045;
// Keeps a local light's irradiance finite on surfaces touching it.
static const float MIN_LIGHT_DISTANCE_SQUARED = 0.01 * 0.01;

[[vk::binding(2, 0)]]
StructuredBuffer<Material> materials;

[[vk::binding(3, 0)]]
Sampler2DArrayShadow shadow_map;

struct LocalLight {
    float3 position;
    float inverse_range_squared;
    // Color times intensity.
    float3 intensity;
    // The light is scaled by saturate(dot(direction, light to surface) * cone_scale + cone_offset)^2,
    // which is 1 everywhere for a point light (scale 0, offset 1).
    float cone_scale;
    float3 direction;
    float cone_offset;
};

[[vk::binding(4, 0)]]
StructuredBuffer<LocalLight> local_lights;

// Percentage-closer filtering with a 5x5 texel tent, from 3x3 hardware comparisons that each blend 2x2
// texels: the taps' offsets and weights depend on where the lookup lies within its texel, so the summed
// weights per texel form 1-3-4-3-1 along each axis at a texel's center and change smoothly as the lookup
// moves, without the texel grid showing through. Castano, "Shadow Mapping Summary - Part 1", 2013.
struct TentTaps {
    float3 offsets;
    float3 weights;
};

// fraction is the lookup's position past the nearest texel corner, in [0, 1).
TentTaps tent_taps(float fraction) {
    TentTaps taps;
    taps.weights = float3(4.0 - 3.0 * fraction, 7.0, 1.0 + 3.0 * fraction);
    taps.offsets = float3((3.0 - 2.0 * fraction) / taps.weights.x - 2.0,
                          (3.0 + fraction) / taps.weights.y,
                          fraction / taps.weights.z + 2.0);
    return taps;
}

float filter_shadow_map(float2 uv, float layer, float depth) {
    float width;
    float height;
    float layers;
    shadow_map.GetDimensions(width, height, layers);
    const float2 size = float2(width, height);

    const float2 texel_position = uv * size;
    const float2 corner = floor(texel_position + 0.5);
    const float2 fraction = texel_position + 0.5 - corner;
    const TentTaps u = tent_taps(fraction.x);
    const TentTaps v = tent_taps(fraction.y);

    float visibility = 0.0;
    for (int y = 0; y < 3; ++y) {
        for (int x = 0; x < 3; ++x) {
            const float2 tap_uv = (corner - 0.5 + float2(u.offsets[x], v.offsets[y])) / size;
            visibility += u.weights[x] * v.weights[y] * shadow_map.SampleCmpLevelZero(float3(tap_uv, layer), depth);
        }
    }
    return visibility / 144.0;
}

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

    return filter_shadow_map(uv, 0.0, shadow_position.z);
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
    const float sky_weight = smoothstep(-alpha, alpha, reflection.y);
    const float3 sharp = lerp(frame.ground_radiance, sky_gradient_radiance(saturate(reflection.y)), sky_weight);
    const float3 blurred = ambient_irradiance(reflection) / PI;
    return lerp(sharp, blurred, alpha);
}

// What the BRDF needs to know about the shaded point, independent of the light.
struct Surface {
    float3 normal;
    float3 view;
    float n_dot_v;
    float3 diffuse_color;
    float3 f0;
    float alpha;
};

// Light reflected towards the viewer from a light arriving from direction l with the given irradiance
// on a surface facing it.
float3 direct_lighting(Surface surface, float3 l, float3 irradiance) {
    const float3 h = normalize(surface.view + l);
    const float n_dot_l = saturate(dot(surface.normal, l));
    const float n_dot_h = saturate(dot(surface.normal, h));
    const float v_dot_h = saturate(dot(surface.view, h));

    const float3 diffuse_brdf = surface.diffuse_color / PI;
    const float3 specular_brdf = distribution_ggx(n_dot_h, surface.alpha)
                               * visibility_smith_ggx_correlated(surface.n_dot_v, n_dot_l, surface.alpha)
                               * fresnel_schlick(v_dot_h, surface.f0);
    return (diffuse_brdf + specular_brdf) * irradiance * n_dot_l;
}

// Inverse-square falloff windowed to reach 0 at the light's range (Karis 2013, "Real Shading in Unreal
// Engine 4"): almost physical near the light, smooth at the edge.
float3 local_light_irradiance(LocalLight light, float distance_squared) {
    const float range_fraction_squared = distance_squared * light.inverse_range_squared;
    const float window = saturate(1.0 - range_fraction_squared * range_fraction_squared);
    return light.intensity * (window * window) / distance_squared;
}

// Fades from the inner to the outer cone angle, squared for a softer edge, as in glTF's
// KHR_lights_punctual.
float spot_cone_attenuation(LocalLight light, float3 l) {
    const float attenuation = saturate(dot(light.direction, -l) * light.cone_scale + light.cone_offset);
    return attenuation * attenuation;
}

float3 local_lighting(Surface surface, float3 world_position) {
    float3 radiance = float3(0.0);
    for (uint i = 0; i < frame.local_light_count; ++i) {
        const LocalLight light = local_lights[i];
        const float3 to_light = light.position - world_position;
        const float distance_squared = max(dot(to_light, to_light), MIN_LIGHT_DISTANCE_SQUARED);
        const float3 l = to_light * rsqrt(distance_squared);
        const float3 irradiance = local_light_irradiance(light, distance_squared) * spot_cone_attenuation(light, l);
        radiance += direct_lighting(surface, l, irradiance);
    }
    return radiance;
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

    Surface surface;
    surface.normal = normalize(input.normal);
    surface.view = normalize(frame.camera_position - input.world_position);
    // Interpolated normals can face slightly away from the camera near silhouettes.
    surface.n_dot_v = max(dot(surface.normal, surface.view), 1e-4);
    surface.diffuse_color = material.base_color * (1.0 - material.metallic);
    surface.f0 = lerp(float3(DIELECTRIC_F0), material.base_color, material.metallic);
    surface.alpha = roughness * roughness;

    const float3 sun_l = -frame.sun_direction;
    const float sun_n_dot_l = saturate(dot(surface.normal, sun_l));
    const float3 sun = direct_lighting(surface, sun_l, frame.sun_irradiance)
                     * sun_visibility(input.world_position, surface.normal, sun_n_dot_l);

    const float3 ambient_diffuse = surface.diffuse_color / PI * ambient_irradiance(surface.normal);
    const float3 ambient_specular = ambient_specular_reflectance(surface.f0, roughness, surface.n_dot_v)
                                  * ambient_specular_radiance(reflect(-surface.view, surface.normal), surface.alpha);

    const float3 local = local_lighting(surface, input.world_position);

    return float4(sun + local + ambient_diffuse + ambient_specular + material.emissive, 1.0);
}
