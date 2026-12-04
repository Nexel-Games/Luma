#pragma once

#include <string>

#include "Luma/Editor/InspectorDrawers.h"
#include "Luma/Material/LandscapeMaterial.h"
#include "PanelContext.h"

namespace Luma::Editor::Panels {

// Landscape mode, laid out like Unreal's Landscape panel:
//
//   [ Manage | Sculpt | Paint ]          mode tabs
//   [icon][icon][icon]...                tool palette of the active mode
//   > Section                            collapsible Details-style categories
//     Name          | value             property grid (divider lines)
//
// Manage: New Landscape (World Partition grid, material, transform, section
// size, component count; the layout is previewed in the viewport before it
// is created) and the current landscape's details / streaming stats.
// Sculpt: Sculpt / Erase / Smooth / Flatten / Ramp / Erosion / Noise with the
// shared brush. Paint: the landscape's auto material layers (height / slope
// rules, tints, textures) and Rebuild.
//
// The panel holds tool state only; EditorScreen reads it (and consumes the
// one-shot requests) after Draw.
enum class LandscapeTab { Manage, Sculpt, Paint };
enum class LandscapeTool { Sculpt, Erase, Smooth, Flatten, Ramp, Erosion, Noise };
enum class LandscapeFalloff { Smooth, Linear, Spherical, Tip };

// Unreal "New Landscape" settings. Sizes are in quads; one quad is
// `quadSize` metres before the actor's scale.
struct NewLandscapeSettings {
    u32 gridSize = 2;            // World Partition: components per streaming proxy (each axis)
    u32 regionSize = 16;         // World Partition: region size in components
    f32 streamingDistance = 1024.0f;
    std::string material;        // virtual path ("" = create the auto material on Create)
    Math::Vec3 location{0.0f, 0.0f, 0.0f};
    Math::Vec3 rotation{0.0f, 0.0f, 0.0f};  // degrees
    Math::Vec3 scale{1.0f, 1.0f, 1.0f};
    u32 sectionSize = 63;        // quads per component (7..255)
    u32 componentsX = 8;
    u32 componentsY = 8;
    f32 quadSize = 1.0f;         // metres
    f32 heightScale = 256.0f;    // metres of the full height range

    u32 VertsX() const { return componentsX * sectionSize + 1; }
    u32 VertsY() const { return componentsY * sectionSize + 1; }
};

struct LandscapeBrushState {
    LandscapeTool tool = LandscapeTool::Sculpt;
    LandscapeFalloff falloffType = LandscapeFalloff::Smooth;
    f32 strength = 0.3f;   // 0..1
    f32 size = 16.0f;      // brush radius, metres
    f32 falloff = 0.5f;    // 0..1
    f32 erosionTalusDeg = 35.0f;
};

// Live numbers the panel shows (filled by EditorScreen before Draw).
struct LandscapePanelStats {
    bool exists = false;
    u32 proxiesTotal = 0, proxiesResident = 0;
    u32 componentsTotal = 0, componentsResident = 0;
    u32 verticesX = 0, verticesY = 0;
    int rampPoints = 0;
    struct Cell {
        u32 x = 0, y = 0;
        bool resident = false;
    };
    std::vector<Cell> selectedCells;  // Manage > Select
};

class LandscapePanel {
public:
    void Draw(Slate::Context& ui, const Slate::Rect& body, PanelContext& ctx);

    LandscapeTab Tab() const { return m_tab; }
    const LandscapeBrushState& Brush() const { return m_brush; }
    NewLandscapeSettings& NewSettings() { return m_new; }
    const NewLandscapeSettings& NewSettings() const { return m_new; }
    bool ShowComponentGrid() const { return m_showComponents; }
    bool ShowProxyGrid() const { return m_showProxies; }
    // Manage tab with the Select tool: viewport clicks pick partition cells.
    bool SelectingCells() const { return m_tab == LandscapeTab::Manage && m_manageSelect; }
    bool ConsumeClearSelection() { return Consume(m_clearSelection); }
    void SetStats(const LandscapePanelStats& s) { m_stats = s; }

