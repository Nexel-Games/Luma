#ifndef LUMA_SHALLOW_WATER_DRAW_GLSL
#define LUMA_SHALLOW_WATER_DRAW_GLSL
#include "ShallowWaterCommon.glsl"
// Draw-side bindings of a shallow-water region (set 0; VulkanShallowWater.cpp FrameGpu).
layout(std140, set = 0, binding = 0) uniform SwFrame {
    mat4 viewProj;
    mat4 invViewProj;
    vec4 camPos;               // xyz camera, w time (s)
    vec4 grid;                 // x nx, y nz, z cell size, w current state buffer (0 A, 1 B)
    vec4 origin;               // xy world xz of cell (0,0), z foam amount, w reflection intensity
    vec4 foam;                 // rgb foam colour, w -
    vec4 shallowColor;         // water material (FluidWaterOptics): rgb colour, a opacity
    vec4 deepColor;            // rgb colour, a opacity
    vec4 absorptionIOR;        // rgb absorption (1/m), a index of refraction
    vec4 scatteringRoughness;  // rgb -, a roughness
    vec4 misc;                 // x depth fade (m), y specular, z grazing opacity, w refraction scale
    vec4 contact;              // x contact foam width (m), y strength
} sw;
layout(std430, set = 0, binding = 1) readonly buffer SwStateA { vec4 s[]; } swA;
layout(std430, set = 0, binding = 2) readonly buffer SwBed { float z[]; } swBed;
layout(std430, set = 0, binding = 5) readonly buffer SwStateB { vec4 s[]; } swB;

int SwNX() { return int(sw.grid.x); }
int SwNZ() { return int(sw.grid.y); }
vec4 SwState(int idx) { return sw.grid.w < 0.5 ? swA.s[idx] : swB.s[idx]; }
#endif
