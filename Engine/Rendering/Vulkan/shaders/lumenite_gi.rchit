#version 460
#extension GL_EXT_ray_tracing : require
#extension GL_EXT_scalar_block_layout : require
#extension GL_EXT_buffer_reference2 : require
#extension GL_EXT_shader_explicit_arithmetic_types_int64 : require
#define LUMA_HIT_SET 0
#include "lumenite_hit.glsl"
layout(set = 0, binding = 2, scalar) uniform LumeniteConstants {
    vec4 originAndMaxDistance;
    uvec4 probeCountsAndFrame;
    vec4 spacingAndSky;
    vec4 sunDirectionAndIntensity;
    vec4 sunColor;
} constants;
struct Hit { vec3 albedo; float distance; vec3 normal; };
layout(location = 0) rayPayloadInEXT Hit payload;
hitAttributeEXT vec2 barycentrics;
void main() {
    vec3 normal, albedo;
    readHit(gl_InstanceCustomIndexEXT,gl_PrimitiveID,gl_ObjectToWorldEXT,gl_WorldRayDirectionEXT,normal,albedo);
    payload.albedo = albedo;
    payload.normal = normal;
    payload.distance = gl_HitKindEXT == gl_HitKindBackFacingTriangleEXT ? -0.2*gl_HitTEXT : gl_HitTEXT;
}
