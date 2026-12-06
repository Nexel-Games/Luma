#version 450

// Screen-space fluid depth from anisotropic particles: ray-casts the particle
// ellipsoid in its parameter space (Xu et al. 2022, "Anisotropic screen space
// rendering for particle-based fluid simulation") and writes the eye depth of
// the front hit. Kept with a MIN blend in an R32F target cleared to 1e6
// (= no fluid); FluidDepthSmooth.comp filters it afterwards.

layout(push_constant) uniform EllipsoidViewParams {
    mat4 viewProj;
    vec4 camRight;
    vec4 camUp;
    vec4 camPos;
} viewParams;

layout(location = 0) in vec3 vWorldPos;
layout(location = 1) flat in vec3 vCentre;
layout(location = 2) flat in vec3 vInvAxis0;
layout(location = 3) flat in vec3 vInvAxis1;
layout(location = 4) flat in vec3 vInvAxis2;
layout(location = 0) out float outDepth;

void main() {
    vec3 ro = viewParams.camPos.xyz;
    vec3 rd = normalize(vWorldPos - ro);
    // World -> unit-sphere space: rows are axis / half-length.
    mat3 toUnit = transpose(mat3(vInvAxis0, vInvAxis1, vInvAxis2));
    vec3 o = toUnit * (ro - vCentre);
    vec3 d = toUnit * rd;
    float a = dot(d, d), b = dot(o, d), c = dot(o, o) - 1.0;
    float disc = b * b - a * c;
    if (disc < 0.0) discard;
    float t = (-b - sqrt(disc)) / a;
    if (t <= 0.0) discard;  // camera inside the ellipsoid
    vec3 hit = ro + rd * t;
    // Eye depth along the view direction (view -Z = camUp x camRight).
    vec3 forward = cross(viewParams.camUp.xyz, viewParams.camRight.xyz);
    outDepth = dot(hit - ro, forward);
}
