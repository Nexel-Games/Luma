#version 450

layout(set = 0, binding = 0) uniform sampler2D uRibbonTex;

layout(location = 0) in vec2 vUV;
layout(location = 1) in vec4 vColor;

layout(location = 0) out vec4 outColor;

void main() {
    vec4 tex = texture(uRibbonTex, vUV);
    outColor = tex * vColor;
    if (outColor.a < 0.002) discard;
}