    // Auto material editor (Paint tab, and the New Landscape material).
    const Material::LandscapeMaterialSpec& MaterialSpec() const { return m_spec; }
    // One-shot requests raised by buttons this frame.
    bool ConsumeApplyRamp() { return Consume(m_applyRamp); }
    bool ConsumeResetRamp() { return Consume(m_resetRamp); }
    // Save the spec as a material: to `MaterialTarget()` (rebuild in place) or,
    // when it is empty, as a new M_Landscape asset assigned to the target slot.
    bool ConsumeSaveMaterial() { return Consume(m_saveMaterial); }
    // Which material the auto-material editor edits: the landscape's when one
    // exists, else the New Landscape setting.
    std::string MaterialTarget(const PanelContext& ctx) const;
    // The target is an auto landscape material the spec was read from (Save
    // rebuilds it in place); false = Save must create a new one.
    bool SpecReadable() const { return m_specReadable; }
    // EditorScreen saved the spec to `path` (and assigned it).
    void MaterialSaved(const std::string& path);

    // Tint color pickers float over the dock: call after the dock draws.
    void DrawFloatingPickers(Slate::Context& ui);

private:
    static bool Consume(bool& flag) {
        const bool v = flag;
        flag = false;
        return v;
    }

    void DrawModeTabs(Slate::Context& ui, const Slate::Rect& body, f32& y);
    void DrawToolPalette(Slate::Context& ui, const Slate::Rect& body, f32& y, bool haveLandscape);
    // A collapsible category band; returns whether it is open.
    bool Section(Slate::Context& ui, const Slate::Rect& body, f32& y, const char* id, const char* title,
                 bool& open);

    void DrawManage(Slate::Context& ui, const Slate::Rect& body, PanelContext& ctx, f32& y);
    void DrawSculpt(Slate::Context& ui, const Slate::Rect& body, PanelContext& ctx, f32& y);
    void DrawPaint(Slate::Context& ui, const Slate::Rect& body, PanelContext& ctx, f32& y);
    void DrawMaterialSlot(Slate::Context& ui, const Slate::Rect& body, PanelContext& ctx, f32& y,
                          std::string& path, const char* key);
    void DrawAutoMaterial(Slate::Context& ui, const Slate::Rect& body, PanelContext& ctx, f32& y);
    void SyncSpec(PanelContext& ctx);
    void DrawDeleteButton(Slate::Context& ui, PanelContext& ctx, Entity e, f32 x, f32 w, f32& y, const char* key);

    LandscapeTab m_tab = LandscapeTab::Manage;
    LandscapeBrushState m_brush;
    NewLandscapeSettings m_new;
    LandscapePanelStats m_stats;
    bool m_showComponents = false;
    bool m_showProxies = true;

    Material::LandscapeMaterialSpec m_spec;
    bool m_specInitialized = false;
    std::string m_specSource;  // material path m_spec was read from
    u64 m_specVersion = 0;     // MaterialLibrary::GraphVersion when read
    bool m_specDirty = false;  // edited since read / saved
    bool m_specReadable = true;
    bool m_manageSelect = false;  // Manage tab: Select tool (else New)
    InspectorColorPickers m_pickers;

    // Section open state (Unreal remembers each category).
    bool m_openNew = true, m_openWorldPartition = true, m_openMaterial = true, m_openTransform = true,
         m_openLayout = true, m_openDetails = true, m_openStreaming = true, m_openTool = true,
         m_openBrush = true, m_openLayers = true, m_openMapping = true, m_openCells = true;
    bool m_openLayer[4] = {true, true, true, true};

    bool m_applyRamp = false, m_resetRamp = false, m_saveMaterial = false, m_clearSelection = false;
    bool m_confirmDelete = false;  // Delete Landscape asks once more
    f32 m_scroll = 0.0f;
};

}  // namespace Luma::Editor::Panels
