vec2 probeOct(vec3 d) {
    vec2 p = d.xy / max(dot(abs(d), vec3(1)), 1e-8);
    return d.z >= 0.0 ? p : (1.0 - abs(p.yx)) * mix(vec2(-1), vec2(1), greaterThanEqual(p, vec2(0)));
}
vec3 probeUV(ivec3 cell, vec3 direction, ivec3 dims, float tile) {
    vec2 offset = 0.5 + probeOct(direction) * (0.5 - 1.0 / tile);
    return vec3((vec2(cell.xz) + offset) / vec2(dims.xz), cell.y);
}
// Returns diffuse irradiance divided by pi, ready to multiply by diffuse albedo.
vec3 gatherDDGI(vec3 position, vec3 normal, vec3 origin, float spacing, ivec3 dims, bool interpolate) {
    vec3 grid = (position - origin) / spacing;
    if (any(lessThan(grid, vec3(-0.5))) || any(greaterThan(grid, vec3(dims)-0.5))) return vec3(0);
    grid = clamp(grid, vec3(0), vec3(dims-1));
    if (!interpolate) grid = floor(grid + 0.5);
    ivec3 base = ivec3(floor(grid));
    vec3 f = fract(grid), sum = vec3(0);
    float weights = 0.0;
    for (int i = 0; i < 8; ++i) {
        ivec3 corner = ivec3(i & 1, (i>>1)&1, i>>2);
        ivec3 cell = min(base+corner, dims-1);
        if (!interpolate && i != 0) break;
        vec4 state = texelFetch(ddgiData, cell.xzy, 0);
        if (state.w > 0.5) continue;
        vec3 delta = position + normal * min(0.05, 0.02*spacing) - (origin + (vec3(cell)+state.xyz)*spacing);
        float dist = max(length(delta), 1e-5);
        vec2 m = 2.0 * textureLod(ddgiDistance, probeUV(cell, delta/dist, dims, 16.0), 0).rg;
        float variance = abs(m.y - m.x*m.x);
        float excess = max(0.0, dist-m.x);
        float visibility = excess == 0.0 ? 1.0 : variance/max(variance+excess*excess, 1e-7);
        vec3 tri = mix(1.0-f, f, vec3(corner));
        float w = tri.x*tri.y*tri.z * max(0.0001, visibility*visibility*visibility)
                * max(0.05, 0.5 - 0.5*dot(normal, delta/dist));
        vec3 enc = textureLod(ddgiIrradiance, probeUV(cell,normal,dims,8.0), 0).rgb;
        sum += w * pow(max(enc,vec3(0)), vec3(2.5));
        weights += w;
    }
    vec3 root = sum / max(weights, 1e-8);
    return 2.0 * root * root;
}
