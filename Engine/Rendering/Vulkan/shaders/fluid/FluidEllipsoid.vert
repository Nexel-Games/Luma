#version 450

// Ellipsoid splatting for the screen-space fluid depth (see FluidAnisotropy.comp
// and FluidEllipsoidDepth.frag): one camera-facing quad per particle that
// bounds its anisotropic ellipsoid; the fragment shader ray-casts the ellipsoid.

layout(std430, set = 0, binding = 1) readonly buffer AliveBuffer { uint aliveIndices[]; };
layout(std430, set = 0, binding = 6) readonly buffer Anisotropy { vec4 aniso[]; };

layout(push_constant) uniform EllipsoidViewParams {
    mat4 viewProj;
    vec4 camRight;
    vec4 camUp;
    vec4 camPos;  // xyz camera world position
} viewParams;

layout(location = 0) out vec3 vWorldPos;
layout(location = 1) flat out vec3 vCentre;
layout(location = 2) flat out vec3 vInvAxis0;  // axis / half-length: world -> unit sphere
layout(location = 3) flat out vec3 vInvAxis1;
layout(location = 4) flat out vec3 vInvAxis2;

const vec2 kQuadOffsets[6] = vec2[](
    vec2(-1.0, -1.0), vec2(1.0, -1.0), vec2(1.0, 1.0),
    vec2(-1.0, -1.0), vec2(1.0, 1.0), vec2(-1.0, 1.0)
);

void main() {
    uint o = aliveIndices[gl_InstanceIndex] * 4u;
    vec4 centre = aniso[o];
    vec4 a0 = aniso[o + 1u], a1 = aniso[o + 2u], a2 = aniso[o + 3u];
    // The bounding sphere of the ellipsoid (radius = longest half-axis) projects
    // slightly larger than its radius under perspective: pad the quad.
    float extent = max(a0.w, max(a1.w, a2.w)) * 1.15;
    // Airborne spray (few neighbours, high foam potential) is not part of the
    // liquid surface: FluidFoam draws it as white spray instead of a droplet.
    float neighbours = floor(centre.w);
    if (neighbours < 4.0 && centre.w - neighbours > 0.3) extent = 0.0;
    vec2 corner = kQuadOffsets[gl_VertexIndex % 6];
    vec3 world = centre.xyz + (viewParams.camRight.xyz * corner.x +
                               viewParams.camUp.xyz * corner.y) * extent;
    gl_Position = viewParams.viewProj * vec4(world, 1.0);
    vWorldPos = world;
    vCentre = centre.xyz;
    vInvAxis0 = a0.xyz / max(a0.w, 1e-6);
    vInvAxis1 = a1.xyz / max(a1.w, 1e-6);
    vInvAxis2 = a2.xyz / max(a2.w, 1e-6);
}
