#pragma once

#include <string>
#include <vector>

#include "Luma/ProMesh/EditableMesh.h"
#include "Luma/ProMesh/Operations.h"
#include "Luma/ProMesh/Primitives.h"
#include "PanelContext.h"

namespace Luma::Editor::Panels {

// ProMesh mode panel, laid out like Unreal's Modeling Mode:
//
//   [ Object | Vertex | Edge | Face ]   selection mode (always visible)
//   [ Select All ]      [ Clear ]
//   ┌──────┬──────────────────────────┐
//   │ rail │  labelled tool grid       │  rail = vertical category buttons
//   │ ▓Crea│  [icon Extrude][icon Inset]  (Create / XForm / Model / Mesh /
//   │  XFrm│  [icon Duplic][icon Delete]   Normals / UVs / Materials / Details)
//   │ ▸Modl│  ───────────────────────  │
//   │  Mesh│  Active: Extrude           │  active tool's parameters + Apply
//   │  ... │  Distance  [ 0.25 m ]     │
//   └──────┴──────────────────────────┘
//
// Each rail category shows its own content: a labelled tool grid (XForm, Model,
// Mesh, Normals, UVs) with the active tool's parameters below, or a dedicated
// form (Create primitives, Materials slots, Details statistics).
//
// The panel owns tool state only. EditorScreen reads it (and consumes the
// one-shot requests) after Draw, applies the operation with validation and
// records exactly one undo step.

// Left-rail categories, Unreal Modeling-Mode style.
enum class ProMeshCategory {
    Create,
    XForm,
    Model,
    Mesh,
    Normals,
    UVs,
    Materials,
    Details
};

enum class ProMeshTool {
    Select,
    Move,
    Rotate,
    Scale,
    Extrude,
    Inset,
    Bevel,
    Duplicate,
    DeleteFaces,
    Weld,
    Subdivide,
    Triangulate,
    FillHoles,
    FlipNormals,
    Recalculate,
    Cleanup,
    BoxUV,
    TransformUV,
    Smooth,
    Flat,
    LoopCut,
    Bridge,
    Mirror,
    Array,
    Solidify,
    Boolean
};

// Selection-set operations raised by the panel or the viewport context menu.
enum class ProMeshSelectOp { None, Grow, Shrink, Linked, Inner, LoopX, LoopY, LoopZ };

// Live numbers the panel shows (filled by EditorScreen before Draw).
struct ProMeshPanelStats {
    bool hasTarget = false;
    u32 vertices = 0;
    u32 edges = 0;
    u32 faces = 0;
    u32 triangles = 0;
    u32 selVertices = 0;
    u32 selEdges = 0;
    u32 selFaces = 0;
    std::vector<std::string> materials;
};

class ProMeshPanel {
public:
    void Draw(Slate::Context& ui, const Slate::Rect& body, PanelContext& ctx);

    ProMeshCategory Category() const { return m_category; }
    ProMeshTool Tool() const { return m_tool; }
    // True only after the user explicitly clicks a tool. Switching categories no
    // longer auto-selects a tool, so nothing is active (or highlighted) until a
    // deliberate click.
    bool ToolActive() const { return m_toolActive; }
    ProMesh::SelectionMode SelectionMode() const { return m_selMode; }

    void SetStats(const ProMeshPanelStats& stats);

    // Tool parameters.
    f32 ExtrudeDistance() const { return m_extrude; }
    f32 InsetAmount() const { return m_inset; }
    f32 BevelAmount() const { return m_bevel; }
    u32 BevelSegments() const { return m_bevelSegments; }
    f32 WeldDistance() const { return m_weld; }
    f32 UVScale() const { return m_uvScale; }
    f32 UVRotation() const { return m_uvRot; }
    f32 UVOffsetX() const { return m_uvOffX; }
    f32 UVOffsetY() const { return m_uvOffY; }
    // Loop cut.
    u32 LoopCuts() const { return m_loopCuts; }
    f32 LoopPosition() const { return m_loopPos; }
    // Mirror / Array / Solidify / Boolean modifiers.
    int MirrorAxis() const { return m_mirrorAxis; }
    bool MirrorWeld() const { return m_mirrorWeld; }
    u32 ArrayCount() const { return m_arrayCount; }
    int ArrayAxis() const { return m_arrayAxis; }
    f32 ArraySpacing() const { return m_arraySpacing; }
    f32 SolidifyThickness() const { return m_solidify; }
    int BooleanOpSel() const { return m_boolOp; }

