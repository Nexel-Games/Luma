#version 450

layout(set = 0, binding = 2) uniform sampler2D uMeshTex;

layout(location = 0) in vec3 vNormal;
layout(location = 1) in vec2 vUV;
layout(location = 2) in vec4 vColor;
layout(location = 3) in vec4 vSun;
layout(location = 4) in vec3 vAmbient;
layout(location = 5) in vec3 vWorldPos;
layout(location = 6) in vec4 vEmissive;
layout(location = 7) in vec4 vMatParams;

layout(location = 0) out vec4 outColor;

void main() {
    vec3 N = normalize(vNormal);
    vec4 tex = texture(uMeshTex, vUV);
    vec3 albedo = vColor.rgb * tex.rgb;
    float receiveLit = vMatParams.z;
    if (receiveLit < 0.5) {
        outColor = vec4(albedo + vEmissive.rgb * vEmissive.a, vColor.a * tex.a);
        return;
    }

    float sunIntensity = vSun.w;
    vec3 L = sunIntensity > 0.0 ? normalize(vSun.xyz) : vec3(0.0, 1.0, 0.0);
    float ndotl = max(dot(N, L), 0.0);
    float wrapDiffuse = max(dot(N, L) * 0.5 + 0.5, 0.0);
    float roughness = clamp(vMatParams.x, 0.05, 1.0);
    float metallic = clamp(vMatParams.y, 0.0, 1.0);

    vec3 diffuse = albedo * (1.0 - metallic * 0.85) * (vAmbient + vec3(1.0, 0.96, 0.9) * (ndotl * sunIntensity * 0.85 + wrapDiffuse * 0.15));
    // Subtle rim/specular highlight for 3D silhouette readability
    vec3 H = normalize(L + vec3(0.0, 0.4, 0.9));
    float specPower = mix(64.0, 4.0, roughness);
    float spec = pow(max(dot(N, H), 0.0), specPower) * mix(0.04, 0.5, metallic) * sunIntensity;
    vec3 specCol = mix(vec3(1.0), albedo, metallic) * spec;

    outColor = vec4(diffuse + specCol + vEmissive.rgb * vEmissive.a, vColor.a * tex.a);
}
