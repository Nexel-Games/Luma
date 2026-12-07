#version 450
#extension GL_GOOGLE_include_directive : require
#include "ShallowWaterDraw.glsl"

// Shallow-water surface mesh, straight from the simulation state (no vertex
// buffer): one vertex per cell centre, two triangles per quad of four cells,
// drawn with 6 * (nx - 1) * (nz - 1) vertices.
//  - A wet cell sits at its water surface (bed + depth).
//  - A dry cell next to water: where its ground is below the water next to it
//    (downhill, ahead of a running front) the vertex stays on that ground, so
//    the sheet runs down onto it and never hangs in the air. Where its ground
//    is above the water (a bank) the vertex takes the water's surface and
//    moves towards the wet cells to where the bank reaches that surface: the
//    shoreline lies where water meets ground, smooth instead of following the
//    grid's stair steps. Walls (outside the body) end the sheet at the last
//    wet cells. The edge has zero depth (the fragment shader fades it out).
//  - Quads with no water at all collapse (no triangles over dry land).
layout(location = 0) out vec3 vWorldPos;
layout(location = 1) out vec3 vNormal;
layout(location = 2) out vec2 vVelocity;  // depth-averaged flow (m/s, xz)
layout(location = 3) out float vFoam;
layout(location = 4) out float vDepth;    // simulated water depth (m)

const ivec2 kCorner[6] = ivec2[](ivec2(0, 0), ivec2(1, 0), ivec2(1, 1), ivec2(0, 0), ivec2(1, 1), ivec2(0, 1));

bool Wet(int i, int j) { return SwState(j * SwNX() + i).x > kSwWetDraw; }

// Water surface height of cell (i, j) and where its vertex goes (grid
// coordinates); false when no water is near it.
bool Surface(int i, int j, out float y, out vec2 at) {
    int idx = j * SwNX() + i;
    float h = SwState(idx).x;
    at = vec2(i, j);
    if (h > kSwWetDraw) {
        // Surface smoothing (as Unreal's shallow-water "Smoothing Width /
        // Cutoff"): a binomial 3x3 average over the wet neighbours whose
        // surface is close to this one, so the grid does not show as facets;
        // steps larger than the cutoff (falls, drops) stay sharp.
        const float kCutoff = 0.25;
        float y0 = swBed.z[idx] + h;
        float sum = 0.0, wsum = 0.0;
        for (int dj = -1; dj <= 1; ++dj)
            for (int di = -1; di <= 1; ++di) {
                int ni = clamp(i + di, 0, SwNX() - 1), nj = clamp(j + dj, 0, SwNZ() - 1);
                int k = nj * SwNX() + ni;
                float hn = SwState(k).x;
                if (hn <= kSwWetDraw) continue;
                float yn = swBed.z[k] + hn;
                if (abs(yn - y0) > kCutoff) continue;
                float w = (di == 0 ? 2.0 : 1.0) * (dj == 0 ? 2.0 : 1.0);
                sum += yn * w;
                wsum += w;
            }
        y = wsum > 0.0 ? sum / wsum : y0;
        return true;
    }
    float sum = 0.0, bedSum = 0.0, n = 0.0;
    vec2 wetCentre = vec2(0.0);
    for (int dj = -1; dj <= 1; ++dj)
        for (int di = -1; di <= 1; ++di) {
            int ni = i + di, nj = j + dj;
            if ((di == 0 && dj == 0) || ni < 0 || nj < 0 || ni >= SwNX() || nj >= SwNZ()) continue;
            int k = nj * SwNX() + ni;
            float hn = SwState(k).x;
            if (hn > kSwWetDraw) {
                sum += swBed.z[k] + hn;
                bedSum += swBed.z[k];
                wetCentre += vec2(ni, nj);
                n += 1.0;
            }
        }
    if (n == 0.0) {
        y = swBed.z[idx];
        return false;
    }
    y = sum / n;
    wetCentre /= n;
    float bed = swBed.z[idx];
    if (bed <= y) {
        // Lower ground the water has not reached yet: lie on it.
        y = bed;
        return true;
    }
    float wetBed = bedSum / n;
    // A wall (far above the water): stop at the wet cells.
    if (bed > y + 20.0) {
        at = wetCentre;
        return true;
    }
    float t = clamp((y - wetBed) / max(bed - wetBed, 1e-3), 0.0, 1.0);
    at = wetCentre + (vec2(i, j) - wetCentre) * t;
    return true;
}

float SurfaceOr(int i, int j, float fallback) {
    i = clamp(i, 0, SwNX() - 1);
    j = clamp(j, 0, SwNZ() - 1);
    float y;
    vec2 at;
    return Surface(i, j, y, at) ? y : fallback;
}

void main() {
    int quads = SwNX() - 1;
    int q = gl_VertexIndex / 6;
    ivec2 base = ivec2(q % quads, q / quads);
    ivec2 cell = base + kCorner[gl_VertexIndex % 6];
    // No water in the quad: collapse it.
    if (!Wet(base.x, base.y) && !Wet(base.x + 1, base.y) && !Wet(base.x, base.y + 1) && !Wet(base.x + 1, base.y + 1)) {
        gl_Position = vec4(0.0, 0.0, 2.0, 1.0);  // outside the depth range: clipped
        vWorldPos = vec3(0.0);
        vNormal = vec3(0.0, 1.0, 0.0);
        vVelocity = vec2(0.0);
        vFoam = 0.0;
        vDepth = 0.0;
        return;
    }
    int idx = cell.y * SwNX() + cell.x;
    vec4 st = SwState(idx);
    float y;
    vec2 at;
    Surface(cell.x, cell.y, y, at);
    float dx = sw.grid.z;
    vec2 xz = sw.origin.xy + at * dx;
    vWorldPos = vec3(xz.x, y, xz.y);
    float yE = SurfaceOr(cell.x + 1, cell.y, y), yW = SurfaceOr(cell.x - 1, cell.y, y);
    float yN = SurfaceOr(cell.x, cell.y + 1, y), yS = SurfaceOr(cell.x, cell.y - 1, y);
    vNormal = normalize(vec3(-(yE - yW) / (2.0 * dx), 1.0, -(yN - yS) / (2.0 * dx)));
    vVelocity = vec2(SwVel(st.x, st.y), SwVel(st.x, st.z));
    vFoam = st.w;
    vDepth = st.x;
    gl_Position = sw.viewProj * vec4(vWorldPos, 1.0);
}