    // Create. Clicking a primitive in the grid arms interactive placement for
    // that kind; EditorScreen then drops it where the user clicks in the
    // viewport (Unreal Modeling-Mode style), instead of building immediately.
    ProMesh::PrimitiveKind PrimitiveKindSel() const { return m_primitive; }
    const ProMesh::PrimitiveParams& PrimitiveSettings() const { return m_params; }
    bool ConsumeArmPlacement() { return Consume(m_armPlace); }
    // EditorScreen reports whether a placement is currently armed, so the grid
    // can highlight the active primitive.
    void SetPlacingActive(bool active) { m_placingActive = active; }

    // Interactive tool modes (Extrude, ...). Clicking such a tool enters its
    // mode: EditorScreen shows a viewport confirm bar (Done / Cancel) instead of
    // an inline "Apply" button. The panel reports the click; EditorScreen decides
    // which tools are mode-driven and reflects the active mode back for the hint.
    bool ConsumeEnterToolMode(ProMeshTool& out) {
        if (!m_enterTool) return false;
        out = m_enterToolWhich;
        m_enterTool = false;
        return true;
    }
    void SetToolModeActive(bool active) { m_toolModeActive = active; }
    void SetSelectionMode(ProMesh::SelectionMode mode) { m_selMode = mode; }

    // Parametric primitive editing. EditorScreen pushes the selected primitive's
    // kind + live parameters each frame (stamp = entity id, so switching targets
    // re-syncs the edit buffer without clobbering an in-progress edit). The panel
    // raises an edit when the user changes a shape property; EditorScreen rebuilds
    // the mesh (one undo step) and feeds the derived values back next frame.
    void SetParametricTarget(bool has, ProMesh::PrimitiveKind kind,
                             const ProMesh::PrimitiveParams& params, u64 stamp);
    bool ConsumeParametricEdit(ProMesh::PrimitiveParams& out) {
        if (!m_paramDirty) return false;
        out = m_paramEdit;
        m_paramDirty = false;
        return true;
    }

    // One-shot operations raised by buttons this frame.
    bool ConsumeApplyTool() { return Consume(m_applyTool); }
    bool ConsumeSelectAll() { return Consume(m_selectAll); }
    bool ConsumeClearSelection() { return Consume(m_clearSelection); }
    // Selection-set op raised this frame (grow/shrink/linked/inner/loop), or None.
    ProMeshSelectOp ConsumeSelectOp() {
        const ProMeshSelectOp op = m_selectOp;
        m_selectOp = ProMeshSelectOp::None;
        return op;
    }
    void RaiseSelectOp(ProMeshSelectOp op) { m_selectOp = op; }
    bool ConsumeConvertToStaticMesh() { return Consume(m_convert); }
    bool ConsumeAddMaterialSlot() { return Consume(m_addMaterial); }
    bool ConsumeRemoveMaterialSlot(int& slot) {
        slot = m_removeMaterial;
        m_removeMaterial = -1;
        return slot >= 0;
    }
    bool ConsumeAssignMaterialSlot(int& slot) {
        slot = m_assignMaterial;
        m_assignMaterial = -1;
        return slot >= 0;
    }
    bool ConsumeSetMaterialPath(int& slot, std::string& path) {
        slot = m_setMaterial;
        path = m_setMaterialPath;
        m_setMaterial = -1;
        return slot >= 0;
    }

private:
    static bool Consume(bool& flag) {
        const bool v = flag;
        flag = false;
        return v;
    }

