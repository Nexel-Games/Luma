#pragma once

#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "Luma/Math/Math.h"
#include "Luma/RHI/Renderer.h"
#include "Luma/RHI/SceneRenderer.h"
#include "Luma/Scene/Scene.h"
#include "Luma/Terrain/TerrainBrush.h"
#include "Luma/Terrain/TerrainData.h"
#include "Luma/Terrain/TerrainStreaming.h"

// Runtime side of the scene's landscape (Unreal: ALandscape + its
// ALandscapeStreamingProxy actors as World Partition streams them).
//
//  * Decodes the LandscapeComponent's level-embedded heightmap into a
//    Luma::Terrain::TerrainData and keeps it in sync both ways (sculpting edits
//    the TerrainData and re-encodes the component; undo / load / Inspector
//    edits re-decode it).
//  * World Partition: components are grouped into streaming proxies of
//    gridSize x gridSize components. Each frame the proxies within
//    streamingDistance of the viewer are resident; their components get a mesh
//    at a distance-based LOD (with a skirt that hides cracks between different
//    LODs). Everything else is released.
//  * Sculpting: rays hit the real height field (not a flat plane), brushes run
//    through Luma::Terrain::ApplySculpt, and only the components a dab touched
//    are rebuilt.

namespace Luma::Editor {

enum class LandscapeSculptTool { Sculpt, Erase, Smooth, Flatten, Ramp, Erosion, Noise };

struct LandscapeBrushSettings {
    LandscapeSculptTool tool = LandscapeSculptTool::Sculpt;
    f32 radius = 16.0f;    // metres
    f32 falloff = 0.5f;    // 0 hard .. 1 fully feathered
    Terrain::BrushFalloffType falloffType = Terrain::BrushFalloffType::Smooth;
    f32 strength = 0.3f;   // 0..1 (Unreal Tool Strength)
    f32 erosionTalusDeg = 35.0f;
};

struct LandscapeStats {
    u32 proxiesTotal = 0;
    u32 proxiesResident = 0;
    u32 componentsTotal = 0;
    u32 componentsResident = 0;
    u32 verticesX = 0, verticesY = 0;
};

class LandscapeSystem {
public:
    // A new landscape: flat heightmap (height 0) encoded into `ls`.
    static void InitializeFlat(LandscapeComponent& ls);

    // Per frame, before instances are built. `viewer` is the world position the
    // streaming centres on (the editor camera, or the player camera in Play).
    void Update(Scene& scene, SceneRenderer* renderer, const Math::Vec3& viewer);
    // One instance per resident component, drawn with `material`.
    void AppendInstances(const Scene& scene, Entity selected, MaterialHandle material,
                         std::vector<SceneInstance>& out) const;

    // World-space hit of a ray on the landscape height field.
    bool Raycast(const Scene& scene, const Math::Vec3& origin, const Math::Vec3& direction,
                 Math::Vec3& worldHit) const;
    // One frame of a brush stroke along the ray. `dt` scales the rate so a held
    // brush works at the same speed at any frame rate. Returns true if it edited.
    bool Stroke(Scene& scene, const Math::Vec3& origin, const Math::Vec3& direction,
                const LandscapeBrushSettings& brush, bool invert, f32 dt);
    void EndStroke(Scene& scene);
    bool Stroking() const { return m_stroking; }

    // Undo/redo support: overwrite a rectangle of raw heights (row-major, size
    // w*h) in landscape `e`, then re-encode and rebuild the touched components.
    // `x0,y0` is the top-left vertex. No-op if the rectangle is out of range.
    void ApplyHeightPatch(Scene& scene, Entity e, u32 x0, u32 y0, u32 w, u32 h, const std::vector<u16>& raw);

    // Ramp tool: two clicked points, then Apply builds a ramp of brush width.
    bool HasRampStart() const { return m_rampPoints >= 1; }
    bool HasRampEnd() const { return m_rampPoints >= 2; }
    void ResetRamp() { m_rampPoints = 0; }
    bool ApplyRamp(Scene& scene, const LandscapeBrushSettings& brush);

    // Partition selection (Manage > Select): the streaming proxy (World
    // Partition cell) under a world point. `additive` toggles it in the
    // selection; otherwise it becomes the only selected cell. Returns false if
    // the point is off the landscape.
    bool SelectProxyAt(const Scene& scene, const Math::Vec3& worldHit, bool additive);
    void ClearProxySelection() { m_selectedProxies.clear(); }
    // Selected cells as (proxyX, proxyY), sorted.
    const std::set<std::pair<u32, u32>>& SelectedProxies() const { return m_selectedProxies; }
    // Whether any component of the proxy is resident right now.
    bool ProxyResident(u32 px, u32 py) const;

    // Overlays (depth-tested debug lines): the brush ring on the surface under
    // the pointer, the ramp segment, component / proxy borders, and in
    // `selectMode` the hovered and selected partition cells instead of the brush.
    void SetHover(bool valid, const Math::Vec3& worldHit) { m_hoverValid = valid; m_hover = worldHit; }
    void DrawOverlays(const Scene& scene, const LandscapeBrushSettings& brush, bool showComponents,
                      bool showProxies, bool selectMode = false) const;

    const LandscapeStats& Stats() const { return m_stats; }
    const Terrain::TerrainData* Terrain() const { return m_terrain.Valid() ? &m_terrain : nullptr; }

    // Releases every uploaded mesh (scene switch / shutdown).
    void Clear(SceneRenderer* renderer);

private:
    struct ComponentMesh {
        MeshHandle handle = kInvalidHandle;
        u32 lod = 0;
        u64 revision = 0;  // m_componentRevision at build time
    };

    Entity FindLandscape(const Scene& scene) const;
    // Re-decodes the TerrainData when the component's layout or height data
    // changed outside a stroke. Returns false if the component is invalid.
    bool SyncTerrain(LandscapeComponent& ls);
    void Encode(LandscapeComponent& ls);
    void MarkDirty(const Math::Vec2& localCentre, f32 radius);
    Math::Mat4 LandscapeMatrix(const Scene& scene, Entity e) const;
    static u64 LayoutKey(const LandscapeComponent& ls);

    Entity m_entity = kNullEntity;
    Terrain::TerrainData m_terrain;
    u64 m_layoutKey = 0;
    u64 m_syncedRevision = 0;  // LandscapeComponent::revision the TerrainData reflects
    std::vector<u64> m_componentRevision;           // per component, bumped by edits
    std::unordered_map<u32, ComponentMesh> m_meshes;  // by component index
    std::vector<Terrain::CellState> m_resident;
    LandscapeStats m_stats;
    bool m_stroking = false;
    bool m_dirtyEncode = false;
    f32 m_flattenHeight = 0.0f;  // captured at stroke start
    u64 m_meshSerial = 0;
    Math::Vec3 m_rampWorld[2]{};
    int m_rampPoints = 0;
    bool m_hoverValid = false;
    Math::Vec3 m_hover{};
    std::set<std::pair<u32, u32>> m_selectedProxies;
    // Proxy containing a landscape-local XZ point; false when outside.
    bool ProxyAtLocal(f32 x, f32 z, u32 gridSize, u32& px, u32& py) const;
};

}  // namespace Luma::Editor
