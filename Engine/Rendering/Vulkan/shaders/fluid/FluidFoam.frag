#version 450

// Soft foam splat: B accumulates kernel x foam, A the kernel (R/G hold the
// water thickness moments, untouched here).

layout(location = 0) in vec2 vUV;
layout(location = 1) flat in float vFoam;
layout(location = 0) out vec4 outDensity;

void main() {
    float r2 = dot(vUV, vUV);
    if (r2 >= 1.0) discard;
    float k = 1.0 - r2;
    float w = k * k;
    outDensity = vec4(0.0, 0.0, w * vFoam, w);
}