    void DrawSelectionStrip(Slate::Context& ui, const Slate::Rect& body, f32& y);
    void DrawRail(Slate::Context& ui, const Slate::Rect& rail);
    bool Section(Slate::Context& ui, const Slate::Rect& body, f32& y, const char* id,
                 const char* title, bool& open);
    // A labelled icon+text tool button in the content grid. Sets m_tool on click.
    bool ToolButton(Slate::Context& ui, const Slate::Rect& r, ProMeshTool tool);
    // Lays out the current category's tools as a two-column grid.
    void DrawToolGrid(Slate::Context& ui, const Slate::Rect& body, f32& y,
                      const ProMeshTool* tools, int count);
    // Parameters + Apply for the active tool (when it belongs to this category).
    void DrawActiveToolParams(Slate::Context& ui, const Slate::Rect& body, f32& y);
    // Per-kind shape properties for the selected parametric primitive. Returns
    // true if nothing was drawn (no parametric target).
    void DrawParametricProps(Slate::Context& ui, const Slate::Rect& body, f32& y);

    void DrawCreate(Slate::Context& ui, const Slate::Rect& body, f32& y);
    void DrawModel(Slate::Context& ui, const Slate::Rect& body, f32& y);
    void DrawMesh(Slate::Context& ui, const Slate::Rect& body, f32& y);
    void DrawXForm(Slate::Context& ui, const Slate::Rect& body, f32& y);
    void DrawNormals(Slate::Context& ui, const Slate::Rect& body, f32& y);
    void DrawUVs(Slate::Context& ui, const Slate::Rect& body, f32& y);
    void DrawDetails(Slate::Context& ui, const Slate::Rect& body, f32& y);
    void DrawMaterials(Slate::Context& ui, const Slate::Rect& body, f32& y);

    ProMeshCategory m_category = ProMeshCategory::Create;
    ProMeshTool m_tool = ProMeshTool::Select;
    bool m_toolActive = false;  // a tool is chosen only by explicit click
    ProMesh::SelectionMode m_selMode = ProMesh::SelectionMode::Face;
    bool m_enterTool = false;  // a tool button was clicked this frame
    ProMeshTool m_enterToolWhich = ProMeshTool::Select;
    bool m_toolModeActive = false;  // EditorScreen is in this tool's confirm mode
    ProMeshPanelStats m_stats;

    ProMesh::PrimitiveKind m_primitive = ProMesh::PrimitiveKind::Box;
    ProMesh::PrimitiveParams m_params = ProMesh::DefaultPrimitiveParams(ProMesh::PrimitiveKind::Box);

    f32 m_extrude = 0.25f;
    f32 m_inset = 0.1f;
    f32 m_bevel = 0.1f;
    u32 m_bevelSegments = 1;
    f32 m_weld = 0.001f;
    f32 m_uvScale = 1.0f;
    f32 m_uvRot = 0.0f;
    f32 m_uvOffX = 0.0f;
    f32 m_uvOffY = 0.0f;
    u32 m_loopCuts = 1;
    f32 m_loopPos = 0.5f;
    int m_mirrorAxis = 0;      // 0=X, 1=Y, 2=Z
    bool m_mirrorWeld = true;
    u32 m_arrayCount = 3;
    int m_arrayAxis = 0;
    f32 m_arraySpacing = 1.0f;
    f32 m_solidify = 0.1f;
    int m_boolOp = 0;          // 0=Union, 1=Difference, 2=Intersect

    // Material slot paths mirrored from the mesh for inline editing.
    std::vector<std::string> m_materialEdits;
    u64 m_materialStamp = 0;

    bool m_armPlace = false;      // a primitive cell was clicked this frame
    bool m_placingActive = false;  // EditorScreen: a placement is armed
    bool m_applyTool = false;
    bool m_selectAll = false;
    bool m_clearSelection = false;
    ProMeshSelectOp m_selectOp = ProMeshSelectOp::None;
    bool m_convert = false;
    bool m_addMaterial = false;
    int m_removeMaterial = -1;
    int m_assignMaterial = -1;
    int m_setMaterial = -1;
    std::string m_setMaterialPath;

    // Parametric primitive edit buffer (fed by EditorScreen each frame).
    bool m_hasParametric = false;
    ProMesh::PrimitiveKind m_paramKind = ProMesh::PrimitiveKind::Empty;
    ProMesh::PrimitiveParams m_paramEdit{};
    u64 m_paramStamp = 0;      // identity of the synced target
    bool m_paramDirty = false;  // a property changed this frame

    bool m_openDimensions = true, m_openStats = true, m_openMaterials = true;
    bool m_openPrimProps = true;
    f32 m_scroll = 0.0f;
};

}  // namespace Luma::Editor::Panels
