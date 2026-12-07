#include "Luma/Editor/Panels/ProMesh.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>

#include "Luma/Slate/Icons.h"

namespace Luma::Editor::Panels {

using Slate::Align;
using Slate::Color;
using Slate::Icon;
using Slate::Rect;

namespace {

constexpr f32 kRailW = 70.0f;       // left category rail width
constexpr f32 kRailItemH = 46.0f;   // category button height
constexpr f32 kSectionH = 26.0f;
constexpr f32 kRow = 26.0f;
constexpr f32 kLabelW = 118.0f;
constexpr f32 kToolCellH = 30.0f;

const char* ToolName(ProMeshTool tool) {
    switch (tool) {
        case ProMeshTool::Select: return "Select";
        case ProMeshTool::Move: return "Move";
        case ProMeshTool::Rotate: return "Rotate";
        case ProMeshTool::Scale: return "Scale";
        case ProMeshTool::Extrude: return "Extrude";
        case ProMeshTool::Inset: return "Inset";
        case ProMeshTool::Duplicate: return "Duplicate";
        case ProMeshTool::DeleteFaces: return "Delete Faces";
        case ProMeshTool::Weld: return "Weld";
        case ProMeshTool::Subdivide: return "Subdivide";
        case ProMeshTool::Triangulate: return "Triangulate";
        case ProMeshTool::FillHoles: return "Fill Holes";
        case ProMeshTool::FlipNormals: return "Flip Normals";
        case ProMeshTool::Recalculate: return "Recalculate Normals";
        case ProMeshTool::Cleanup: return "Cleanup";
        case ProMeshTool::BoxUV: return "Box UV";
        case ProMeshTool::Smooth: return "Smooth Shading";
        case ProMeshTool::Flat: return "Flat Shading";
    }
    return "Tool";
}

// Short label for the two-column tool grid (full name lives in the tooltip).
const char* ToolShort(ProMeshTool tool) {
    switch (tool) {
        case ProMeshTool::Select: return "Select";
        case ProMeshTool::Move: return "Move";
        case ProMeshTool::Rotate: return "Rotate";
        case ProMeshTool::Scale: return "Scale";
        case ProMeshTool::Extrude: return "Extrude";
        case ProMeshTool::Inset: return "Inset";
        case ProMeshTool::Duplicate: return "Duplicate";
        case ProMeshTool::DeleteFaces: return "Delete";
        case ProMeshTool::Weld: return "Weld";
        case ProMeshTool::Subdivide: return "Subdivide";
        case ProMeshTool::Triangulate: return "Triangulate";
        case ProMeshTool::FillHoles: return "Fill Holes";
        case ProMeshTool::FlipNormals: return "Flip";
        case ProMeshTool::Recalculate: return "Recalc";
        case ProMeshTool::Cleanup: return "Cleanup";
        case ProMeshTool::BoxUV: return "Box UV";
        case ProMeshTool::Smooth: return "Smooth";
        case ProMeshTool::Flat: return "Flat";
    }
    return "Tool";
}

const char* ToolTip(ProMeshTool tool) {
    switch (tool) {
        case ProMeshTool::Select: return "Select geometry by clicking in the viewport (Shift adds).";
        case ProMeshTool::Move: return "Drag the gizmo to move the selected vertices.";
        case ProMeshTool::Rotate: return "Drag the gizmo to rotate the selected vertices.";
        case ProMeshTool::Scale: return "Drag the gizmo to scale the selected vertices.";
        case ProMeshTool::Extrude: return "Extrude the selected faces along their averaged normal.";
        case ProMeshTool::Inset: return "Inset the selected faces by the given amount.";
        case ProMeshTool::Duplicate: return "Duplicate the selected faces in place.";
        case ProMeshTool::DeleteFaces: return "Delete the selected faces.";
        case ProMeshTool::Weld: return "Merge selected vertices (or all) within the distance.";
        case ProMeshTool::Subdivide: return "Subdivide every face into one quad per corner.";
        case ProMeshTool::Triangulate: return "Split every face into triangles.";
        case ProMeshTool::FillHoles: return "Fill every open boundary loop with an n-gon.";
        case ProMeshTool::FlipNormals: return "Flip the winding of the selected faces.";
        case ProMeshTool::Recalculate: return "Orient a closed mesh outward.";
        case ProMeshTool::Cleanup: return "Remove degenerate faces and unused vertices.";
        case ProMeshTool::BoxUV: return "Box-project UVs for the selected faces.";
        case ProMeshTool::Smooth: return "Smooth-shade the selected faces.";
        case ProMeshTool::Flat: return "Flat-shade the selected faces.";
    }
    return "";
}

// Best-match pack icon per tool. ProMesh metallic art (Pm*) where it exists,
// otherwise a generic Luma icon; the text label keeps every tool identifiable.
Icon ToolIcon(ProMeshTool tool) {
    switch (tool) {
        case ProMeshTool::Select: return Icon::UseSelected;
        case ProMeshTool::Move: return Icon::Grip;
        case ProMeshTool::Rotate: return Icon::Refresh;
        case ProMeshTool::Scale: return Icon::Focus;
        case ProMeshTool::Extrude: return Icon::StaticMesh;
        case ProMeshTool::Inset: return Icon::Plane;
        case ProMeshTool::Duplicate: return Icon::Duplicate;
        case ProMeshTool::DeleteFaces: return Icon::Trash;
        case ProMeshTool::Weld: return Icon::Dot;
        case ProMeshTool::Subdivide: return Icon::LandscapeCellGrid;
        case ProMeshTool::Triangulate: return Icon::LandscapeComponentGrid;
        case ProMeshTool::FillHoles: return Icon::LandscapeFlatten;
        case ProMeshTool::FlipNormals: return Icon::PmFlipNormals;
        case ProMeshTool::Recalculate: return Icon::PmRecalculateNormals;
        case ProMeshTool::Cleanup: return Icon::Reset;
        case ProMeshTool::BoxUV: return Icon::PmBoxUV;
        case ProMeshTool::Smooth: return Icon::PmSmoothShading;
        case ProMeshTool::Flat: return Icon::PmFlatShading;
    }
    return Icon::Cube;
}

const char* SelectionName(ProMesh::SelectionMode mode) {
    switch (mode) {
        case ProMesh::SelectionMode::Object: return "Object";
        case ProMesh::SelectionMode::Vertex: return "Vertex";
        case ProMesh::SelectionMode::Edge: return "Edge";
        case ProMesh::SelectionMode::Face: return "Face";
    }
    return "Face";
}

const char* CatName(ProMeshCategory cat) {
    switch (cat) {
        case ProMeshCategory::Create: return "Create";
        case ProMeshCategory::XForm: return "XForm";
        case ProMeshCategory::Model: return "Model";
        case ProMeshCategory::Mesh: return "Mesh";
        case ProMeshCategory::Normals: return "Normals";
        case ProMeshCategory::UVs: return "UVs";
        case ProMeshCategory::Materials: return "Materials";
        case ProMeshCategory::Details: return "Details";
    }
    return "";
}

const char* CatTip(ProMeshCategory cat) {
    switch (cat) {
        case ProMeshCategory::Create: return "Create a procedural primitive and set its dimensions.";
        case ProMeshCategory::XForm: return "Select and transform (move / rotate / scale) geometry.";
        case ProMeshCategory::Model: return "Direct polygon modelling: extrude, inset, duplicate, delete, weld.";
        case ProMeshCategory::Mesh: return "Topology: subdivide, triangulate, fill holes, cleanup.";
        case ProMeshCategory::Normals: return "Normals and shading: flip, recalculate, smooth, flat.";
        case ProMeshCategory::UVs: return "UV projection and texture coordinates.";
        case ProMeshCategory::Materials: return "Material slots assignable to the current face selection.";
        case ProMeshCategory::Details: return "Topology statistics, selection and asset conversion.";
    }
    return "";
}

Icon CatIcon(ProMeshCategory cat) {
    switch (cat) {
        case ProMeshCategory::Create: return Icon::Cube;
        case ProMeshCategory::XForm: return Icon::Grip;
        case ProMeshCategory::Model: return Icon::StaticMesh;
        case ProMeshCategory::Mesh: return Icon::LandscapeCellGrid;
        case ProMeshCategory::Normals: return Icon::PmFlipNormals;
        case ProMeshCategory::UVs: return Icon::PmBoxUV;
        case ProMeshCategory::Materials: return Icon::PmMaterialSlot;
        case ProMeshCategory::Details: return Icon::Search;
    }
    return Icon::Cube;
}

// Default active tool when a category is opened from the rail.
ProMeshTool DefaultToolFor(ProMeshCategory cat) {
    switch (cat) {
        case ProMeshCategory::XForm: return ProMeshTool::Select;
        case ProMeshCategory::Model: return ProMeshTool::Extrude;
        case ProMeshCategory::Mesh: return ProMeshTool::Subdivide;
        case ProMeshCategory::Normals: return ProMeshTool::FlipNormals;
        case ProMeshCategory::UVs: return ProMeshTool::BoxUV;
        default: return ProMeshTool::Select;  // Create / Materials / Details
    }
}

}  // namespace

void ProMeshPanel::SetStats(const ProMeshPanelStats& stats) {
    m_stats = stats;
    // Mirror material slots for inline editing, unless a text field is being
    // typed into this frame (checked by the caller through Draw's ui).
    u64 stamp = 1469598103934665603ull;
    for (const std::string& s : stats.materials) {
        for (char c : s) stamp = (stamp ^ static_cast<unsigned char>(c)) * 1099511628211ull;
        stamp = (stamp ^ 0xffu) * 1099511628211ull;
    }
    if (stamp != m_materialStamp) {
        m_materialStamp = stamp;
        m_materialEdits = stats.materials;
    }
}

void ProMeshPanel::Draw(Slate::Context& ui, const Rect& body, PanelContext& ctx) {
    Slate::Theme& t = ui.theme();
    ui.Panel(body, t.surface1);
    (void)ctx;

    f32 y = body.y;
    DrawSelectionStrip(ui, body, y);

    // Split the remainder into the left category rail and the content column.
    const Rect rail{body.x, y, kRailW, std::max(body.Bottom() - y, 0.0f)};
    DrawRail(ui, rail);
    ui.Panel({body.x + kRailW, y, 1.0f, rail.h}, t.propertyDivider);

    const Rect content{body.x + kRailW + 1.0f, y, body.w - kRailW - 1.0f,
                       std::max(body.Bottom() - y, 0.0f)};
    ui.PushClip(content);
    f32 cy = y - m_scroll + 6.0f;
    switch (m_category) {
        case ProMeshCategory::Create: DrawCreate(ui, content, cy); break;
        case ProMeshCategory::XForm: DrawXForm(ui, content, cy); break;
        case ProMeshCategory::Model: DrawModel(ui, content, cy); break;
        case ProMeshCategory::Mesh: DrawMesh(ui, content, cy); break;
        case ProMeshCategory::Normals: DrawNormals(ui, content, cy); break;
        case ProMeshCategory::UVs: DrawUVs(ui, content, cy); break;
        case ProMeshCategory::Materials: DrawMaterials(ui, content, cy); break;
        case ProMeshCategory::Details: DrawDetails(ui, content, cy); break;
    }
    ui.PopClip();
    const f32 contentH = (cy - y) + m_scroll + 8.0f;
    m_scroll = ui.VerticalScroll(Slate::Context::ID("pm.scroll"), content, contentH, m_scroll);
}

void ProMeshPanel::DrawSelectionStrip(Slate::Context& ui, const Rect& body, f32& y) {
    Slate::Theme& t = ui.theme();
    const f32 h = 34.0f;
    ui.Panel({body.x, y, body.w, h}, t.surface2);
    const ProMesh::SelectionMode modes[] = {ProMesh::SelectionMode::Object,
                                            ProMesh::SelectionMode::Vertex,
                                            ProMesh::SelectionMode::Edge,
                                            ProMesh::SelectionMode::Face};
    const f32 pad = 6.0f;
    const f32 bw = (body.w - pad * 2.0f - 6.0f) / 4.0f;
    for (int i = 0; i < 4; ++i) {
        const Rect r{body.x + pad + (bw + 2.0f) * i, y + 5.0f, bw, h - 10.0f};
        const bool on = m_selMode == modes[i];
        const bool hover = r.Contains(ui.mouse());
        ui.PanelRoundedBordered(r, on ? t.accent : (hover ? t.surface4 : t.surface3),
                                on ? t.accent : t.outline, t.radius.sm, t.border.hairline);
        ui.LabelIn(r, SelectionName(modes[i]), on ? Color::RGB(255, 255, 255) : t.text,
                   Align::Center);
        if (hover && ui.mousePressed(0)) m_selMode = modes[i];
        ui.Tooltip(Slate::Context::ID(std::string("pm.sel.") + SelectionName(modes[i])), r,
                   std::string("Select by ") + SelectionName(modes[i]) + ".");
    }
    y += h;

    // Select All / Clear, available in every category.
    const f32 rowH = 28.0f;
    ui.Panel({body.x, y, body.w, rowH + 4.0f}, t.surface2);
    const f32 half = (body.w - pad * 2.0f - 6.0f) * 0.5f;
    const Rect all{body.x + pad, y + 2.0f, half, rowH};
    const Rect clr{body.x + pad + half + 6.0f, y + 2.0f, half, rowH};
    if (ui.Button(Slate::Context::ID("pm.sel.all"), all, "Select All")) m_selectAll = true;
    if (ui.Button(Slate::Context::ID("pm.sel.clear"), clr, "Clear")) m_clearSelection = true;
    y += rowH + 4.0f;
    ui.Panel({body.x, y, body.w, 1.0f}, t.propertyDivider);
    y += 1.0f;
}

void ProMeshPanel::DrawRail(Slate::Context& ui, const Rect& rail) {
    Slate::Theme& t = ui.theme();
    ui.Panel(rail, t.surface2);
    const ProMeshCategory cats[] = {
        ProMeshCategory::Create, ProMeshCategory::XForm,    ProMeshCategory::Model,
        ProMeshCategory::Mesh,   ProMeshCategory::Normals,  ProMeshCategory::UVs,
        ProMeshCategory::Materials, ProMeshCategory::Details};
    f32 yy = rail.y + 4.0f;
    for (ProMeshCategory cat : cats) {
        const Rect r{rail.x + 4.0f, yy, rail.w - 8.0f, kRailItemH - 4.0f};
        const bool on = m_category == cat;
        const bool hover = r.Contains(ui.mouse());
        ui.PanelRoundedBordered(r, on ? t.accent : (hover ? t.surface4 : t.surface3),
                                on ? t.accent : t.outline, t.radius.sm, t.border.hairline);
        const Color fg = on ? Color::RGB(255, 255, 255) : t.text;
        Slate::DrawIcon(ui, {r.x + (r.w - 22.0f) * 0.5f, r.y + 4.0f, 22.0f, 22.0f}, CatIcon(cat),
                        fg);
        ui.LabelIn({r.x, r.y + 26.0f, r.w, 14.0f}, CatName(cat), on ? fg : t.textDim,
                   Align::Center);
        if (hover && ui.mousePressed(0) && !on) {
            m_category = cat;
            m_tool = DefaultToolFor(cat);
        }
        ui.Tooltip(Slate::Context::ID(std::string("pm.cat.") + CatName(cat)), r,
                   std::string(CatName(cat)) + "\n" + CatTip(cat));
        yy += kRailItemH;
    }
}

bool ProMeshPanel::Section(Slate::Context& ui, const Rect& body, f32& y, const char* id,
                           const char* title, bool& open) {
    Slate::Theme& t = ui.theme();
    const Rect band{body.x, y, body.w, kSectionH};
    const bool hover = band.Contains(ui.mouse());
    ui.Panel(band, hover ? t.surface3 : t.surface2);
    ui.Panel({band.x, band.Bottom() - 1.0f, band.w, 1.0f}, t.propertyDivider);
    Slate::DrawIcon(ui, {body.x + 8.0f, y + 6.0f, 14.0f, 14.0f},
                    open ? Icon::ChevronDown : Icon::ChevronRight, t.textDim);
    ui.Heading({body.x + 26.0f, y, body.w - 32.0f, kSectionH}, title, t.text);
    if (hover && ui.mousePressed(0)) open = !open;
    ui.Tooltip(Slate::Context::ID(std::string("pm.sec.") + id), band,
               std::string(open ? "Collapse " : "Expand ") + title + ".");
    y += kSectionH;
    return open;
}

bool ProMeshPanel::ToolButton(Slate::Context& ui, const Rect& r, ProMeshTool tool) {
    const bool on = m_tool == tool;
    const Color ic = on ? Color::RGB(255, 255, 255) : ui.theme().textDim;
    const bool clicked = ui.IconTextButton(
        Slate::Context::ID(std::string("pm.tool.") + ToolName(tool)), r, ToolIcon(tool),
        ToolShort(tool), ic, on, 18.0f);
    if (clicked) m_tool = tool;
    ui.Tooltip(Slate::Context::ID(std::string("pm.tool.tip.") + ToolName(tool)), r,
               std::string(ToolName(tool)) + "\n" + ToolTip(tool));
    return clicked;
}

void ProMeshPanel::DrawToolGrid(Slate::Context& ui, const Rect& body, f32& y,
                                const ProMeshTool* tools, int count) {
    const f32 pad = 8.0f;
    const f32 gap = 6.0f;
    const int cols = 2;
    const f32 cellW = (body.w - pad * 2.0f - gap * (cols - 1)) / static_cast<f32>(cols);
    for (int i = 0; i < count; ++i) {
        const int col = i % cols;
        const int row = i / cols;
        const Rect r{body.x + pad + col * (cellW + gap), y + row * (kToolCellH + gap), cellW,
                     kToolCellH};
        ToolButton(ui, r, tools[i]);
    }
    const int rows = (count + cols - 1) / cols;
    y += static_cast<f32>(rows) * (kToolCellH + gap) + 4.0f;
}

void ProMeshPanel::DrawActiveToolParams(Slate::Context& ui, const Rect& body, f32& y) {
    Slate::Theme& t = ui.theme();
    ui.Panel({body.x + 8.0f, y + 2.0f, body.w - 16.0f, 1.0f}, t.propertyDivider);
    y += 8.0f;
    ui.Heading({body.x + 12.0f, y, body.w - 24.0f, kRow}, ToolName(m_tool), t.text);
    y += kRow;

    auto rowLabel = [&](std::string_view label, const char* key) {
        ui.LabelIn({body.x + 12.0f, y, kLabelW, kRow}, label, t.textDim);
        ui.Tooltip(Slate::Context::ID(std::string("pm.lbl.") + key),
                   {body.x + 12.0f, y, kLabelW, kRow}, label);
    };
    const f32 fieldX = body.x + 12.0f + kLabelW + 8.0f;
    const f32 fieldW = std::max(body.w - (fieldX - body.x) - 12.0f, 40.0f);

    if (m_tool == ProMeshTool::Extrude) {
        rowLabel("Distance", "extrude");
        Slate::SpinBoxOptions o;
        o.min = 0.0;
        o.delta = 0.01;
        o.suffix = " m";
        ui.SpinBox(Slate::Context::ID("pm.tool.extrude.dist"), {fieldX, y, fieldW, kRow}, m_extrude, o);
        y += kRow + 4.0f;
    } else if (m_tool == ProMeshTool::Inset) {
        rowLabel("Amount", "inset");
        Slate::SpinBoxOptions o;
        o.min = 0.0;
        o.delta = 0.01;
        o.suffix = " m";
        ui.SpinBox(Slate::Context::ID("pm.tool.inset.amt"), {fieldX, y, fieldW, kRow}, m_inset, o);
        y += kRow + 4.0f;
    } else if (m_tool == ProMeshTool::Weld) {
        rowLabel("Distance", "weld");
        Slate::SpinBoxOptions o;
        o.min = 0.0;
        o.delta = 0.0001;
        o.suffix = " m";
        ui.SpinBox(Slate::Context::ID("pm.tool.weld.dist"), {fieldX, y, fieldW, kRow}, m_weld, o);
        y += kRow + 4.0f;
    } else if (m_tool == ProMeshTool::BoxUV) {
        rowLabel("UV Scale", "uvscale");
        Slate::SpinBoxOptions o;
        o.min = 0.01;
        o.delta = 0.05;
        ui.SpinBox(Slate::Context::ID("pm.tool.uv.scale"), {fieldX, y, fieldW, kRow}, m_uvScale, o);
        y += kRow + 4.0f;
        rowLabel("Rotation", "uvrot");
        Slate::SpinBoxOptions ro;
        ro.delta = 1.0;
        ro.suffix = " deg";
        ui.SpinBox(Slate::Context::ID("pm.tool.uv.rot"), {fieldX, y, fieldW, kRow}, m_uvRot, ro);
        y += kRow + 4.0f;
    }

    const Rect apply{body.x + 12.0f, y + 4.0f, body.w - 24.0f, 28.0f};
    if (ui.PrimaryButton(Slate::Context::ID("pm.tool.apply"), apply,
                         std::string("Apply ") + ToolName(m_tool))) {
        m_applyTool = true;
    }
    ui.Tooltip(Slate::Context::ID("pm.tool.apply.tip"), apply,
               std::string(ToolTip(m_tool)) + "\nThis is one undoable step.");
    y += 40.0f;
}

void ProMeshPanel::DrawXForm(Slate::Context& ui, const Rect& body, f32& y) {
    Slate::Theme& t = ui.theme();
    static constexpr ProMeshTool kTools[] = {ProMeshTool::Select, ProMeshTool::Move,
                                             ProMeshTool::Rotate, ProMeshTool::Scale};
    DrawToolGrid(ui, body, y, kTools, static_cast<int>(std::size(kTools)));
    const char* hint = m_tool == ProMeshTool::Select
                           ? "Click geometry in the viewport to select (Shift adds)."
                           : "Drag the viewport gizmo to transform the selected vertices.";
    ui.LabelIn({body.x + 12.0f, y + 4.0f, body.w - 24.0f, kRow * 2.0f}, hint, t.textDim);
    y += kRow + 8.0f;
}

void ProMeshPanel::DrawModel(Slate::Context& ui, const Rect& body, f32& y) {
    static constexpr ProMeshTool kTools[] = {ProMeshTool::Extrude, ProMeshTool::Inset,
                                             ProMeshTool::Duplicate, ProMeshTool::DeleteFaces,
                                             ProMeshTool::Weld};
    DrawToolGrid(ui, body, y, kTools, static_cast<int>(std::size(kTools)));
    DrawActiveToolParams(ui, body, y);
}

void ProMeshPanel::DrawMesh(Slate::Context& ui, const Rect& body, f32& y) {
    static constexpr ProMeshTool kTools[] = {ProMeshTool::Subdivide, ProMeshTool::Triangulate,
                                             ProMeshTool::FillHoles, ProMeshTool::Cleanup};
    DrawToolGrid(ui, body, y, kTools, static_cast<int>(std::size(kTools)));
    DrawActiveToolParams(ui, body, y);
}

void ProMeshPanel::DrawNormals(Slate::Context& ui, const Rect& body, f32& y) {
    static constexpr ProMeshTool kTools[] = {ProMeshTool::FlipNormals, ProMeshTool::Recalculate,
                                             ProMeshTool::Smooth, ProMeshTool::Flat};
    DrawToolGrid(ui, body, y, kTools, static_cast<int>(std::size(kTools)));
    DrawActiveToolParams(ui, body, y);
}

void ProMeshPanel::DrawUVs(Slate::Context& ui, const Rect& body, f32& y) {
    static constexpr ProMeshTool kTools[] = {ProMeshTool::BoxUV};
    DrawToolGrid(ui, body, y, kTools, static_cast<int>(std::size(kTools)));
    DrawActiveToolParams(ui, body, y);
}

void ProMeshPanel::DrawCreate(Slate::Context& ui, const Rect& body, f32& y) {
    Slate::Theme& t = ui.theme();
    // Dropdown of every primitive kind.
    const Rect pick{body.x + 12.0f, y + 6.0f, body.w - 24.0f, 28.0f};
    const u64 pickId = Slate::Context::ID("pm.create.kind");
    const bool hover = pick.Contains(ui.mouse());
    const bool open = ui.IsMenuOpen(pickId);
    ui.PanelRoundedBordered(pick, hover || open ? t.surface4 : t.surface3,
                            open ? t.focusRing : t.outline, t.radius.sm, t.border.hairline);
    ui.LabelIn({pick.x + 8.0f, pick.y, pick.w - 28.0f, pick.h},
               ProMesh::PrimitiveName(m_primitive), t.text);
    Slate::DrawIcon(ui, {pick.Right() - 20.0f, pick.y + 4.0f, 14.0f, 14.0f}, Icon::ChevronDown,
                    t.textDim);
    if (hover && ui.mousePressed(0) && !open) {
        Slate::MenuBuilder b;
        b.BeginSection("Primitives");
        for (u32 k = 0; k < static_cast<u32>(ProMesh::PrimitiveKind::Count); ++k) {
            const auto kind = static_cast<ProMesh::PrimitiveKind>(k);
            b.AddEntry(ProMesh::PrimitiveName(kind), Slate::Icon::Cube,
                       [this, kind] {
                           m_primitive = kind;
                           m_params = ProMesh::DefaultPrimitiveParams(kind);
                       },
                       {.tooltip = ProMesh::PrimitiveDescription(kind)});
        }
        b.EndSection();
        ui.OpenMenuBelow(pickId, pick, b.Build(), {});
    }
    ui.Tooltip(pickId ^ 0x9001ull, pick, ProMesh::PrimitiveDescription(m_primitive));
    y += 40.0f;

    if (Section(ui, body, y, "dimensions", "Dimensions", m_openDimensions)) {
        auto row = [&](std::string_view label, const char* key, f32& value, f64 min, f64 delta,
                       std::string_view suffix) {
            ui.LabelIn({body.x + 12.0f, y, kLabelW, kRow}, label, t.textDim);
            Slate::SpinBoxOptions o;
            o.min = min;
            o.delta = delta;
            o.suffix = suffix;
            const f32 fx = body.x + 12.0f + kLabelW + 8.0f;
            const f32 fw = std::max(body.w - (fx - body.x) - 12.0f, 40.0f);
            ui.SpinBox(Slate::Context::ID(std::string("pm.dim.") + key), {fx, y, fw, kRow}, value, o);
            y += kRow + 4.0f;
        };
        row("Width", "w", m_params.width, 0.001, 0.01, " m");
        row("Height", "h", m_params.height, 0.001, 0.01, " m");
        row("Depth", "d", m_params.depth, 0.001, 0.01, " m");
        row("Radius", "r", m_params.radius, 0.001, 0.01, " m");
        row("Major Radius", "mr", m_params.majorRadius, 0.001, 0.01, " m");
        row("Minor Radius", "nr", m_params.minorRadius, 0.001, 0.01, " m");
        row("Thickness", "th", m_params.thickness, 0.001, 0.01, " m");
        row("Length", "len", m_params.length, 0.001, 0.01, " m");
        row("Rise", "rise", m_params.rise, 0.0, 0.01, " m");
        row("Tread", "tread", m_params.tread, 0.001, 0.01, " m");
        auto rowInt = [&](std::string_view label, const char* key, u32& value, i32 min) {
            ui.LabelIn({body.x + 12.0f, y, kLabelW, kRow}, label, t.textDim);
            Slate::SpinBoxOptions o;
            o.min = static_cast<f64>(min);
            o.max = 1024.0;
            o.delta = 1.0;
            i32 v = static_cast<i32>(value);
            const f32 fx = body.x + 12.0f + kLabelW + 8.0f;
            const f32 fw = std::max(body.w - (fx - body.x) - 12.0f, 40.0f);
            if (ui.SpinBoxInt(Slate::Context::ID(std::string("pm.dim.") + key), {fx, y, fw, kRow}, v, o)
                    .changed) {
                value = static_cast<u32>(std::max(v, min));
            }
            y += kRow + 4.0f;
        };
        rowInt("Sides", "sides", m_params.sides, 3);
        rowInt("Segments", "segments", m_params.segments, 1);
        rowInt("Rings", "rings", m_params.rings, 3);
        rowInt("Steps", "steps", m_params.steps, 1);
    }

    const Rect create{body.x + 12.0f, y + 6.0f, body.w - 24.0f, 30.0f};
    if (ui.PrimaryButton(Slate::Context::ID("pm.create.make"), create,
                         std::string("Create ") + ProMesh::PrimitiveName(m_primitive))) {
        m_create = true;
    }
    ui.Tooltip(Slate::Context::ID("pm.create.make.tip"), create,
               "Create Primitive\nReplace the active ProMesh actor's mesh with this primitive "
               "(one undoable step).");
    y += 44.0f;
}

void ProMeshPanel::DrawDetails(Slate::Context& ui, const Rect& body, f32& y) {
    Slate::Theme& t = ui.theme();
    if (Section(ui, body, y, "stats", "Topology", m_openStats)) {
        auto stat = [&](const char* label, u32 value) {
            ui.LabelIn({body.x + 12.0f, y, kLabelW, kRow}, label, t.textDim);
            ui.LabelIn({body.x + 12.0f + kLabelW + 8.0f, y, body.w - kLabelW - 32.0f, kRow},
                       std::to_string(value), t.text);
            ui.Panel({body.x + 12.0f, y + kRow, body.w - 24.0f, 1.0f}, t.propertyDivider);
            y += kRow;
        };
        if (!m_stats.hasTarget) {
            ui.LabelIn({body.x + 12.0f, y, body.w - 24.0f, kRow},
                       "Select a ProMesh actor to edit its topology.", t.textDim);
            y += kRow + 6.0f;
        } else {
            stat("Vertices", m_stats.vertices);
            stat("Edges", m_stats.edges);
            stat("Faces", m_stats.faces);
            stat("Triangles", m_stats.triangles);
            stat("Selected Vertices", m_stats.selVertices);
            stat("Selected Edges", m_stats.selEdges);
            stat("Selected Faces", m_stats.selFaces);
            y += 6.0f;
        }
    }

    const f32 bw = (body.w - 24.0f - 6.0f) * 0.5f;
    const Rect all{body.x + 12.0f, y + 4.0f, bw, 28.0f};
    const Rect none{body.x + 12.0f + bw + 6.0f, y + 4.0f, bw, 28.0f};
    if (ui.Button(Slate::Context::ID("pm.details.all"), all, "Select All")) m_selectAll = true;
    if (ui.Button(Slate::Context::ID("pm.details.none"), none, "Clear")) m_clearSelection = true;
    y += 38.0f;

    const Rect convert{body.x + 12.0f, y + 4.0f, body.w - 24.0f, 28.0f};
    if (ui.IconTextButton(Slate::Context::ID("pm.details.convert"), convert,
                          Icon::PmConvertToStaticMesh, "Convert to Static Mesh...",
                          Color::RGB(255, 255, 255), false, 18.0f)) {
        m_convert = true;
    }
    ui.Tooltip(Slate::Context::ID("pm.details.convert.tip"), convert,
               "Convert to Static Mesh\nBake the editable topology into a static mesh asset and "
               "replace the actor with a Mesh Renderer.");
    y += 40.0f;
}

void ProMeshPanel::DrawMaterials(Slate::Context& ui, const Rect& body, f32& y) {
    Slate::Theme& t = ui.theme();
    if (Section(ui, body, y, "materials", "Material Slots", m_openMaterials)) {
        if (m_materialEdits.empty()) {
            ui.LabelIn({body.x + 12.0f, y, body.w - 24.0f, kRow}, "No material slots.",
                       t.textDim);
            y += kRow + 4.0f;
        }
        for (usize i = 0; i < m_materialEdits.size(); ++i) {
            const u32 slot = static_cast<u32>(i);
            ui.LabelIn({body.x + 12.0f, y, 42.0f, kRow}, "Slot " + std::to_string(i), t.textDim);
            const f32 fieldX = body.x + 12.0f + 44.0f;
            const f32 btnW = 26.0f;
            const f32 fieldW = std::max(body.w - (fieldX - body.x) - 12.0f - (btnW + 4.0f) * 2.0f,
                                        40.0f);
            const bool committed =
                ui.TextField(Slate::Context::ID("pm.mat.path." + std::to_string(i)),
                             {fieldX, y, fieldW, kRow}, m_materialEdits[i], "Default Material");
            if (committed) {
                m_setMaterial = static_cast<int>(slot);
                m_setMaterialPath = m_materialEdits[i];
            }
            const Rect assign{fieldX + fieldW + 4.0f, y, btnW, kRow};
            const Rect remove{assign.Right() + 4.0f, y, btnW, kRow};
            if (ui.IconTextButton(Slate::Context::ID("pm.mat.assign." + std::to_string(i)),
                                  assign, Icon::PmAssignMaterial, {}, Color::RGB(255, 255, 255))) {
                m_assignMaterial = static_cast<int>(slot);
            }
            ui.Tooltip(Slate::Context::ID("pm.mat.assign.tip." + std::to_string(i)), assign,
                       "Assign to Selection\nPut this material on the selected faces.");
            if (ui.IconTextButton(Slate::Context::ID("pm.mat.remove." + std::to_string(i)),
                                  remove, Icon::Trash, {}, t.error)) {
                m_removeMaterial = static_cast<int>(slot);
            }
            ui.Tooltip(Slate::Context::ID("pm.mat.remove.tip." + std::to_string(i)), remove,
                       "Remove Slot\nFaces using it fall back to slot 0.");
            y += kRow + 4.0f;
        }
        const Rect add{body.x + 12.0f, y + 2.0f, body.w - 24.0f, 28.0f};
        if (ui.Button(Slate::Context::ID("pm.mat.add"), add, "Add Material Slot")) m_addMaterial = true;
        y += 36.0f;
    }
}

}  // namespace Luma::Editor::Panels
