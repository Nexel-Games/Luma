// WaterscapeOptics.glsl - Physically based water optics: Beer-Lambert
// wavelength-dependent absorption, Schlick Fresnel, and volume scattering.

#ifndef LUMA_WATERSCAPE_OPTICS_GLSL
#define LUMA_WATERSCAPE_OPTICS_GLSL

// Beer-Lambert law: T(d) = exp(-sigma_a * d)
vec3 WaterBeerLambertTransmission(vec3 sigmaA, float distanceMeters) {
    return exp(-sigmaA * max(distanceMeters, 0.0));
}

// Schlick Fresnel approximation using IOR (e.g. 1.333 -> F0 ~= 0.02).
float WaterSchlickFresnel(vec3 N, vec3 V, float ior) {
    float f0 = (1.0 - ior) / (1.0 + ior);
    f0 = f0 * f0;
    float cosTheta = clamp(dot(normalize(N), normalize(V)), 0.0, 1.0);
    return f0 + (1.0 - f0) * pow(1.0 - cosTheta, 5.0);
}

// Depth-integrated subsurface / volume scattering contribution.
vec3 WaterVolumeScattering(vec3 scatteringColor, vec3 sigmaA, float opticalDepth, vec3 N, vec3 V) {
    vec3 transmittance = WaterBeerLambertTransmission(sigmaA, opticalDepth);
    float scatterWeight = 1.0 - clamp(dot(transmittance, vec3(0.3333)), 0.0, 1.0);
    float forwardView = mix(0.65, 1.15, 1.0 - clamp(dot(N, V), 0.0, 1.0));
    return scatteringColor * scatterWeight * forwardView;
}

#endif  // LUMA_WATERSCAPE_OPTICS_GLSL
