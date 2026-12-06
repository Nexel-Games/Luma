#ifndef LUMA_SHALLOW_WATER_COMMON_GLSL
#define LUMA_SHALLOW_WATER_COMMON_GLSL
// Waterscape shallow-water regions (Vulkan/Waterscape/VulkanShallowWater.cpp).
// State per cell: vec4(h, hu, hv, foam) in two ping-pong buffers; the bed
// (world height) in a third. The CPU reference of the scheme is
// Engine/Fluid/src/ShallowWater/ShallowWaterSolver.cpp - keep them in step.

const float kSwDry = 1e-4;       // m: below this a cell is dry
const float kSwVelDepth = 1e-3;  // m: thinner water has no velocity
const float kSwWetDraw = 0.004;  // m: rendered as water above this depth

float SwVel(float h, float m) { return h > kSwVelDepth ? m / h : 0.0; }

#endif
