#ifndef LUMA_PARTICLE_VOLUME_COMMON_GLSL
#define LUMA_PARTICLE_VOLUME_COMMON_GLSL

struct VolGpuParticle {
    vec4 posRadius;         // xyz = world position, w = radius
    vec4 anisoDensity;      // xyz = anisotropic scale, w = density
    vec4 color;             // rgba = particle color * material albedo
    vec4 emitTempAgeMode;   // x = emission, y = temperature, z = normalizedAge, w = float(falloffMode)
    vec4 noiseParams;       // x = noiseStrength, y = noiseFrequency, z = absorption, w = scattering
};

float VolHash31(vec3 p) {
    p = fract(p * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z);
}

float VolNoise3D(vec3 p) {
    vec3 i = floor(p);
    vec3 f = fract(p);
    vec3 u = f * f * (3.0 - 2.0 * f);

    float n000 = VolHash31(i + vec3(0.0, 0.0, 0.0));
    float n100 = VolHash31(i + vec3(1.0, 0.0, 0.0));
    float n010 = VolHash31(i + vec3(0.0, 1.0, 0.0));
    float n110 = VolHash31(i + vec3(1.0, 1.0, 0.0));
    float n001 = VolHash31(i + vec3(0.0, 0.0, 1.0));
    float n101 = VolHash31(i + vec3(1.0, 0.0, 1.0));
    float n011 = VolHash31(i + vec3(0.0, 1.0, 1.0));
    float n111 = VolHash31(i + vec3(1.0, 1.0, 1.0));

    float nx00 = mix(n000, n100, u.x);
    float nx10 = mix(n010, n110, u.x);
    float nx01 = mix(n001, n101, u.x);
    float nx11 = mix(n011, n111, u.x);
    float nxy0 = mix(nx00, nx10, u.y);
    float nxy1 = mix(nx01, nx11, u.y);
    return mix(nxy0, nxy1, u.z);
}

float VolFbm3D(vec3 p) {
    float v = 0.0;
    float a = 0.5;
    for (int i = 0; i < 3; ++i) {
        v += a * VolNoise3D(p);
        p = p * 2.03 + vec3(17.1, 31.7, 11.3);
        a *= 0.5;
    }
    return v;
}

// Domain-warped, eroding turbulence that carves a smooth density blob into
// turbulent fire/smoke tongues -- a cheap stand-in for a grid fluid sim, as used
// for real-time clouds/fire (domain warp = "noise warped by noise", then erode
// so low values reach zero instead of merely dimming). `p` should already carry
// the frequency scale and upward time scroll. `strength` in [0,1] controls how
// aggressively the blob is carved. Returns a 0..~1.45 density multiplier.
float VolErosion(vec3 p, float strength) {
    vec2 w = vec2(VolFbm3D(p + vec3(19.3, 7.1, 42.9)),
                  VolFbm3D(p + vec3(47.7, 23.5, 8.2)));
    vec3 pw = p + vec3(w - 0.5, w.x - 0.5) * 2.2;          // domain warp
    float n = VolFbm3D(pw);
    float ridged = 1.0 - abs(2.0 * VolFbm3D(pw * 2.03) - 1.0); // flame tongues
    n = mix(n, ridged, 0.4);
    float lo = mix(0.12, 0.52, clamp(strength, 0.0, 1.0));
    return smoothstep(lo, lo + 0.5, n) * 1.45;
}

// Temperature-driven blackbody emission ramp (0 = cool smoke, 1+ = hot plasma/fire)
vec3 VolBlackbody(float temp) {
    float t = clamp(temp, 0.0, 2.0);
    vec3 cold = vec3(0.18, 0.05, 0.01);
    vec3 orange = vec3(1.0, 0.36, 0.04);
    vec3 yellow = vec3(1.0, 0.84, 0.38);
    vec3 whiteHot = vec3(1.0, 0.98, 0.92);
    if (t < 0.4) return mix(cold, orange, t / 0.4);
    if (t < 0.85) return mix(orange, yellow, (t - 0.4) / 0.45);
    return mix(yellow, whiteHot, clamp((t - 0.85) / 0.65, 0.0, 1.0));
}

float VolHenyeyGreenstein(float cosTheta, float g) {
    float g2 = g * g;
    float denom = max(0.001, 1.0 + g2 - 2.0 * g * cosTheta);
    return (1.0 - g2) / (4.0 * 3.14159265 * pow(denom, 1.5));
}

#endif
