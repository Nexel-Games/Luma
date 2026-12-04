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

// Hashed unit gradient at an integer lattice point.
vec3 LumeXGrad3(vec3 ip) {
    uint h = LumeXHash(uint(int(ip.x)) * 73856093u ^
                       uint(int(ip.y)) * 19349663u ^
                       uint(int(ip.z)) * 83492791u);
    float a = float(h & 0xFFFFu) / 65535.0 * 6.2831853;
    float b = float((h >> 16) & 0xFFFFu) / 65535.0 * 3.1415927;
    float sb = sin(b);
    return vec3(sb * cos(a), sb * sin(a), cos(b));
}

// 3D gradient (Perlin-style) noise, smooth (C1), ~[-1,1].
float LumeXGradNoise(vec3 P) {
    vec3 i = floor(P);
    vec3 f = P - i;
    vec3 u = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
    float n000 = dot(LumeXGrad3(i + vec3(0, 0, 0)), f - vec3(0, 0, 0));
    float n100 = dot(LumeXGrad3(i + vec3(1, 0, 0)), f - vec3(1, 0, 0));
    float n010 = dot(LumeXGrad3(i + vec3(0, 1, 0)), f - vec3(0, 1, 0));
    float n110 = dot(LumeXGrad3(i + vec3(1, 1, 0)), f - vec3(1, 1, 0));
    float n001 = dot(LumeXGrad3(i + vec3(0, 0, 1)), f - vec3(0, 0, 1));
    float n101 = dot(LumeXGrad3(i + vec3(1, 0, 1)), f - vec3(1, 0, 1));
    float n011 = dot(LumeXGrad3(i + vec3(0, 1, 1)), f - vec3(0, 1, 1));
    float n111 = dot(LumeXGrad3(i + vec3(1, 1, 1)), f - vec3(1, 1, 1));
    float nx00 = mix(n000, n100, u.x);
    float nx10 = mix(n010, n110, u.x);
    float nx01 = mix(n001, n101, u.x);
    float nx11 = mix(n011, n111, u.x);
    return mix(mix(nx00, nx10, u.y), mix(nx01, nx11, u.y), u.z);
}

// Divergence-free curl noise (curl of a vector potential of three decorrelated
// gradient-noise fields). Mirrors Luma::Math::CurlNoise3 on the CPU so the GPU
// simulation path produces the same incompressible turbulence.
vec3 LumeXCurlNoise(vec3 p) {
    const float e = 1.0e-2;
    const vec3 o2 = vec3(31.416, 47.853, 12.793);
    const vec3 o3 = vec3(-17.21, 8.44, -29.6);
    float dPz_dy = LumeXGradNoise(p + vec3(0, e, 0) + o3) - LumeXGradNoise(p - vec3(0, e, 0) + o3);
    float dPy_dz = LumeXGradNoise(p + vec3(0, 0, e) + o2) - LumeXGradNoise(p - vec3(0, 0, e) + o2);
    float dPx_dz = LumeXGradNoise(p + vec3(0, 0, e))      - LumeXGradNoise(p - vec3(0, 0, e));
    float dPz_dx = LumeXGradNoise(p + vec3(e, 0, 0) + o3) - LumeXGradNoise(p - vec3(e, 0, 0) + o3);
    float dPy_dx = LumeXGradNoise(p + vec3(e, 0, 0) + o2) - LumeXGradNoise(p - vec3(e, 0, 0) + o2);
    float dPx_dy = LumeXGradNoise(p + vec3(0, e, 0))      - LumeXGradNoise(p - vec3(0, e, 0));
    float inv = 1.0 / (2.0 * e);
    return vec3((dPz_dy - dPy_dz) * inv, (dPx_dz - dPz_dx) * inv, (dPy_dx - dPx_dy) * inv);
}

#endif  // LUMA_LUMEX_PARTICLE_COMMON_GLSL
