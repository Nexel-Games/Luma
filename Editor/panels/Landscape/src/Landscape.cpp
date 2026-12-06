#include "Luma/Editor/Panels/Landscape.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <string>
#include <vector>

#include "Luma/Editor/InspectorDrawers.h"
#include "Luma/Material/MaterialLibrary.h"
#include "Luma/Scene/Components.h"
#include "Luma/Slate/Icons.h"
#include "Luma/Slate/Menu.h"

namespace Luma::Editor::Panels {

using Slate::Align;
using Slate::Rect;

namespace {

constexpr f32 kTabH = 30.0f;
constexpr f32 kToolW = 62.0f;
constexpr f32 kToolH = 54.0f;
constexpr f32 kSectionH = 26.0f;

Entity FindLandscape(const PanelContext& ctx) {
    if (!ctx.scene) return kNullEntity;
    auto view = ctx.scene->Registry().view<LandscapeComponent>();
    return view.begin() == view.end() ? kNullEntity : *view.begin();
}

std::string AssetName(const std::string& path) {
    const usize slash = path.find_last_of('/');
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

// A new auto material: one base layer, no others until the user adds them.
Material::LandscapeMaterialSpec BaseOnlySpec() {
    Material::LandscapeMaterialSpec s;
    s.layers[0].name = "Base";
    s.layers[0].tint = {0.30f, 0.32f, 0.24f};
    s.layers[0].roughness = 0.9f;
    for (usize i = 1; i < s.layers.size(); ++i) {
        s.layers[i] = Material::LandscapeMaterialLayer{};
        s.layers[i].enabled = false;
    }
    return s;
}

std::string Fmt(const char* f, double a, double b = 0.0) {
    char buf[64];
    std::snprintf(buf, sizeof buf, f, a, b);
    return buf;
}

// Small text centred in a rect (tool palette labels).
void SmallText(Slate::Context& ui, const Rect& r, std::string_view text, Slate::Color color) {
    const Slate::Font& font = ui.smallFont().Valid() ? ui.smallFont() : ui.font();
    const f32 w = font.Measure(text).x;
    auto& draw = ui.drawList();
    draw.PushClip(r);
    draw.AddText(font, {r.x + (r.w - w) * 0.5f, r.y + (r.h - font.LineHeight()) * 0.5f}, text, color);
    draw.PopClip();
}

struct ToolDef {
    const char* label;
    Slate::Icon icon;
    const char* tip;
};

// The Details-style row frame: name in the name column, `value` rect for the
// editor, grid lines under it. Returns the value rect.
Rect RowBegin(InspectorRows& rows, std::string_view label) {
    const f32 nameCol = rows.NameColumn();
    rows.ui.LabelIn({rows.x, rows.y, nameCol - 8.0f, InspectorRows::kRowHeight}, label, rows.ui.theme().textDim);
    return {rows.x + nameCol, rows.y, rows.w - nameCol, InspectorRows::kRowHeight};
}
void RowEnd(InspectorRows& rows) {
    rows.Grid(rows.y - 3.0f, InspectorRows::kRowStep, rows.x + rows.NameColumn() - 6.0f);
    rows.y += InspectorRows::kRowStep;
}

// Unreal asset slot: thumbnail + searchable combo (with thumbnails) + Use
// Selected / Browse / Clear, and a Content Browser drop target.
void AssetSlotRow(InspectorRows& rows, std::string_view label, const std::string& key, std::string& path,
                  const char* dragType, const std::function<std::vector<std::string>()>& list,
                  std::string_view emptyText, f32 thumbSize) {
    Slate::Context& ui = rows.ui;
    PanelContext& ctx = rows.panel;
    Slate::Theme& t = ui.theme();
    const f32 nameCol = rows.NameColumn();
    const f32 rowH = std::max(thumbSize, 22.0f + (thumbSize >= 40.0f ? 26.0f : 0.0f));
    const Rect row{rows.x, rows.y, rows.w, rowH};

    ui.LabelIn({rows.x, row.y + (thumbSize - 18.0f) * 0.5f, nameCol - 8.0f, 18.0f}, label, t.textDim);
    const Rect thumb{rows.x + nameCol, row.y, thumbSize, thumbSize};
    const bool thumbHover = thumb.Contains(ui.mouse());
    ui.PanelRoundedBordered(thumb, t.surface2, thumbHover ? t.focusRing : t.outline, t.radius.sm,
                            thumbHover ? t.border.thick : t.border.hairline);
    if (!path.empty() && ctx.assetThumbnail) {
        if (TextureHandle tex = ctx.assetThumbnail(path)) ui.Image(tex, thumb.Inset(2.0f, 2.0f), Slate::Color::RGB(255, 255, 255));
    }
    if (!path.empty() && thumbHover && ui.mouseDoubleClicked(0) && ctx.onOpenAsset) ctx.onOpenAsset(path);

    const f32 cx = thumb.Right() + 6.0f;
    const Rect pick{cx, row.y, std::max(row.Right() - cx, 60.0f), 22.0f};
    const u64 pickId = rows.Id(key + ".pick");
    const bool pickHover = pick.Contains(ui.mouse());
    const bool pickOpen = ui.IsMenuOpen(pickId);
    ui.PanelRoundedBordered(pick, pickHover || pickOpen ? t.surface4 : t.surface3, pickOpen ? t.focusRing : t.outline,
                            t.radius.sm, t.border.hairline);
    ui.LabelIn({pick.x + 8.0f, pick.y, pick.w - 28.0f, pick.h}, path.empty() ? std::string(emptyText) : AssetName(path),
               path.empty() ? t.textDim : t.text);
    Slate::DrawIcon(ui, {pick.Right() - 20.0f, pick.y + 4.0f, 14.0f, 14.0f}, Slate::Icon::ChevronDown, t.textDim);
    if (pickHover && ui.mousePressed(0) && !pickOpen) {
        Slate::MenuBuilder b;
        b.BeginSection("Current");
        b.AddEntry("Clear", Slate::Icon::Reset, [&path] { path.clear(); }, {.tooltip = "Clear the slot."});
        b.EndSection();
        b.BeginSection("Assets");
        if (list) {
            auto thumbnail = ctx.assetThumbnail;
            for (const std::string& candidate : list()) {
                b.AddEntry(AssetName(candidate),
                           Slate::MenuIcon::Thumbnail(
                               [thumbnail, candidate] { return thumbnail ? thumbnail(candidate) : TextureHandle{0}; },
                               Slate::Icon::Sphere),
                           [&path, candidate] { path = candidate; }, {.tooltip = candidate});
            }
        }
        b.EndSection();
        Slate::MenuOptions options;
        options.searchable = true;
        options.searchHint = "Search assets";
        options.iconSize = 32.0f;
        options.maxHeight = ui.displayHeight() * 0.45f;
        ui.OpenMenuBelow(pickId, pick, b.Build(), options);
    }
    if (!path.empty()) ui.Tooltip(pickId ^ 0x7177ull, pick, path);

    if (thumbSize >= 40.0f) {
        Rect btn{cx, pick.Bottom() + 4.0f, 22.0f, 22.0f};
        if (ui.IconTextButton(rows.Id(key + ".use"), btn, Slate::Icon::UseSelected, {}, Slate::Color::RGB(255, 255, 255)) &&
            ctx.selectedAsset) {
            const std::string selected = ctx.selectedAsset();
            if (!selected.empty()) path = selected;
        }
        ui.Tooltip(rows.Id(key + ".use.tip"), btn, "Use Selected Asset\nAssign the asset selected in the Content Browser.");
        btn.x += 24.0f;
        if (ui.IconTextButton(rows.Id(key + ".browse"), btn, Slate::Icon::Browse, {}, Slate::Color::RGB(255, 255, 255)) &&
            ctx.onBrowseToAsset && !path.empty()) {
            ctx.onBrowseToAsset(path);
        }
        ui.Tooltip(rows.Id(key + ".browse.tip"), btn, "Browse to Asset\nShow it in the Content Browser.");
        btn.x += 24.0f;
        if (ui.IconTextButton(rows.Id(key + ".reset"), btn, Slate::Icon::Reset, {},
                              path.empty() ? t.textDisabled : Slate::Color::RGB(255, 255, 255))) {
            path.clear();
        }
        ui.Tooltip(rows.Id(key + ".reset.tip"), btn, "Clear\nEmpty the slot.");
    }
    if (const Slate::DragPayload* drop = ui.AcceptDrop(row, dragType)) path = drop->data;

    rows.Grid(row.y - 3.0f, row.h + 6.0f, rows.x + nameCol - 6.0f);
    rows.y += row.h + 6.0f;
}

}  // namespace

std::string LandscapePanel::MaterialTarget(const PanelContext& ctx) const {
    const Entity e = FindLandscape(ctx);
    if (e != kNullEntity) return ctx.scene->Registry().get<LandscapeComponent>(e).material;
    return m_new.material;
}

void LandscapePanel::DrawFloatingPickers(Slate::Context& ui) { m_pickers.DrawPanels(ui); }

bool LandscapePanel::Section(Slate::Context& ui, const Rect& body, f32& y, const char* id, const char* title,
                             bool& open) {
    Slate::Theme& t = ui.theme();
    const Rect band{body.x, y, body.w, kSectionH};
    // `body` is the scrolled content region: a band scrolled above it is clipped.
    const bool hover = band.Contains(ui.mouse()) && ui.mouse().y >= body.y;
    ui.Panel(band, hover ? t.surface3 : t.surface2);
    ui.Panel({band.x, band.Bottom() - 1.0f, band.w, 1.0f}, t.propertyDivider);
    Slate::DrawIcon(ui, {body.x + 6.0f, y + 6.0f, 14.0f, 14.0f}, open ? Slate::Icon::ChevronDown : Slate::Icon::ChevronRight,
                    t.textDim);
    ui.Heading({body.x + 24.0f, y, body.w - 30.0f, kSectionH}, title, t.text);
    if (hover && ui.mousePressed(0)) open = !open;
    (void)id;
    y += kSectionH + (open ? 6.0f : 1.0f);
    return open;
}

void LandscapePanel::DrawModeTabs(Slate::Context& ui, const Rect& body, f32& y) {
    Slate::Theme& t = ui.theme();
    ui.Panel({body.x, y, body.w, kTabH}, t.surface1);
    struct Tab {
        const char* label;
        Slate::Icon icon;
        LandscapeTab tab;
        const char* tip;
    };
    const Tab tabs[] = {
        {"Manage", Slate::Icon::LandscapeManage, LandscapeTab::Manage, "Manage\nCreate the landscape and set up its World Partition layout."},
        {"Sculpt", Slate::Icon::LandscapeSculptMode, LandscapeTab::Sculpt, "Sculpt\nShape the height field."},
        {"Paint", Slate::Icon::LandscapePaint, LandscapeTab::Paint, "Paint\nThe landscape material's layers."},
    };
    const f32 w = body.w / 3.0f;
    for (int i = 0; i < 3; ++i) {
        const Rect r{body.x + w * static_cast<f32>(i), y, w, kTabH};
        const bool active = m_tab == tabs[i].tab;
        const bool hover = r.Contains(ui.mouse());
        if (active) {
            ui.Panel(r, t.surface2);
            ui.Panel({r.x, r.Bottom() - 2.0f, r.w, 2.0f}, t.accent);
        } else if (hover) {
            ui.Panel(r, t.surface3);
        }
        // Icon + label when both fit, else the label alone (never clipped text).
        const Slate::Font& font = ui.font();
        const f32 textW = font.Measure(tabs[i].label).x;
        if (textW + 22.0f <= r.w - 10.0f) {
            const f32 startX = r.x + (r.w - (textW + 22.0f)) * 0.5f;
            Slate::DrawIcon(ui, {startX, r.y + 7.0f, 16.0f, 16.0f}, tabs[i].icon, active ? t.accent : t.textDim);
            ui.LabelIn({startX + 22.0f, r.y, textW + 4.0f, r.h}, tabs[i].label, active ? t.text : t.textDim);
        } else if (textW <= r.w - 4.0f) {
            ui.LabelIn(r, tabs[i].label, active ? t.text : t.textDim, Align::Center);
        } else {
            SmallText(ui, r, tabs[i].label, active ? t.text : t.textDim);
        }
        if (i > 0) ui.Panel({r.x, r.y + 6.0f, 1.0f, r.h - 12.0f}, t.propertyDivider);
        if (hover && ui.mousePressed(0)) m_tab = tabs[i].tab;
        ui.Tooltip(Slate::Context::ID(std::string("ls.tab.tip.") + tabs[i].label), r, tabs[i].tip);
    }
    ui.Panel({body.x, y + kTabH, body.w, 1.0f}, t.propertyDivider);
    y += kTabH + 1.0f;
}

void LandscapePanel::DrawToolPalette(Slate::Context& ui, const Rect& body, f32& y, bool haveLandscape) {
    Slate::Theme& t = ui.theme();
    std::vector<ToolDef> tools;
    int active = -1;
    switch (m_tab) {
        case LandscapeTab::Manage:
            tools = {{"New", Slate::Icon::LandscapeNew, "New\nCreate a new landscape (World Partition layout, material, size)."},
                     {"Select", Slate::Icon::LandscapeSelect, "Select\nThe current landscape: details, streaming and partition grid."}};
            active = m_manageSelect ? 1 : 0;
            break;
        case LandscapeTab::Sculpt:
            tools = {{"Sculpt", Slate::Icon::LandscapeSculpt, "Sculpt\nRaise the surface (Shift lowers)."},
                     {"Erase", Slate::Icon::LandscapeErase, "Erase\nLower the surface (Shift raises)."},
                     {"Smooth", Slate::Icon::LandscapeSmooth, "Smooth\nAverage out bumps and sharp edges."},
                     {"Flatten", Slate::Icon::LandscapeFlatten, "Flatten\nLevel to the height where the stroke started."},
                     {"Ramp", Slate::Icon::LandscapeRamp, "Ramp\nClick two points, then Add Ramp."},
                     {"Erosion", Slate::Icon::LandscapeErosion, "Erosion\nThermal erosion: steep slopes slump into scree."},
                     {"Noise", Slate::Icon::LandscapeNoise, "Noise\nAdd natural variation (Shift subtracts)."}};
            active = static_cast<int>(m_brush.tool);
            break;
        case LandscapeTab::Paint:
            tools = {{"Layers", Slate::Icon::LandscapePaint, "Layers\nThe auto material's layers and their height / slope rules."}};
            active = 0;
            break;
    }
    const f32 pad = 6.0f;
    const int perRow = std::max(1, static_cast<int>((body.w - pad) / (kToolW + 2.0f)));
    const int rowsN = (static_cast<int>(tools.size()) + perRow - 1) / perRow;
    const f32 h = pad * 2.0f + rowsN * (kToolH + 2.0f) - 2.0f;
    ui.Panel({body.x, y, body.w, h}, t.surface1);
    for (usize i = 0; i < tools.size(); ++i) {
        const int col = static_cast<int>(i) % perRow;
        const int row = static_cast<int>(i) / perRow;
        const Rect r{body.x + pad + col * (kToolW + 2.0f), y + pad + row * (kToolH + 2.0f), kToolW, kToolH};
        const bool on = static_cast<int>(i) == active;
        const bool enabled = m_tab != LandscapeTab::Sculpt || haveLandscape;
        const bool hover = r.Contains(ui.mouse());
        const Slate::Color fill = on ? t.accentMuted : hover && enabled ? t.surface3 : t.surface2;
        ui.PanelRoundedBordered(r, fill, on ? t.accent : t.outline, t.radius.sm, t.border.hairline);
        const Slate::Color fg = !enabled ? t.textDisabled : on ? t.text : t.textDim;
        Slate::DrawIcon(ui, {r.x + (r.w - 24.0f) * 0.5f, r.y + 7.0f, 24.0f, 24.0f}, tools[i].icon,
                        on ? t.accent : fg);
        SmallText(ui, {r.x + 2.0f, r.y + 34.0f, r.w - 4.0f, 16.0f}, tools[i].label, fg);
        ui.Tooltip(Slate::Context::ID(std::string("ls.tool.tip.") + tools[i].label), r, tools[i].tip);
        if (hover && enabled && ui.mousePressed(0)) {
            switch (m_tab) {
                case LandscapeTab::Manage: m_manageSelect = i == 1; break;
                case LandscapeTab::Sculpt: m_brush.tool = static_cast<LandscapeTool>(i); break;
                case LandscapeTab::Paint: break;
            }
        }
    }
    ui.Panel({body.x, y + h, body.w, 1.0f}, t.propertyDivider);
    y += h + 1.0f;
}

void LandscapePanel::DrawMaterialSlot(Slate::Context& ui, const Rect& body, PanelContext& ctx, f32& y,
                                      std::string& path, const char* key) {
    const Entity e = FindLandscape(ctx);
    InspectorRows rows(ui, ctx, *ctx.scene, e, body.x + 12.0f, y, body.w - 24.0f, m_pickers);
    rows.panelLeft = body.x;
    rows.panelRight = body.Right();
    AssetSlotRow(rows, "Material", key, path, "asset/material", ctx.listMaterials, "None", 48.0f);
    y = rows.y;
}

void LandscapePanel::DrawDeleteButton(Slate::Context& ui, PanelContext& ctx, Entity e, f32 x, f32 w, f32& y,
                                      const char* key) {
    Slate::Theme& t = ui.theme();
    // Two clicks: Delete arms it, Confirm deletes (a stray click can't remove
    // the landscape and all its sculpting).
    if (!m_confirmDelete) {
        const Rect del{x, y, std::min(w, 200.0f), 26.0f};
        if (ui.IconTextButton(Slate::Context::ID(key), del, Slate::Icon::LandscapeDelete, "Delete Landscape", t.error))
            m_confirmDelete = true;
    } else {
        const f32 bw = (std::min(w, 320.0f) - 4.0f) * 0.5f;
        const Rect yes{x, y, bw, 26.0f}, no{x + bw + 4.0f, y, bw, 26.0f};
        if (ui.IconTextButton(Slate::Context::ID(std::string(key) + ".yes"), yes, Slate::Icon::LandscapeDelete, "Confirm Delete",
                              t.error)) {
            m_confirmDelete = false;
            if (ctx.onDeleteEntity) ctx.onDeleteEntity(e);
        }
        if (ui.Button(Slate::Context::ID(std::string(key) + ".no"), no, "Cancel")) m_confirmDelete = false;
    }
    y += 34.0f;
}

void LandscapePanel::DrawManage(Slate::Context& ui, const Rect& body, PanelContext& ctx, f32& y) {
    Slate::Theme& t = ui.theme();
    const f32 x = body.x + 12.0f, w = body.w - 24.0f;
    const Entity e = FindLandscape(ctx);
    auto makeRows = [&] {
        InspectorRows rows(ui, ctx, *ctx.scene, e, x, y, w, m_pickers);
        rows.panelLeft = body.x;
        rows.panelRight = body.Right();
        return rows;
    };

    if (!m_manageSelect) {
        if (e != kNullEntity) {
            InspectorRows rows = makeRows();
            rows.Note("This level already has a landscape.", t.textDim);
            rows.Note("Delete it to create a new one.", t.textDim);
            y = rows.y + 4.0f;
            DrawDeleteButton(ui, ctx, e, x, w, y, "ls.delete.new");
            return;
        }

        if (Section(ui, body, y, "ls.sec.wp", "World Partition", m_openWorldPartition)) {
            InspectorRows rows = makeRows();
            i32 grid = static_cast<i32>(m_new.gridSize);
            Slate::SpinBoxOptions gridOpt;
            gridOpt.min = 1;
            gridOpt.max = 16;
            gridOpt.suffix = " components";
            if (rows.Int("Grid Size", "ls.new.grid", grid, gridOpt)) m_new.gridSize = static_cast<u32>(std::max(grid, 1));
            ui.Tooltip(rows.Id("ls.new.grid.tip"), {x, rows.y - InspectorRows::kRowStep, w, InspectorRows::kRowHeight},
                       "World Partition Grid Size\nComponents per streaming proxy along each axis. A proxy "
                       "streams in and out as one piece (cyan lines).");
            i32 region = static_cast<i32>(m_new.regionSize);
            Slate::SpinBoxOptions regOpt;
            regOpt.min = 1;
            regOpt.max = 64;
            regOpt.suffix = " components";
            if (rows.Int("Region Size", "ls.new.region", region, regOpt)) m_new.regionSize = static_cast<u32>(std::max(region, 1));
            Slate::SpinBoxOptions distOpt;
            distOpt.min = 16.0;
            distOpt.max = 100000.0;
            distOpt.speed = 4.0;
            distOpt.suffix = " m";
            rows.Float("Stream Range", "ls.new.stream", m_new.streamingDistance, distOpt);
            y = rows.y + 4.0f;
        }
        if (Section(ui, body, y, "ls.sec.mat", "Material", m_openMaterial)) {
            DrawMaterialSlot(ui, body, ctx, y, m_new.material, "ls.new.material");
            InspectorRows rows = makeRows();
            rows.Note(m_new.material.empty() ? "No material: the landscape has no layers." : "Edit layers on the Paint tab.",
                      t.textDisabled);
            y = rows.y;
            const Rect make{x, y, std::min(w, 220.0f), 24.0f};
            if (ui.IconTextButton(Slate::Context::ID("ls.new.makemat"), make, Slate::Icon::Plus, "Create Auto Material",
                                  t.success)) {
                m_new.material.clear();
                m_spec = BaseOnlySpec();
                m_saveMaterial = true;
            }
            ui.Tooltip(Slate::Context::ID("ls.new.makemat.tip"), make,
                       "Create Auto Material\nSave a new landscape material (M_Landscape) with one base layer "
                       "and assign it. Add layers on the Paint tab.");
            y += 32.0f;
        }
        if (Section(ui, body, y, "ls.sec.xf", "Transform", m_openTransform)) {
            InspectorRows rows = makeRows();
            rows.Vec3("Location", "ls.new.loc", m_new.location);
            rows.Vec3("Rotation", "ls.new.rot", m_new.rotation);
            rows.Vec3("Scale", "ls.new.scale", m_new.scale);
            m_new.scale.x = std::max(m_new.scale.x, 0.01f);
            m_new.scale.y = std::max(m_new.scale.y, 0.01f);
            m_new.scale.z = std::max(m_new.scale.z, 0.01f);
            y = rows.y + 4.0f;
        }
        if (Section(ui, body, y, "ls.sec.layout", "Layout", m_openLayout)) {
            InspectorRows rows = makeRows();
            static const std::array<u32, 6> kSections = {7, 15, 31, 63, 127, 255};
            std::vector<std::string> items;
            int current = 3;
            for (usize i = 0; i < kSections.size(); ++i) {
                items.push_back(std::to_string(kSections[i]) + "x" + std::to_string(kSections[i]) + " Quads");
                if (kSections[i] == m_new.sectionSize) current = static_cast<int>(i);
            }
            if (rows.Combo("Section Size", "ls.new.section", items, current)) m_new.sectionSize = kSections[static_cast<usize>(current)];
            rows.ReadOnly("Sections", "1x1 per component");

            // Number of Components: X and Y side by side (Unreal).
            {
                const Rect value = RowBegin(rows, "Components");
                const f32 half = (value.w - 4.0f) * 0.5f;
                Slate::SpinBoxOptions o;
                o.min = 1;
                o.max = 64;
                static const Slate::Color kX = Slate::Color::RGB(206, 70, 60);
                static const Slate::Color kY = Slate::Color::RGB(95, 170, 60);
                o.accent = &kX;
                i32 cx = static_cast<i32>(m_new.componentsX), cy = static_cast<i32>(m_new.componentsY);
                if (ui.SpinBoxInt(rows.Id("ls.new.cx"), {value.x, value.y, half, value.h}, cx, o).changed)
                    m_new.componentsX = static_cast<u32>(std::clamp(cx, 1, 64));
                o.accent = &kY;
                if (ui.SpinBoxInt(rows.Id("ls.new.cy"), {value.x + half + 4.0f, value.y, half, value.h}, cy, o).changed)
                    m_new.componentsY = static_cast<u32>(std::clamp(cy, 1, 64));
                RowEnd(rows);
            }
            Slate::SpinBoxOptions quadOpt;
            quadOpt.min = 0.05;
            quadOpt.max = 16.0;
            quadOpt.speed = 0.01;
            quadOpt.suffix = " m";
            rows.Float("Quad Size", "ls.new.quad", m_new.quadSize, quadOpt);
            Slate::SpinBoxOptions hsOpt;
            hsOpt.min = 1.0;
            hsOpt.max = 8192.0;
            hsOpt.speed = 1.0;
            hsOpt.suffix = " m";
            rows.Float("Height Range", "ls.new.hs", m_new.heightScale, hsOpt);
            rows.ReadOnly("Resolution", std::to_string(m_new.VertsX()) + " x " + std::to_string(m_new.VertsY()));
            rows.ReadOnly("Total Comps.", std::to_string(m_new.componentsX * m_new.componentsY));
            const f32 sizeX = m_new.componentsX * m_new.sectionSize * m_new.quadSize * m_new.scale.x;
            const f32 sizeZ = m_new.componentsY * m_new.sectionSize * m_new.quadSize * m_new.scale.z;
            rows.ReadOnly("World Size", Fmt("%.0f m x %.0f m", sizeX, sizeZ));
            const u32 g = std::max(m_new.gridSize, 1u);
            const u32 px = (m_new.componentsX + g - 1) / g, py = (m_new.componentsY + g - 1) / g;
            rows.ReadOnly("Partition Cells", std::to_string(px) + " x " + std::to_string(py) + "  (" +
                                                   std::to_string(px * py) + ")");
            y = rows.y + 6.0f;
        }

        // Footer: the layout is previewed in the viewport while this is open.
        InspectorRows note = makeRows();
        note.Note("Green: components. Cyan: partition cells.", t.textDisabled);
        y = note.y;
        const Rect create{x, y, w, 30.0f};
        if (ui.PrimaryButton(Slate::Context::ID("ls.create"), create, "Create") && ctx.onCreateLandscape) {
            ctx.onCreateLandscape();
            m_manageSelect = true;
        }
        y += 40.0f;
        return;
    }

    // Select: the current landscape.
    if (e == kNullEntity) {
        InspectorRows rows = makeRows();
        rows.Note("No landscape in this level. Use New to create one.", t.textDim);
        y = rows.y;
        return;
    }
    auto& ls = ctx.scene->Registry().get<LandscapeComponent>(e);
    if (Section(ui, body, y, "ls.sec.details", "Landscape", m_openDetails)) {
        InspectorRows rows = makeRows();
        rows.ReadOnly("Section Size", std::to_string(ls.sectionSize) + "x" + std::to_string(ls.sectionSize) + " Quads");
        rows.ReadOnly("Components", std::to_string(ls.componentsX) + " x " + std::to_string(ls.componentsY));
        rows.ReadOnly("Resolution", std::to_string(ls.VertsX()) + " x " + std::to_string(ls.VertsY()));
        rows.ReadOnly("Size", Fmt("%.0f m x %.0f m", ls.ExtentX(), ls.ExtentY()));
        Slate::SpinBoxOptions hsOpt;
        hsOpt.min = 1.0;
        hsOpt.max = 8192.0;
        hsOpt.speed = 1.0;
        hsOpt.suffix = " m";
        rows.Float("Height Range", "ls.cur.hs", ls.heightScale, hsOpt);
        y = rows.y + 4.0f;
        DrawMaterialSlot(ui, body, ctx, y, ls.material, "ls.cur.material");
        y += 4.0f;
    }
    if (Section(ui, body, y, "ls.sec.stream", "World Partition", m_openStreaming)) {
        InspectorRows rows = makeRows();
        i32 grid = static_cast<i32>(ls.gridSize);
        Slate::SpinBoxOptions gridOpt;
        gridOpt.min = 1;
        gridOpt.max = 16;
        gridOpt.suffix = " components";
        if (rows.Int("Grid Size", "ls.cur.grid", grid, gridOpt)) ls.gridSize = static_cast<u32>(std::max(grid, 1));
        Slate::SpinBoxOptions distOpt;
        distOpt.min = 16.0;
        distOpt.max = 100000.0;
        distOpt.speed = 4.0;
        distOpt.suffix = " m";
        rows.Float("Stream Range", "ls.cur.stream", ls.streamingDistance, distOpt);
        rows.ReadOnly("Cells Loaded", std::to_string(m_stats.proxiesResident) + " / " + std::to_string(m_stats.proxiesTotal));
        rows.ReadOnly("Comps. Loaded",
                      std::to_string(m_stats.componentsResident) + " / " + std::to_string(m_stats.componentsTotal));
        rows.Check("Component Grid", "ls.cur.showc", m_showComponents);
        rows.Check("Cell Grid", "ls.cur.showp", m_showProxies);
        y = rows.y + 6.0f;
    }
    if (Section(ui, body, y, "ls.sec.cells", "Selected Cells", m_openCells)) {
        InspectorRows rows = makeRows();
        const u32 g = std::max(ls.gridSize, 1u);
        if (m_stats.selectedCells.empty()) {
            rows.Note("Click a cell in the viewport. Shift+click adds.", t.textDisabled);
        } else {
            rows.ReadOnly("Selected", std::to_string(m_stats.selectedCells.size()) + " cell(s)");
            usize shown = 0;
            for (const LandscapePanelStats::Cell& c : m_stats.selectedCells) {
                if (++shown > 8) {
                    rows.Note("... and " + std::to_string(m_stats.selectedCells.size() - 8) + " more", t.textDisabled);
                    break;
                }
                const u32 cx0 = c.x * g, cy0 = c.y * g;
                const u32 cx1 = std::min(cx0 + g, ls.componentsX) - 1, cy1 = std::min(cy0 + g, ls.componentsY) - 1;
                const f32 cell = static_cast<f32>(ls.sectionSize) * ls.quadSize * static_cast<f32>(g);
                rows.ReadOnly("Cell " + std::to_string(c.x) + ", " + std::to_string(c.y),
                              "Comps " + std::to_string(cx0) + "-" + std::to_string(cx1) + " x " + std::to_string(cy0) +
                                  "-" + std::to_string(cy1) + Fmt(", %.0f m", cell) +
                                  (c.resident ? ", loaded" : ", unloaded"));
            }
            y = rows.y;
            const Rect clear{x, y + 2.0f, std::min(w, 160.0f), 24.0f};
            if (ui.Button(Slate::Context::ID("ls.cells.clear"), clear, "Clear Selection")) m_clearSelection = true;
            rows.y = y + 32.0f;
        }
        y = rows.y + 4.0f;
    }
    DrawDeleteButton(ui, ctx, e, x, w, y, "ls.delete");
}

void LandscapePanel::DrawSculpt(Slate::Context& ui, const Rect& body, PanelContext& ctx, f32& y) {
    Slate::Theme& t = ui.theme();
    const f32 x = body.x + 12.0f, w = body.w - 24.0f;
    const Entity e = FindLandscape(ctx);
    auto makeRows = [&] {
        InspectorRows rows(ui, ctx, *ctx.scene, e, x, y, w, m_pickers);
        rows.panelLeft = body.x;
        rows.panelRight = body.Right();
        return rows;
    };
    if (e == kNullEntity) {
        InspectorRows rows = makeRows();
        rows.Note("No landscape to sculpt. Create one on the Manage tab.", t.textDim);
        y = rows.y;
        return;
    }

    if (Section(ui, body, y, "ls.sec.tool", "Tool Settings", m_openTool)) {
        InspectorRows rows = makeRows();
        Slate::SpinBoxOptions so;
        so.min = 0.0;
        so.max = 1.0;
        so.sliderMin = 0.0;
        so.sliderMax = 1.0;
        rows.Float("Tool Strength", "ls.strength", m_brush.strength, so);
        if (m_brush.tool == LandscapeTool::Erosion) {
            Slate::SpinBoxOptions ao;
            ao.min = 5.0;
            ao.max = 80.0;
            ao.sliderMin = 5.0;
            ao.sliderMax = 80.0;
            ao.suffix = "°";
            rows.Float("Talus Angle", "ls.talus", m_brush.erosionTalusDeg, ao);
        }
        if (m_brush.tool == LandscapeTool::Ramp) {
            const char* state = m_stats.rampPoints == 0   ? "Click the start point in the viewport"
                                : m_stats.rampPoints == 1 ? "Click the end point"
                                                          : "Ready: Add Ramp";
            rows.ReadOnly("Ramp", state);
            const f32 nameCol = rows.NameColumn();
            const Rect add{x + nameCol, rows.y, (w - nameCol - 4.0f) * 0.5f, 24.0f};
            const Rect reset{add.Right() + 4.0f, rows.y, add.w, 24.0f};
            if (ui.PrimaryButton(rows.Id("ls.ramp.add"), add, "Add Ramp") && m_stats.rampPoints >= 2) m_applyRamp = true;
            if (ui.Button(rows.Id("ls.ramp.reset"), reset, "Reset")) m_resetRamp = true;
            rows.Grid(rows.y - 3.0f, 30.0f, x + nameCol - 6.0f);
            rows.y += 30.0f;
        }
        if (m_brush.tool == LandscapeTool::Flatten)
            rows.Note("Levels toward the height under the brush when the stroke starts.", t.textDisabled);
        y = rows.y + 4.0f;
    }
    if (Section(ui, body, y, "ls.sec.brush", "Brush Settings", m_openBrush)) {
        InspectorRows rows = makeRows();
        rows.ReadOnly("Brush Type", "Circle");
        {
            // A dropdown, not four buttons: the names never fit side by side
            // in a docked panel.
            static const std::vector<std::string> kNames = {"Smooth", "Linear", "Spherical", "Tip"};
            int current = static_cast<int>(m_brush.falloffType);
            const f32 rowY = rows.y;
            if (rows.Combo("Falloff Type", "ls.ftype", kNames, current))
                m_brush.falloffType = static_cast<LandscapeFalloff>(current);
            static const char* kTips[] = {
                "Smooth\nS-curve fade from the inner radius to the edge.",
                "Linear\nStraight-line fade to the edge.",
                "Spherical\nRounded dome: strong to the edge, then a quick drop.",
                "Tip\nSharp point in the centre, fading quickly outward.",
            };
            ui.Tooltip(rows.Id("ls.ftype.tip"), Rect{x, rowY, w, rows.y - rowY},
                       kTips[static_cast<usize>(m_brush.falloffType)]);
        }
        Slate::SpinBoxOptions sz;
        sz.min = 0.5;
        sz.max = 8192.0;
        sz.sliderMin = 1.0;
        sz.sliderMax = 512.0;
        sz.sliderExponent = 3.0f;
        sz.suffix = " m";
        rows.Float("Brush Size", "ls.size", m_brush.size, sz);
        Slate::SpinBoxOptions fo;
        fo.min = 0.0;
        fo.max = 1.0;
        fo.sliderMin = 0.0;
        fo.sliderMax = 1.0;
        rows.Float("Brush Falloff", "ls.falloff", m_brush.falloff, fo);
        rows.Note("Shift inverts the stroke. Ctrl+scroll is camera speed.", t.textDisabled);
        y = rows.y + 4.0f;
    }
}

void LandscapePanel::SyncSpec(PanelContext& ctx) {
    const std::string target = MaterialTarget(ctx);
    // Re-read when the material changes underneath (hot reload of the file,
    // Material Editor save) unless the panel holds unsaved edits: otherwise
    // Save would write the stale layers back over the new material.
    const Material::GraphMaterial* graph =
        (ctx.materials && !target.empty()) ? ctx.materials->GetGraphMaterial(target) : nullptr;
    const u64 version = graph ? ctx.materials->GraphVersion(target) : 0;
    if (m_specInitialized && target == m_specSource && (version == m_specVersion || m_specDirty)) return;
    m_specInitialized = true;
    m_specSource = target;
    m_specVersion = version;
    m_specReadable = true;
    m_specDirty = false;
    m_spec = BaseOnlySpec();
    if (target.empty()) return;
    if (graph) {
        if (auto spec = Material::ReadLandscapeMaterialSpec(*graph)) {
            m_spec = *spec;
            return;
        }
    }
    m_specReadable = false;
}

void LandscapePanel::DrawAutoMaterial(Slate::Context& ui, const Rect& body, PanelContext& ctx, f32& y) {
    Slate::Theme& t = ui.theme();
    const f32 x = body.x + 12.0f, w = body.w - 24.0f;
    const Entity e = FindLandscape(ctx);
    auto makeRows = [&] {
        InspectorRows rows(ui, ctx, *ctx.scene, e, x, y, w, m_pickers);
        rows.panelLeft = body.x;
        rows.panelRight = body.Right();
        return rows;
    };
    const std::string target = MaterialTarget(ctx);

    // Layers come from the landscape material: none until an auto material is
    // assigned (or created here).
    if (target.empty() || !m_specReadable) {
        if (Section(ui, body, y, "ls.sec.mapping", "Landscape Material", m_openMapping)) {
            InspectorRows rows = makeRows();
            if (target.empty()) {
                rows.Note("No landscape material, so no layers.", t.textDim);
            } else {
                rows.ReadOnly("Material", AssetName(target));
                rows.Note("Not an auto landscape material: no layers.", t.warning);
            }
            rows.Note("Create an auto material, then add layers.", t.textDisabled);
            y = rows.y;
            const Rect make{x, y + 2.0f, w, 28.0f};
            if (ui.PrimaryButton(Slate::Context::ID("ls.mat.create"), make, "Create Auto Material")) {
                m_spec = BaseOnlySpec();
                m_saveMaterial = true;
            }
            ui.Tooltip(Slate::Context::ID("ls.mat.create.tip"), make,
                       "Create Auto Material\nSave a new M_Landscape with one base layer and assign it to the "
                       "landscape. Then add slope / height layers.");
            y += 40.0f;
        }
        return;
    }

    if (Section(ui, body, y, "ls.sec.mapping", "Auto Material", m_openMapping)) {
        InspectorRows rows = makeRows();
        rows.ReadOnly("Material", AssetName(target));
        Slate::SpinBoxOptions mo;
        mo.min = 0.1;
        mo.max = 1000.0;
        mo.speed = 0.05;
        mo.suffix = " m";
        if (rows.Float("Texture Tiling", "ls.mat.tiling", m_spec.mappingScale, mo)) m_specDirty = true;

        // Triplanar and distance tiling are independent material defaults. Each
        // master checkbox is also a "set all layers" control; per-layer sections
        // below can override either one for a single texture.
        if (rows.Check("Triplanar (all)", "ls.mat.triplanar", m_spec.triplanar)) {
            for (auto& L : m_spec.layers)
                L.triplanar = m_spec.triplanar ? Material::LayerFeature::On : Material::LayerFeature::Off;
            m_specDirty = true;
        }
        if (m_spec.triplanar) {
            Slate::SpinBoxOptions sh;
            sh.min = 1.0;
            sh.max = 16.0;
            sh.sliderMin = 1.0;
            sh.sliderMax = 16.0;
            if (rows.Float("Triplanar Sharpness", "ls.mat.trisharp", m_spec.triplanarSharpness, sh))
                m_specDirty = true;
        }
        rows.Note("Projects textures on 3 axes so they don't stretch on cliffs.", t.textDisabled);

        if (rows.Check("Distance Tiling (all)", "ls.mat.disttile", m_spec.distanceTiling)) {
            for (auto& L : m_spec.layers)
                L.distanceTiling = m_spec.distanceTiling ? Material::LayerFeature::On : Material::LayerFeature::Off;
            m_specDirty = true;
        }
        if (m_spec.distanceTiling) {
            Slate::SpinBoxOptions ms;
            ms.min = 1.0;
            ms.max = 64.0;
            ms.sliderMin = 1.0;
            ms.sliderMax = 32.0;
            ms.suffix = "x";
            if (rows.Float("Macro Scale", "ls.mat.macro", m_spec.distanceTilingScale, ms)) m_specDirty = true;
            Slate::SpinBoxOptions fd;
            fd.min = 1.0;
            fd.max = 100000.0;
            fd.speed = 5.0;
            fd.suffix = " m";
            if (rows.Float("Fade Distance", "ls.mat.fade", m_spec.distanceTilingFade, fd)) m_specDirty = true;
        }
        rows.Note("Blends to a larger tile far away to hide the repeat.", t.textDisabled);

        if (rows.Check("Height Blend", "ls.mat.heightblend", m_spec.heightBlend)) m_specDirty = true;
        if (m_spec.heightBlend) {
            Slate::SpinBoxOptions hw;
            hw.min = 0.01;
            hw.max = 1.0;
            hw.sliderMin = 0.01;
            hw.sliderMax = 1.0;
            hw.speed = 0.005;
            if (rows.Float("Transition Width", "ls.mat.heightwidth", m_spec.heightBlendContrast, hw))
                m_specDirty = true;
            rows.Note("Interlocks layers by height (smaller = sharper edge).", t.textDisabled);
        }

        if (rows.Check("Biomes", "ls.mat.biomes", m_spec.biomes)) {
            // Seed each layer's Biome B look from its A tint so enabling biomes
            // is a no-op until the per-layer B tints are changed.
            if (m_spec.biomes)
                for (auto& L : m_spec.layers) L.biomeTintB = L.tint;
            m_specDirty = true;
        }
        if (m_spec.biomes) {
            Slate::SpinBoxOptions bs;
            bs.min = 1.0;
            bs.max = 100000.0;
            bs.speed = 1.0;
            bs.suffix = " m";
            if (rows.Float("Region Size", "ls.mat.biomescale", m_spec.biomeScale, bs)) m_specDirty = true;
            Slate::SpinBoxOptions bc;
            bc.min = 0.1;
            bc.max = 16.0;
            bc.sliderMin = 0.1;
            bc.sliderMax = 8.0;
            bc.speed = 0.02;
            if (rows.Float("Border Sharpness", "ls.mat.biomecontrast", m_spec.biomeContrast, bc))
                m_specDirty = true;
            rows.Note("Blends each layer to its Biome B look by region.", t.textDisabled);
        }
        rows.Note("Higher layers cover lower ones by height / slope.", t.textDisabled);
        y = rows.y + 4.0f;
    }

    static const char* kSecIds[4] = {"ls.sec.l0", "ls.sec.l1", "ls.sec.l2", "ls.sec.l3"};
    int removeLayer = -1;
    for (usize i = 0; i < 4; ++i) {
        Material::LandscapeMaterialLayer& L = m_spec.layers[i];
        if (!L.enabled) continue;
        std::string title = L.name + (i == 0 ? "  (Base)" : "");
        if (!Section(ui, body, y, kSecIds[i], title.c_str(), m_openLayer[i])) continue;
        InspectorRows rows = makeRows();
        const std::string k = "ls.l" + std::to_string(i) + ".";
        if (rows.Text("Name", k + "name", L.name)) m_specDirty = true;
        rows.Color("Tint", k + "tint", L.tint, [this, i](const Math::Vec3& c) {
            m_spec.layers[i].tint = c;
            m_specDirty = true;
        });
        if (m_spec.biomes)
            rows.Color("Biome B Tint", k + "tintb", L.biomeTintB, [this, i](const Math::Vec3& c) {
                m_spec.layers[i].biomeTintB = c;
                m_specDirty = true;
            });
        const std::string baseBefore = L.baseColorTexture, normalBefore = L.normalTexture;
        const std::string heightBefore = L.heightTexture, biomeBefore = L.biomeBaseColorB;
        AssetSlotRow(rows, "Base Color", k + "bc", L.baseColorTexture, "asset/texture", ctx.listTextures, "Tint only", 48.0f);
        if (m_spec.biomes)
            AssetSlotRow(rows, "Biome B Base", k + "bcb", L.biomeBaseColorB, "asset/texture", ctx.listTextures,
                         "Same as A", 48.0f);
        AssetSlotRow(rows, "Normal", k + "n", L.normalTexture, "asset/texture", ctx.listTextures, "Flat", 48.0f);
        if (m_spec.heightBlend)
            AssetSlotRow(rows, "Height Map", k + "h", L.heightTexture, "asset/texture", ctx.listTextures,
                         "Base luminance", 48.0f);
        if (L.baseColorTexture != baseBefore || L.normalTexture != normalBefore ||
            L.heightTexture != heightBefore || L.biomeBaseColorB != biomeBefore)
            m_specDirty = true;
        Slate::SpinBoxOptions ro;
        ro.min = 0.0;
        ro.max = 1.0;
        ro.sliderMin = 0.0;
        ro.sliderMax = 1.0;
        if (rows.Float("Roughness", k + "rough", L.roughness, ro)) m_specDirty = true;

        // Per-texture overrides of the material's triplanar / distance tiling.
        // The numeric rows start at the material default and pin to this layer
        // once edited (see ResolveLayerValue).
        bool layerTri = Material::ResolveLayerFeature(L.triplanar, m_spec.triplanar);
        if (rows.Check("Triplanar", k + "tri", layerTri)) {
            L.triplanar = layerTri ? Material::LayerFeature::On : Material::LayerFeature::Off;
            m_specDirty = true;
        }
        if (layerTri) {
            Slate::SpinBoxOptions sh;
            sh.min = 1.0;
            sh.max = 16.0;
            sh.sliderMin = 1.0;
            sh.sliderMax = 16.0;
            f32 sharp = Material::ResolveLayerValue(L.triplanarSharpness, m_spec.triplanarSharpness);
            if (rows.Float("Sharpness", k + "trisharp", sharp, sh)) {
                L.triplanarSharpness = sharp;
                m_specDirty = true;
            }
        }
        bool layerDist = Material::ResolveLayerFeature(L.distanceTiling, m_spec.distanceTiling);
        if (rows.Check("Distance Tiling", k + "dist", layerDist)) {
            L.distanceTiling = layerDist ? Material::LayerFeature::On : Material::LayerFeature::Off;
            m_specDirty = true;
        }
        if (layerDist) {
            Slate::SpinBoxOptions ms;
            ms.min = 1.0;
            ms.max = 64.0;
            ms.sliderMin = 1.0;
            ms.sliderMax = 32.0;
            ms.suffix = "x";
            f32 scale = Material::ResolveLayerValue(L.distanceTilingScale, m_spec.distanceTilingScale);
            if (rows.Float("Macro Scale", k + "macro", scale, ms)) {
                L.distanceTilingScale = scale;
                m_specDirty = true;
            }
            Slate::SpinBoxOptions fd;
            fd.min = 1.0;
            fd.max = 100000.0;
            fd.speed = 5.0;
            fd.suffix = " m";
            f32 fade = Material::ResolveLayerValue(L.distanceTilingFade, m_spec.distanceTilingFade);
            if (rows.Float("Fade Distance", k + "fade", fade, fd)) {
                L.distanceTilingFade = fade;
                m_specDirty = true;
            }
        }

        if (i > 0) {
            Slate::SpinBoxOptions ho;
            ho.speed = 0.5;
            ho.suffix = " m";
            Slate::SpinBoxOptions bo;
            bo.min = 0.0;
            bo.speed = 0.1;
            bo.suffix = " m";
            if (rows.Check("Height Rule", k + "hr", L.heightRule)) m_specDirty = true;
            if (L.heightRule) {
                if (rows.Float("Height Min", k + "hmin", L.heightMin, ho)) m_specDirty = true;
                if (rows.Float("Height Max", k + "hmax", L.heightMax, ho)) m_specDirty = true;
                if (rows.Float("Height Blend", k + "hb", L.heightBlend, bo)) m_specDirty = true;
            }
            Slate::SpinBoxOptions so;
            so.min = 0.0;
            so.max = 90.0;
            so.sliderMin = 0.0;
            so.sliderMax = 90.0;
            so.suffix = "°";
            Slate::SpinBoxOptions sb;
            sb.min = 0.0;
            sb.max = 45.0;
            sb.speed = 0.1;
            sb.suffix = "°";
            if (rows.Check("Slope Rule", k + "sr", L.slopeRule)) m_specDirty = true;
            if (L.slopeRule) {
                if (rows.Float("Slope Min", k + "smin", L.slopeMin, so)) m_specDirty = true;
                if (rows.Float("Slope Max", k + "smax", L.slopeMax, so)) m_specDirty = true;
                if (rows.Float("Slope Blend", k + "sb", L.slopeBlend, sb)) m_specDirty = true;
            }
            // Curvature rule: -1 concave (valleys/crevices) .. +1 convex (ridges/edges).
            Slate::SpinBoxOptions cu;
            cu.min = -1.0;
            cu.max = 1.0;
            cu.sliderMin = -1.0;
            cu.sliderMax = 1.0;
            cu.speed = 0.01;
            Slate::SpinBoxOptions cb;
            cb.min = 0.0;
            cb.max = 2.0;
            cb.speed = 0.01;
            if (rows.Check("Curvature Rule", k + "cr", L.curvatureRule)) m_specDirty = true;
            if (L.curvatureRule) {
                if (rows.Float("Curv Min", k + "cmin", L.curvatureMin, cu)) m_specDirty = true;
                if (rows.Float("Curv Max", k + "cmax", L.curvatureMax, cu)) m_specDirty = true;
                if (rows.Float("Curv Blend", k + "cb", L.curvatureBlend, cb)) m_specDirty = true;
                rows.Note("-1 valleys / crevices … +1 ridges / edges.", t.textDisabled);
            }
            if (!L.heightRule && !L.slopeRule && !L.curvatureRule)
                rows.Note("No rule enabled: this layer never shows.", t.warning);
            y = rows.y;
            const Rect rm{x, y + 2.0f, std::min(w, 150.0f), 22.0f};
            if (ui.IconTextButton(Slate::Context::ID(k + "remove"), rm, Slate::Icon::LandscapeRemoveLayer, "Remove Layer", t.error))
                removeLayer = static_cast<int>(i);
            rows.y = y + 30.0f;
        } else {
            rows.Note("Fills everything the other layers don't cover.", t.textDisabled);
        }
        y = rows.y + 4.0f;
    }

    // Remove: later layers move down a slot (their order is their priority).
    if (removeLayer > 0) {
        for (usize i = static_cast<usize>(removeLayer); i + 1 < 4; ++i) m_spec.layers[i] = m_spec.layers[i + 1];
        m_spec.layers[3] = Material::LandscapeMaterialLayer{};
        m_spec.layers[3].enabled = false;
        m_saveMaterial = true;
    }

    // Add Layer: the first free slot, from a preset (Unreal-style auto layers).
    int freeSlot = -1;
    for (int i = 1; i < 4 && freeSlot < 0; ++i) {
        if (!m_spec.layers[static_cast<usize>(i)].enabled) freeSlot = i;
    }
    const f32 half = (w - 4.0f) * 0.5f;
    const Rect add{x, y + 4.0f, half, 28.0f};
    const u64 addId = Slate::Context::ID("ls.mat.addlayer");
    if (freeSlot < 0) {
        ui.LabelIn(add, "4 layers (max)", t.textDisabled, Align::Center);
    } else if (ui.IconTextButton(addId, add, Slate::Icon::LandscapeAddLayer, "Add Layer", t.success, ui.IsMenuOpen(addId))) {
        Slate::MenuBuilder b;
        b.BeginSection("Add Layer");
        auto addPreset = [this, freeSlot](Material::LandscapeMaterialLayer layer) {
            layer.enabled = true;
            m_spec.layers[static_cast<usize>(freeSlot)] = std::move(layer);
            m_openLayer[freeSlot] = true;
            m_saveMaterial = true;
        };
        b.AddEntry("Slope Layer", Slate::Icon::LandscapeSlopeLayer, [addPreset] {
            Material::LandscapeMaterialLayer l;
            l.name = "Cliff";
            l.tint = {0.36f, 0.33f, 0.30f};
            l.roughness = 0.8f;
            l.slopeRule = true;
            l.slopeMin = 32.0f;
            l.slopeMax = 90.0f;
            l.slopeBlend = 8.0f;
            addPreset(l);
        }, {.tooltip = "Covers slopes steeper than ~32° (rock, cliffs)."});
        b.AddEntry("Height Layer", Slate::Icon::LandscapeHeightLayer, [addPreset] {
            Material::LandscapeMaterialLayer l;
            l.name = "Snow";
            l.tint = {0.92f, 0.94f, 0.97f};
            l.roughness = 0.55f;
            l.heightRule = true;
            l.heightMin = 60.0f;
            l.heightMax = 1.0e5f;
            l.heightBlend = 10.0f;
            l.slopeRule = true;
            l.slopeMin = 0.0f;
            l.slopeMax = 50.0f;
            l.slopeBlend = 10.0f;
            addPreset(l);
        }, {.tooltip = "Covers everything above 60 m that isn't a cliff (snow)."});
        b.AddEntry("Height + Slope Layer", Slate::Icon::LandscapeHeightSlopeLayer, [addPreset] {
            Material::LandscapeMaterialLayer l;
            l.name = "Peak Rocks";
            l.tint = {0.47f, 0.45f, 0.43f};
            l.roughness = 0.75f;
            l.heightRule = true;
            l.heightMin = 54.0f;
            l.heightMax = 1.0e5f;
            l.heightBlend = 8.0f;
            l.slopeRule = true;
            l.slopeMin = 26.0f;
            l.slopeMax = 46.0f;
            l.slopeBlend = 6.0f;
            addPreset(l);
        }, {.tooltip = "Rock showing through on steeper parts of the peaks."});
        b.AddEntry("Blank Layer", Slate::Icon::LandscapeAddLayer, [addPreset] {
            Material::LandscapeMaterialLayer l;
            l.name = "Layer";
            l.slopeRule = true;
            l.slopeMin = 20.0f;
            l.slopeMax = 90.0f;
            addPreset(l);
        }, {.tooltip = "A layer with a slope rule to edit."});
        b.EndSection();
        ui.OpenMenuBelow(addId, add, b.Build(), {});
    }
    const Rect save{x + half + 4.0f, y + 4.0f, half, 28.0f};
    if (ui.PrimaryButton(Slate::Context::ID("ls.mat.save"), save, m_specDirty ? "Save *" : "Save Material"))
        m_saveMaterial = true;
    ui.Tooltip(Slate::Context::ID("ls.mat.save.tip"), save,
               "Save Material\nRebuild the landscape material from these layers (shader recompiles).");
    y += 42.0f;
}

void LandscapePanel::DrawPaint(Slate::Context& ui, const Rect& body, PanelContext& ctx, f32& y) {
    DrawAutoMaterial(ui, body, ctx, y);
}

void LandscapePanel::Draw(Slate::Context& ui, const Rect& body, PanelContext& ctx) {
    Slate::Theme& t = ui.theme();
    m_pickers.BeginFrame();
    ui.Panel(body, t.surface1);
    if (!ctx.scene) return;
    // The material target follows the scene (load / undo / slot edits).
    SyncSpec(ctx);

    const bool haveLandscape = FindLandscape(ctx) != kNullEntity;
    f32 y = body.y;
    DrawModeTabs(ui, body, y);
    DrawToolPalette(ui, body, y, haveLandscape);

    const Rect content{body.x, y, body.w, std::max(body.Bottom() - y, 0.0f)};
    ui.PushClip(content);
    f32 cy = y - m_scroll + 4.0f;
    switch (m_tab) {
        case LandscapeTab::Manage: DrawManage(ui, content, ctx, cy); break;
        case LandscapeTab::Sculpt: DrawSculpt(ui, content, ctx, cy); break;
        case LandscapeTab::Paint: DrawPaint(ui, content, ctx, cy); break;
    }
    ui.PopClip();
    const f32 contentH = (cy - y) + m_scroll + 8.0f;
    m_scroll = ui.VerticalScroll(Slate::Context::ID("ls.scroll"), content, contentH, m_scroll);
}

void LandscapePanel::MaterialSaved(const std::string& path) {
    m_specSource = path;
    m_specReadable = true;
    m_specDirty = false;
}

}  // namespace Luma::Editor::Panels
