#pragma once

#include <vector>

#include "Luma/Core/Types.h"
#include "Luma/Math/Math.h"
#include "Luma/Terrain/TerrainTypes.h"

namespace Luma::Terrain {

// The authoritative, renderer-agnostic terrain source: a tiled height field plus
// per-layer paint weights. Sculpt/paint tools mutate this; the render path builds
// LOD meshes and the shader reads the blended weights. Heights are u16-quantized
// and sampled bilinearly; weights are u8 per layer and normalized to sum to 255.
//
// Local space is centered on the actor: x in [-ExtentX/2, +ExtentX/2], z likewise,
// y = world height. Vertex (vx, vy) sits at the grid, row-major (vy * VertsX + vx).
class TerrainData {
public:
    TerrainData() = default;
    explicit TerrainData(const TerrainConfig& config) { Create(config); }

    // Allocates a flat landscape of `config` shape with a single "Base" layer at
    // full weight. Clears any previous content.
    void Create(const TerrainConfig& config);

    bool Valid() const { return !m_heights.empty(); }
    const TerrainConfig& Config() const { return m_config; }
    u32 VertsX() const { return m_config.VertsX(); }
    u32 VertsY() const { return m_config.VertsY(); }
    u64 Revision() const { return m_revision; }
    void BumpRevision() { ++m_revision; }

    // --- Height access (grid space) ---------------------------------------
    u16 RawHeight(u32 vx, u32 vy) const { return m_heights[Index(vx, vy)]; }
    void SetRawHeight(u32 vx, u32 vy, u16 raw) { m_heights[Index(vx, vy)] = raw; }

    // Normalized height in [-1, 1] and world-space height (normalized * heightScale).
    f32 NormalizedHeight(u32 vx, u32 vy) const {
        return (static_cast<f32>(RawHeight(vx, vy)) - static_cast<f32>(kHeightMidpoint)) /
               static_cast<f32>(kHeightMidpoint);
    }
    f32 WorldHeight(u32 vx, u32 vy) const {
        return NormalizedHeight(vx, vy) * m_config.heightScale;
    }
    void SetWorldHeight(u32 vx, u32 vy, f32 world);

    // Bilinear world height at a local (centered) XZ position. Positions outside
    // the landscape clamp to the edge.
    f32 SampleWorldHeight(f32 localX, f32 localZ) const;

    // First intersection of a ray (terrain-local space) with the height field
    // within `maxDistance`; `hit` receives the local-space point.
    bool Raycast(const Math::Vec3& origin, const Math::Vec3& direction, f32 maxDistance,
                 Math::Vec3& hit) const;

    // Geometric normal at a vertex from neighbouring heights (central difference).
    Math::Vec3 NormalAt(u32 vx, u32 vy) const;
    // Slope in degrees from flat (0 = level, 90 = vertical) at a vertex.
    f32 SlopeDegrees(u32 vx, u32 vy) const;

    // Local-space XZ position of a vertex (y filled with its world height).
    Math::Vec3 VertexPosition(u32 vx, u32 vy) const;

    // --- Layers & weights --------------------------------------------------
    const std::vector<TerrainLayer>& Layers() const { return m_layers; }
    std::vector<TerrainLayer>& Layers() { return m_layers; }
    usize LayerCount() const { return m_layers.size(); }
    // Appends a layer (with a zeroed weightmap) and returns its index.
    usize AddLayer(const TerrainLayer& layer);

    u8 Weight(usize layer, u32 vx, u32 vy) const { return m_weights[layer][Index(vx, vy)]; }
    void SetWeight(usize layer, u32 vx, u32 vy, u8 w) { m_weights[layer][Index(vx, vy)] = w; }
    const std::vector<u8>& Weightmap(usize layer) const { return m_weights[layer]; }

    // --- Bulk access (serialization) --------------------------------------
    const std::vector<u16>& Heights() const { return m_heights; }
    const std::vector<std::vector<u8>>& Weights() const { return m_weights; }
    // Replaces all content from deserialized buffers. Validates that the buffer
    // sizes agree with `cfg`; returns false and changes nothing on mismatch.
    bool Adopt(const TerrainConfig& cfg, std::vector<u16> heights,
               std::vector<TerrainLayer> layers, std::vector<std::vector<u8>> weights);

    // Evaluates a layer's automatic weight [0,1] at a vertex from its height/slope
    // rule (plus its baseWeight). This is the "scope by height, phase in/out" blend.
    f32 EvaluateAutoWeight(usize layer, u32 vx, u32 vy) const;

    // Fills every layer's weightmap from its auto rule, then normalizes the layers
    // so their weights sum to 255 at each vertex (255 -> layer 0 where all are zero).
    void BakeAutoLayers();

    // Normalizes all layer weights at each vertex to sum to 255 (preserves ratios).
    void NormalizeWeights();

private:
    usize Index(u32 vx, u32 vy) const {
        return static_cast<usize>(vy) * m_config.VertsX() + vx;
    }

    TerrainConfig m_config{};
    std::vector<u16> m_heights;               // VertsX*VertsY, row-major
    std::vector<TerrainLayer> m_layers;
    std::vector<std::vector<u8>> m_weights;    // [layer][VertsX*VertsY]
    u64 m_revision = 1;
};

}  // namespace Luma::Terrain
