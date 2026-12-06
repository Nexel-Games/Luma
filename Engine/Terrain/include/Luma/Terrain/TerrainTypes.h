#pragma once

#include <string>
#include <vector>

#include "Luma/Core/Types.h"

// Core value types for the Luma terrain system. Mirrors Unreal's Landscape
// Component/Section model (reference only): a landscape is a grid of components,
// each component is sectionSizeQuads x sectionSizeQuads quads. Heights are stored
// quantized to u16 (midpoint 32768) like UE; paint weights are u8 per layer.

namespace Luma::Terrain {

// Neutral (flat) quantized height. Raw 0..65535 maps to normalized -1..+1 about
// this midpoint, then to world units via TerrainConfig::heightScale.
inline constexpr u16 kHeightMidpoint = 32768;

// How a paint layer is automatically weighted from the terrain shape, so a layer
// can be "scoped by height" — phased in within a height band and faded out
// beyond it (the same for slope). Painted weights can override the auto result.
struct LayerAutoRule {
    bool heightEnabled = false;
    f32 minHeight = 0.0f;      // world units; full weight at/above (+blend)
    f32 maxHeight = 0.0f;      // world units; full weight at/below (-blend)
    f32 heightBlend = 4.0f;    // world units of smooth fade at each edge

    bool slopeEnabled = false;
    f32 minSlopeDeg = 0.0f;    // degrees from flat; full weight inside the band
    f32 maxSlopeDeg = 90.0f;
    f32 slopeBlendDeg = 8.0f;  // degrees of smooth fade at each edge
};

// A paintable terrain material layer (UE LandscapeLayerInfo analogue).
struct TerrainLayer {
    std::string name = "Base";
    std::string material;        // virtual asset path of the layer material
    f32 uvScale = 1.0f;          // texture tiling, world units per tile
    f32 baseWeight = 0.0f;       // constant weight added before auto/paint (Base = 1)
    bool visible = true;
    LayerAutoRule autoRule;
};

// Immutable shape of a landscape. Overall vertex resolution per axis is
// numComponents * sectionSizeQuads + 1 (components share edge vertices).
struct TerrainConfig {
    u32 sectionSizeQuads = 63;   // quads per component side (UE "63x63 Quads")
    u32 numComponentsX = 8;
    u32 numComponentsY = 8;
    f32 quadSize = 1.0f;         // world units per quad (before actor scale)
    f32 heightScale = 256.0f;    // world units at normalized height +1

    u32 VertsX() const { return numComponentsX * sectionSizeQuads + 1; }
    u32 VertsY() const { return numComponentsY * sectionSizeQuads + 1; }
    u32 QuadsX() const { return numComponentsX * sectionSizeQuads; }
    u32 QuadsY() const { return numComponentsY * sectionSizeQuads; }
    u32 ComponentCount() const { return numComponentsX * numComponentsY; }
    f32 ExtentX() const { return static_cast<f32>(QuadsX()) * quadSize; }
    f32 ExtentY() const { return static_cast<f32>(QuadsY()) * quadSize; }
};

}  // namespace Luma::Terrain
