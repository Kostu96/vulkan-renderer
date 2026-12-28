import frame_uniforms;

// The values of vkr::SkyGradient; the renderer sets one when it creates the pipelines.
[vk::constant_id(0)]
const int SKY_GRADIENT = 0;

static const int SKY_GRADIENT_SQUARE_ROOT = 1;
static const int SKY_GRADIENT_LINEAR = 2;

// How far the sky has blended from the horizon color to the zenith color at z = sin(elevation).
// Must match sky_gradient() in renderer.cpp, which integrates it for the ambient light.
float sky_gradient(float z) {
    switch (SKY_GRADIENT) {
    case SKY_GRADIENT_SQUARE_ROOT:
        return sqrt(z);
    case SKY_GRADIENT_LINEAR:
        return z;
    default:
        const float below_zenith = 1.0 - z;
        return 1.0 - below_zenith * below_zenith * below_zenith;
    }
}

float3 sky_gradient_radiance(float z) {
    return lerp(frame.sky_horizon_radiance, frame.sky_zenith_radiance, sky_gradient(z));
}

// Radiance arriving from the direction: the sky gradient above the horizon, the ground below it.
float3 sky_radiance(float3 direction) {
    if (direction.z < 0.0) {
        return frame.ground_radiance;
    }

    return sky_gradient_radiance(direction.z);
}

// Exact for a uniform sky over a uniform ground; a close fit for a gradient.
float3 ambient_irradiance(float3 normal) {
    if (normal.z >= 0.0) {
        return lerp(frame.ambient_irradiance_side, frame.ambient_irradiance_up, normal.z);
    }

    return lerp(frame.ambient_irradiance_side, frame.ambient_irradiance_down, -normal.z);
}
