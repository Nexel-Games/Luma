#version 450

// Screen-space ambient occlusion. Reconstructs world position from depth,
// samples a cosine-weighted hemisphere around the surface normal, and counts
// how many samples are occluded by nearer depth. Output is a single-channel
// occlusion factor in [0,1] (1 = fully lit, 0 = fully occluded), consumed by the
// deferred lighting pass to modulate the ambient/IBL term.

layout(binding = 0) uniform sampler2D gDepth;
layout(binding = 1) uniform sampler2D gNormal;  // RGB = encoded world normal

layout(binding = 2) uniform SsaoParams {
    mat4 invViewProj;   // clip -> world
    mat4 viewProj;      // world -> clip
    vec2 resolution;
    float radius;       // world-space sample radius
    float bias;         // depth bias (self-occlusion guard)
    float intensity;    // occlusion strength
    float power;        // falloff exponent
    float sampleCount;  // hemisphere samples
    float pad;
} pc;

layout(location = 0) in vec2 vUV;
layout(location = 0) out float outAO;

vec3 WorldFromDepth(vec2 uv, float depth) {
    vec4 clip = vec4(uv * 2.0 - 1.0, depth, 1.0);
    vec4 w = pc.invViewProj * clip;
    return w.xyz / w.w;
}

float Hash(vec2 p) {
    return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453);
}

// Cosine-weighted hemisphere sample around normal N for sample index i.
vec3 HemisphereSample(vec3 N, int i, int count, float rnd) {
    float u = (float(i) + rnd) / float(count);
    float v = Hash(vec2(float(i) * 0.37, rnd));
    float phi = 6.2831853 * v;
    float cosT = sqrt(1.0 - u);
    float sinT = sqrt(u);
    vec3 up = abs(N.y) < 0.999 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    vec3 T = normalize(cross(up, N));
    vec3 B = cross(N, T);
    return normalize(T * (cos(phi) * sinT) + B * (sin(phi) * sinT) + N * cosT);
}

void main() {
    float depth = texture(gDepth, vUV).r;
    if (depth >= 1.0) {  // background / sky: no occlusion
        outAO = 1.0;
        return;
    }
    vec3 P = WorldFromDepth(vUV, depth);
    vec3 N = normalize(texture(gNormal, vUV).rgb * 2.0 - 1.0);

    int count = int(pc.sampleCount + 0.5);
    float rnd = Hash(vUV * pc.resolution);
    float occlusion = 0.0;
    for (int i = 0; i < count; ++i) {
        vec3 dir = HemisphereSample(N, i, count, rnd);
        float r = pc.radius * ((float(i) + 1.0) / float(count));  // spread samples out
        vec3 samplePos = P + dir * r;

        vec4 sClip = pc.viewProj * vec4(samplePos, 1.0);
        vec2 sUV = (sClip.xy / sClip.w) * 0.5 + 0.5;
        if (sUV.x < 0.0 || sUV.x > 1.0 || sUV.y < 0.0 || sUV.y > 1.0) continue;

        float sDepth = texture(gDepth, sUV).r;
        vec3 sWorld = WorldFromDepth(sUV, sDepth);
        // Occluded if the geometry at sUV is closer to the camera than our sample
        // and within the radius (range check avoids halos across depth gaps).
        float sampleDist = distance(P, samplePos);
        float geomDist = distance(P, sWorld);
        if (geomDist < sampleDist - pc.bias) {
            float rangeCheck = smoothstep(0.0, 1.0, pc.radius / max(geomDist, 1e-4));
            occlusion += rangeCheck;
        }
    }
    occlusion = occlusion / float(count);
    float ao = 1.0 - occlusion * pc.intensity;
    outAO = pow(clamp(ao, 0.0, 1.0), max(pc.power, 1e-3));
}
