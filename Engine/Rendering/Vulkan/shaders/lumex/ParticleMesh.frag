#version 450

layout(location = 0) in vec3 vNormal;
layout(location = 1) in vec2 vUV;
layout(location = 2) in vec4 vColor;

layout(location = 0) out vec4 outColor;

void main() {
    vec3 N = normalize(vNormal);
    float ndotl = max(dot(N, normalize(vec3(0.4, 0.8, 0.4))), 0.25);
    outColor = vec4(vColor.rgb * ndotl, vColor.a);
}
