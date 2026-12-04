#version 450

layout(set = 0, binding = 0) uniform sampler2D uHalfVolTex;

layout(location = 0) in vec2 vUV;
layout(location = 0) out vec4 outColor;

void main() {
    // Hardware blend is (ONE, SRC_ALPHA): out = src.rgb + dst.rgb * src.a
    vec4 vol = texture(uHalfVolTex, vUV);
    outColor = vol;
}
