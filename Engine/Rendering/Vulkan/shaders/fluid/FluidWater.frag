#version 450
#extension GL_GOOGLE_include_directive : require

#include "waterscape/WaterscapeOptics.glsl"

layout(std140, set = 0, binding = 2) uniform WaterOptics {
    vec4 shallowColor;         // rgb color, a opacity
    vec4 deepColor;            // rgb color, a opacity
    vec4 absorptionIOR;        // rgb absorption, a index of refraction
    vec4 scatteringRoughness;  // rgb scattering, a roughness
    vec4 misc;                 // depth fade, specular, grazing opacity, refraction scale
} water;
layout(set = 0, binding = 3) uniform sampler2D uSceneColor;

layout(location = 0) in vec2 vUV;
layout(location = 1) in vec4 vColor;
layout(location = 0) out vec4 outColor;

void main() {
    vec2 xy = vUV * 2.0 - 1.0;
    float r2 = dot(xy, xy);
    if (r2 >= 1.0) discard;

    vec3 N = vec3(xy, sqrt(max(1.0 - r2, 0.0)));
    vec3 V = vec3(0.0, 0.0, 1.0);
    float opticalDepth = 0.35 + 0.65 * (1.0 - N.z);
    float depthMix = clamp(opticalDepth / max(water.misc.x, 0.05), 0.0, 1.0);
    vec3 tint = mix(water.shallowColor.rgb, water.deepColor.rgb, depthMix);

    vec2 screenUV = gl_FragCoord.xy / vec2(textureSize(uSceneColor, 0));
    vec2 offset = N.xy * water.misc.w * (0.35 + 0.65 * opticalDepth);
    vec3 background = texture(uSceneColor, clamp(screenUV + offset, vec2(0.001), vec2(0.999))).rgb;
    vec3 transmission = WaterBeerLambertTransmission(water.absorptionIOR.rgb, opticalDepth);
    vec3 scattering = WaterVolumeScattering(water.scatteringRoughness.rgb,
        water.absorptionIOR.rgb, opticalDepth, N, V);
    vec3 refracted = background * transmission + tint * (1.0 - transmission) + scattering;

    float fresnel = WaterSchlickFresnel(N, V, water.absorptionIOR.w);
    vec3 reflection = mix(vec3(0.12, 0.18, 0.24), vec3(0.55, 0.72, 0.88), N.z);
    vec3 sun = normalize(vec3(-0.35, 0.70, 0.62));
    vec3 H = normalize(sun + V);
    float gloss = mix(10.0, 100.0, 1.0 - water.scatteringRoughness.w);
    float specular = pow(max(dot(N, H), 0.0), gloss) * water.misc.y;
    vec3 rgb = mix(refracted, reflection, fresnel) + vec3(specular);

    float coverage = 1.0 - smoothstep(0.80, 0.99, sqrt(r2));
    float opacity = mix(water.shallowColor.a, water.deepColor.a, depthMix);
    opacity = max(opacity, fresnel + water.misc.z * (1.0 - N.z));
    outColor = vec4(rgb, coverage * clamp(opacity, 0.08, 0.98) * vColor.a);
}
