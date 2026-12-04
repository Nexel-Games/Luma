#version 460
#extension GL_EXT_ray_tracing : require
struct Hit { vec3 albedo; float distance; vec3 normal; };
layout(location=0) rayPayloadInEXT Hit payload;
void main() { payload.distance = 1e27; }
