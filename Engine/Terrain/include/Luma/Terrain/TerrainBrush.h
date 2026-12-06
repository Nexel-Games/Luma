#pragma once

#include "Luma/Core/Types.h"
#include "Luma/Math/Math.h"
#include "Luma/Terrain/TerrainData.h"

// Terrain sculpt/paint operations — the math behind the editor's Landscape tools
// (Sculpt/Erase, Smooth, Flatten, Noise, Ramp; layer Paint). Each applies one
// brush dab to a TerrainData in terrain-local space and bumps its revision. These
// are deterministic and renderer-free so they can be unit-tested and replayed.

namespace Luma::Terrain {

enum class SculptMode {
    Raise,    // add `amount` world units (Erase = negative amount)
    Smooth,   // blend toward the neighbourhood average by `rate`
    Flatten,  // blend toward `flattenHeight` by `rate`
    Noise,    // add deterministic value-noise of peak `amount`
    Ramp,     // blend toward the plane between `rampStart`/`rampEnd` by `rate`
    Erosion,  // thermal erosion: slopes steeper than `erosionTalusDeg` slump by `rate`
};

// Shape of the fade across the falloff band (Unreal's Brush Falloff types):
// Smooth = S-curve, Linear = straight, Spherical = dome (stays strong, drops
// at the edge), Tip = cusp (drops fast, long thin tail).
enum class BrushFalloffType { Smooth, Linear, Spherical, Tip };

struct SculptBrush {
    Math::Vec2 centre{0.0f, 0.0f};  // terrain-local XZ
    f32 radius = 8.0f;              // world units
    f32 falloff = 0.5f;            // 0 = hard edge, 1 = fully feathered
    BrushFalloffType falloffType = BrushFalloffType::Smooth;
    SculptMode mode = SculptMode::Raise;

    f32 amount = 1.0f;   // world units per dab (Raise/Noise)
    f32 rate = 0.5f;     // 0..1 blend (Smooth/Flatten/Ramp)
    f32 flattenHeight = 0.0f;         // world height target (Flatten)
    Math::Vec3 rampStart{0, 0, 0};    // world-space endpoints (Ramp)
    Math::Vec3 rampEnd{0, 0, 0};
    f32 noiseScale = 0.15f;           // noise frequency (cycles per world unit)
    u32 noiseSeed = 1337;
    f32 erosionTalusDeg = 35.0f;      // slopes steeper than this erode (Erosion)
};

struct PaintBrush {
    Math::Vec2 centre{0.0f, 0.0f};
    f32 radius = 8.0f;
    f32 falloff = 0.5f;
    usize layer = 0;     // layer to paint up (others renormalize down)
    f32 rate = 0.5f;     // 0..1 strength per dab
    bool erase = false;  // paint the layer down instead of up
};

// Normalized brush influence [0,1] for a point at `dist` from the centre of a
// brush of `radius`, feathered by `falloff`. 1 in the core, 0 at/after the edge.
f32 BrushWeight(f32 dist, f32 radius, f32 falloff,
                BrushFalloffType type = BrushFalloffType::Smooth);

// Applies one sculpt dab. Returns the number of vertices touched.
u32 ApplySculpt(TerrainData& terrain, const SculptBrush& brush);

// Applies one paint dab to a layer's weightmap, renormalizing each touched column
// so the layer weights still sum to 255. Returns vertices touched.
u32 ApplyPaint(TerrainData& terrain, const PaintBrush& brush);

}  // namespace Luma::Terrain
