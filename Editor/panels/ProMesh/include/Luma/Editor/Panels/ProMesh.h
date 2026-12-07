#pragma once

#include <string>
#include <vector>

#include "Luma/ProMesh/EditableMesh.h"
#include "Luma/ProMesh/Operations.h"
#include "Luma/ProMesh/Primitives.h"
#include "PanelContext.h"

namespace Luma::Editor::Panels {

// ProMesh mode panel, laid out like Unreal's modelling panel:
//
//   [ Tools | Create | Details | Materials ]   mode tabs
//   [icon][icon][icon]...                       selection / tool palette
//   > Section                                   collapsible property groups
//     Name          | value                     property grid (divider lines)
//
// Tools: Select / Move / Rotate / Scale plus the destructive modelling
// operations (Extrude, Inset, ...). Create: a procedural primitive with its
// dimensions. Details: topology statistics and selection counts. Materials:
// the mesh's material slots, assignable to the current face selection.
//
// The panel owns tool state only. EditorScreen reads it (and consumes the
// one-shot requests) after Draw, applies the operation with validation and
// records exactly one undo step.
enum class ProMeshTab { Tools, Create, Details, Materials };

enum class ProMeshTool {
    Select,
    Move,
    Rotate,
    Scale,
    Extrude,
    Inset,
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
    Smooth,
    Flat
};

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

    ProMeshTab Tab() const { return m_tab; }
    ProMeshTool Tool() const { return m_tool; }
    ProMesh::SelectionMode SelectionMode() const { return m_selMode; }

    void SetStats(const ProMeshPanelStats& stats);

    // Tool parameters.
    f32 ExtrudeDistance() const { return m_extrude; }
    f32 InsetAmount() const { return m_inset; }
    f32 WeldDistance() const { return m_weld; }
    f32 UVScale() const { return m_uvScale; }
    f32 UVRotation() const { return m_uvRot; }

    // Create.
    ProMesh::PrimitiveKind PrimitiveKindSel() const { return m_primitive; }
    const ProMesh::PrimitiveParams& PrimitiveSettings() const { return m_params; }
    bool ConsumeCreatePrimitive() { return Consume(m_create); }

    // One-shot operations raised by buttons this frame.
    bool ConsumeApplyTool() { return Consume(m_applyTool); }
    bool ConsumeSelectAll() { return Consume(m_selectAll); }
    bool ConsumeClearSelection() { return Consume(m_clearSelection); }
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

    void DrawModeTabs(Slate::Context& ui, const Slate::Rect& body, f32& y);
    void DrawSelectionPalette(Slate::Context& ui, const Slate::Rect& body, f32& y);
    bool Section(Slate::Context& ui, const Slate::Rect& body, f32& y, const char* id,
                 const char* title, bool& open);

    void DrawTools(Slate::Context& ui, const Slate::Rect& body, f32& y);
    void DrawCreate(Slate::Context& ui, const Slate::Rect& body, f32& y);
    void DrawDetails(Slate::Context& ui, const Slate::Rect& body, f32& y);
    void DrawMaterials(Slate::Context& ui, const Slate::Rect& body, f32& y);

    ProMeshTab m_tab = ProMeshTab::Tools;
    ProMeshTool m_tool = ProMeshTool::Select;
    ProMesh::SelectionMode m_selMode = ProMesh::SelectionMode::Face;
    ProMeshPanelStats m_stats;

    ProMesh::PrimitiveKind m_primitive = ProMesh::PrimitiveKind::Box;
    ProMesh::PrimitiveParams m_params = ProMesh::DefaultPrimitiveParams(ProMesh::PrimitiveKind::Box);

    f32 m_extrude = 0.25f;
    f32 m_inset = 0.1f;
    f32 m_weld = 0.001f;
    f32 m_uvScale = 1.0f;
    f32 m_uvRot = 0.0f;

    // Material slot paths mirrored from the mesh for inline editing.
    std::vector<std::string> m_materialEdits;
    u64 m_materialStamp = 0;

    bool m_create = false;
    bool m_applyTool = false;
    bool m_selectAll = false;
    bool m_clearSelection = false;
    bool m_convert = false;
    bool m_addMaterial = false;
    int m_removeMaterial = -1;
    int m_assignMaterial = -1;
    int m_setMaterial = -1;
    std::string m_setMaterialPath;

    bool m_openTool = true, m_openSelection = true, m_openPrimitive = true,
         m_openDimensions = true, m_openStats = true, m_openMaterials = true;
    f32 m_scroll = 0.0f;
};

}  // namespace Luma::Editor::Panels
