#ifndef LUMA_LUMEX_PARTICLE_COMMON_GLSL
#define LUMA_LUMEX_PARTICLE_COMMON_GLSL

struct GpuParticle {
    vec4 positionAge;      // xyz = position, w = age
    vec4 velocityLife;     // xyz = velocity, w = lifetime
    vec4 color;            // rgba
    vec4 sizeRotSeed;      // xy = spriteSize, z = rotation, w = uintBitsToFloat(seed)
    vec4 custom0;          // user / ribbon / flipbook attributes
};

struct GpuDrawIndirectCommand {
    uint vertexCount;
    uint instanceCount;
    uint firstVertex;
    uint firstInstance;
};

struct GpuDispatchIndirectCommand {
    uint x;
    uint y;
    uint z;
};

uint LumeXHash(uint x) {
    x ^= x >> 16u;
    x *= 0x7feb352du;
    x ^= x >> 15u;
    x *= 0x846ca68bu;
    x ^= x >> 16u;
    return x;
}

float LumeXRandomFloat(inout uint state) {
    state = LumeXHash(state);
    return float(state >> 8u) * (1.0 / 16777216.0);
}

vec3 LumeXCurlNoise(vec3 p) {
    float n1 = sin(p.y * 1.7 + p.z * 1.3) * cos(p.x * 1.1 - p.z * 0.9);
    float n2 = cos(p.z * 1.5 - p.x * 1.2) * sin(p.y * 1.4 + p.x * 0.8);
    float n3 = sin(p.x * 1.6 + p.y * 1.1) * cos(p.z * 1.3 - p.y * 1.0);
    return vec3(n1, n2, n3);
}

#endif  // LUMA_LUMEX_PARTICLE_COMMON_GLSL
