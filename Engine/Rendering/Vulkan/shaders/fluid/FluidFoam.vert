#version 450

// Foam and spray splats (see FluidAnisotropy.comp for the foam potential):
// one camera-facing quad per particle, drawn additively into B (kernel x
// foam) and A (kernel) of the fluid thickness target during the mask pass.
// FluidWater.frag divides them: the kernel-weighted mean foam along the view
// ray, so a deep body of calm water does not add up to foam.

layout(std430, set = 0, binding = 1) readonly buffer AliveBuffer { uint aliveIndices[]; };
layout(std430, set = 0, binding = 6) readonly buffer Anisotropy { vec4 aniso[]; };

layout(push_constant) uniform FoamViewParams {
    mat4 viewProj;
    vec4 camRight;  // xyz world right
    vec4 camUp;     // xyz world up
} viewParams;

layout(location = 0) out vec2 vUV;
layout(location = 1) flat out float vFoam;

const vec2 kQuadOffsets[6] = vec2[](
    vec2(-1.0, -1.0), vec2(1.0, -1.0), vec2(1.0, 1.0),
    vec2(-1.0, -1.0), vec2(1.0, 1.0), vec2(-1.0, 1.0)
);

void main() {
    uint o = aliveIndices[gl_InstanceIndex] * 4u;
    vec4 centre = aniso[o];
    float foam = fract(centre.w);
    // Volume-equivalent radius of the particle's ellipsoid.
    float radius = pow(max(aniso[o + 1u].w * aniso[o + 2u].w * aniso[o + 3u].w, 1e-12), 1.0 / 3.0);
    // Fast spray (waterfall impacts, splashes) puffs out into a wide, soft
    // mist; slow droplets stay small; surface foam spreads a little wider.
    float neighbours = floor(centre.w);
    float extent = radius * (neighbours < 4.0 ? mix(1.1, 4.0, foam * foam) : 1.3);
    vec2 corner = kQuadOffsets[gl_VertexIndex % 6];
    vec3 world = centre.xyz + (viewParams.camRight.xyz * corner.x + viewParams.camUp.xyz * corner.y) * extent;
    gl_Position = viewParams.viewProj * vec4(world, 1.0);
    vUV = corner;
    vFoam = foam;
}
