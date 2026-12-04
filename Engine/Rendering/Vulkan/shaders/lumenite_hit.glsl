struct RayVertex {
    vec3 position;
    vec3 normal;
    vec4 tangent;
    vec2 uv;
};
layout(buffer_reference, scalar, buffer_reference_align = 4) readonly buffer RayVertices {
    RayVertex data[];
};
layout(buffer_reference, scalar, buffer_reference_align = 4) readonly buffer RayIndices {
    uint data[];
};
struct RayGeometry {
    uint64_t vertices;
    uint64_t indices;
    uint sectionEnds[16];
    vec4 colors[16];
};
layout(set = LUMA_HIT_SET, binding = 3, scalar) readonly buffer RayGeometryBuffer {
    RayGeometry geometry[];
};
void readHit(uint instanceIndex, uint primitiveIndex, mat4x3 objectToWorld, vec3 direction, out vec3 normal, out vec3 albedo) {
    RayGeometry hit = geometry[instanceIndex];
    RayIndices indices = RayIndices(hit.indices);
    RayVertices vertices = RayVertices(hit.vertices);
    uint base = primitiveIndex * 3u;
    vec3 a = objectToWorld * vec4(vertices.data[indices.data[base]].position, 1.0);
    vec3 b = objectToWorld * vec4(vertices.data[indices.data[base + 1u]].position, 1.0);
    vec3 c = objectToWorld * vec4(vertices.data[indices.data[base + 2u]].position, 1.0);
    vec3 area = cross(b - a, c - a);
    float area2 = dot(area, area);
    normal = area2 > 1e-18 ? area * inversesqrt(area2) : -direction;
    if (dot(normal, direction) > 0.0) normal = -normal;
    uint section = 0u;
    while (section < 15u && base >= hit.sectionEnds[section]) ++section;
    albedo = clamp(hit.colors[section].rgb, vec3(0.0), vec3(1.0));
}
