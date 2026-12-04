#version 450

layout(set = 0, binding = 2) uniform sampler2D uSpriteTex;

layout(location = 0) in vec2 vUV;
layout(location = 1) in vec4 vColor;
layout(location = 2) in float vNormAge;

layout(location = 0) out vec4 outColor;

void main() {
    vec4 tex = texture(uSpriteTex, vUV);
    float fade = 1.0 - smoothstep(0.75, 1.0, vNormAge);
    outColor = vec4(tex.rgb * vColor.rgb, tex.a * vColor.a * fade);
    if (outColor.a < 0.002) discard;
}
