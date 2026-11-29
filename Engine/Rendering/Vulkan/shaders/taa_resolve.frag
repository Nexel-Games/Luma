#version 450

// Temporal Anti-Aliasing resolve. Blends the current (jitter-rendered) HDR scene
// with reprojected history, clamped to the local color neighborhood to suppress
// ghosting. Camera-only reprojection: the previous-frame UV is found by
// reconstructing world position from depth and projecting with the previous
// (un-jittered) view-projection. Matches TaaResolve.cpp (ClipHistoryToNeighborhood
// / ResolveTaaColor). Fullscreen triangle vert = deferred_lighting.vert.

layout(binding = 0) uniform sampler2D sceneColor;    // current HDR (jittered)
layout(binding = 1) uniform sampler2D historyColor;  // previous resolved HDR
layout(binding = 2) uniform sampler2D sceneDepth;     // current depth (D32)

layout(binding = 3) uniform TaaParams {
    mat4 invCurViewProj;   // un-jittered: clip -> world
    mat4 prevViewProj;     // un-jittered: world -> prev clip
    vec2 resolution;
    float historyWeight;   // 0..1 (e.g. 0.9)
    float hasHistory;      // 1 = blend history, 0 = output current (first frame/resize)
} pc;

layout(location = 0) in vec2 vUV;
layout(location = 0) out vec4 outColor;

void main() {
    vec3 current = texture(sceneColor, vUV).rgb;

    if (pc.hasHistory < 0.5) {
        outColor = vec4(current, 1.0);
        return;
    }

    // Reconstruct world position from depth, reproject into the previous frame.
    float depth = texture(sceneDepth, vUV).r;
    vec4 clip = vec4(vUV * 2.0 - 1.0, depth, 1.0);
    vec4 world = pc.invCurViewProj * clip;
    world /= world.w;
    vec4 prevClip = pc.prevViewProj * world;
    vec2 prevUV = (prevClip.xy / prevClip.w) * 0.5 + 0.5;

    // Off-screen reprojection (camera cut / disocclusion): reject history.
    if (prevUV.x < 0.0 || prevUV.x > 1.0 || prevUV.y < 0.0 || prevUV.y > 1.0) {
        outColor = vec4(current, 1.0);
        return;
    }

    vec3 history = texture(historyColor, prevUV).rgb;

    // 3x3 neighborhood AABB of the current frame, for anti-ghosting clamp.
    vec2 texel = 1.0 / pc.resolution;
    vec3 lo = current;
    vec3 hi = current;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            if (x == 0 && y == 0) continue;
            vec3 c = texture(sceneColor, vUV + vec2(x, y) * texel).rgb;
            lo = min(lo, c);
            hi = max(hi, c);
        }
    }
    history = clamp(history, lo, hi);

    outColor = vec4(mix(current, history, pc.historyWeight), 1.0);
}
