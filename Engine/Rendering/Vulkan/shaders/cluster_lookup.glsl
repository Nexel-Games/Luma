#ifndef LUMA_CLUSTER_LOOKUP_GLSL
#define LUMA_CLUSTER_LOOKUP_GLSL

// Clustered lighting consumption (deferred pass only). The froxel grid is built
// and culled by cluster_build.comp / light_cull.comp; here a fragment finds its
// cluster and iterates only the lights that touch it. Bindings are provided by
// the includer (deferred_lighting.frag), so the shared forward LightingUBO is
// untouched. Mirrors Luma::Clustered (host, unit-tested).

#ifndef LUMA_CLUSTER_COUNTS_BINDING
#define LUMA_CLUSTER_COUNTS_BINDING 13
#endif
#ifndef LUMA_CLUSTER_INDEX_BINDING
#define LUMA_CLUSTER_INDEX_BINDING 14
#endif
#ifndef LUMA_CLUSTER_INFO_BINDING
#define LUMA_CLUSTER_INFO_BINDING 15
#endif

layout(std430, set = LUMA_LIGHTING_SET, binding = LUMA_CLUSTER_COUNTS_BINDING)
    readonly buffer LumaClusterCounts { uint count[]; } gClusterCounts;
layout(std430, set = LUMA_LIGHTING_SET, binding = LUMA_CLUSTER_INDEX_BINDING)
    readonly buffer LumaClusterIndices { uint data[]; } gClusterIndices;
layout(std140, set = LUMA_LIGHTING_SET, binding = LUMA_CLUSTER_INFO_BINDING)
    uniform LumaClusterInfo {
        uvec4 dims;    // x,y,z froxel grid, w = maxLightsPerCluster
        vec4 params;   // x = nearZ, y = farZ, z = screenW, w = screenH
    } gClusterInfo;

uint LumaSliceFromViewZ(float z, float nearZ, float farZ, uint slices) {
    z = max(z, nearZ);
    int s = int(floor(log(z / nearZ) / log(farZ / nearZ) * float(slices)));
    return uint(clamp(s, 0, int(slices) - 1));
}

// Linear cluster index for a world-space surface point. `camFwd` must be the
// normalized camera forward; viewZ is the positive depth along it.
uint LumaClusterIndexFor(vec3 worldPos, vec3 camPos, vec3 camFwd) {
    float viewZ = dot(worldPos - camPos, normalize(camFwd));
    uvec3 d = gClusterInfo.dims.xyz;
    uint sx = uint(clamp(gl_FragCoord.x / gClusterInfo.params.z * float(d.x), 0.0, float(d.x - 1u)));
    uint sy = uint(clamp(gl_FragCoord.y / gClusterInfo.params.w * float(d.y), 0.0, float(d.y - 1u)));
    uint sz = LumaSliceFromViewZ(viewZ, gClusterInfo.params.x, gClusterInfo.params.y, d.z);
    return sx + d.x * (sy + d.y * sz);
}

uint LumaClusterLightCount(uint cluster) { return gClusterCounts.count[cluster]; }
uint LumaClusterLightIndex(uint cluster, uint j) {
    return gClusterIndices.data[cluster * gClusterInfo.dims.w + j];
}

#endif  // LUMA_CLUSTER_LOOKUP_GLSL
