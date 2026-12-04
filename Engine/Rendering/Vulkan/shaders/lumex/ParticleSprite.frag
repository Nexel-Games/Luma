#version 450

layout(set = 0, binding = 2) uniform sampler2D uSpriteTex;

layout(location = 0) in vec2 vUV;
layout(location = 1) in vec4 vColor;
layout(location = 2) in float vNormAge;
layout(location = 3) in vec4 vEmissive;
layout(location = 4) flat in uint vFluid;

layout(location = 0) out vec4 outColor;

void main() {
    if (vFluid != 0u) {
        vec2 xy = vUV * 2.0 - 1.0;
        float r2 = dot(xy, xy);
        if (r2 >= 1.0) discard;
        vec3 normal = vec3(xy, sqrt(1.0 - r2));
        vec3 lightDir = normalize(vec3(-0.35, 0.7, 0.6));
        float diffuse = max(dot(normal, lightDir), 0.0);
        float highlight = pow(max(dot(reflect(-lightDir, normal), vec3(0.0, 0.0, 1.0)), 0.0), 36.0);
        vec3 rgb = vColor.rgb * (0.42 + 0.58 * diffuse) +
                   vec3(0.6, 0.8, 1.0) * highlight * 0.65;
        float edge = 1.0 - smoothstep(0.72, 0.98, sqrt(r2));
        outColor = vec4(rgb, vColor.a * edge);
        return;
    }
    vec4 tex = texture(uSpriteTex, vUV);
    float fade = 1.0 - smoothstep(0.75, 1.0, vNormAge);
    vec3 rgb = tex.rgb * vColor.rgb + vEmissive.rgb * vEmissive.a * tex.a;
    outColor = vec4(rgb, tex.a * vColor.a * fade);
    if (outColor.a < 0.002) discard;
}
