#ifndef LUMA_FLUID_COMMON_GLSL
#define LUMA_FLUID_COMMON_GLSL

// All buffers are std430. Each particle is 80 bytes and matches the existing
// billboard vertex shader's storage layout. The cell chain uses
// collision-checked packed coordinates, so a hash collision cannot mix cells.
struct FluidParticle {
    vec4 positionAge;  // xyz position, w density
    vec4 velocityLife; // xyz velocity, w lifetime (1 for debug particles)
    vec4 color;        // rgba
    vec4 sizeRotSeed;  // xy diameter, zw rotation and seed
    vec4 custom0;      // xyz predicted position, w lambda
};

layout(std430, set = 0, binding = 0) buffer Particles { FluidParticle particles[]; };
layout(std430, set = 0, binding = 1) buffer CellHeads { uint heads[]; };
layout(std430, set = 0, binding = 2) buffer CellNext { uint nextParticle[]; };
layout(std430, set = 0, binding = 3) buffer CellKeys { uvec2 keys[]; };
layout(std430, set = 0, binding = 4) buffer Corrections { vec4 corrections[]; };

layout(push_constant) uniform FluidParams {
    vec4 boundsMin;
    vec4 boundsMax;
    vec4 gravityDt;  // xyz gravity; w dt
    vec4 params;     // x h, y spacing, z mass/rho0, w rho0
    uvec4 counts;    // x activeCount, y tableSize, z maxNeighbors, w unused
} fluid;

const float FLUID_PI = 3.14159265358979323846;
float poly6(float r2) {
    float h = fluid.params.x;
    if (r2 >= h*h) return 0.0;
    float d = h*h-r2;
    return 315.0/(64.0*FLUID_PI) * d*d*d / pow(h, 9.0);
}
vec3 spiky(vec3 delta) {
    float r = length(delta), h = fluid.params.x;
    if (r < 1e-6 || r >= h) return vec3(0.0);
    return delta * (-45.0/(FLUID_PI*pow(h, 6.0)) * (h-r)*(h-r)/r);
}
ivec3 cellOf(vec3 p) { return ivec3(floor(p/fluid.params.x)); }
uvec2 cellKey(ivec3 c) {
    // Mirror FluidSpatialGrid::PackCell, for coordinates in its defined range.
    uvec3 v = uvec3(clamp(c, ivec3(-1048576), ivec3(1048575)) + 1048576);
    return uvec2((v.y << 21) | v.z, (v.x << 10) | (v.y >> 11));
}
uint cellBucket(uvec2 key) {
    uint h = (key.x ^ (key.y * 0x9e3779b9u)) * 0x85ebca6bu;
    return (h ^ (h >> 16)) % fluid.counts.y;
}
#endif
