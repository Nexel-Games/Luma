#version 450

layout(location = 0) in vec3 inPos;
layout(location = 1) in vec2 inUV;
layout(location = 2) in vec4 inColor;

layout(push_constant) uniform RibbonParams {
    mat4 viewProj;
    vec4 tint;
} params;

layout(location = 0) out vec2 vUV;
layout(location = 1) out vec4 vColor;

void main() {
    gl_Position = params.viewProj * vec4(inPos, 1.0);
    vUV = inUV;
    vColor = inColor * params.tint;
}
