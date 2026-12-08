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
        case ProMeshTool::Bevel: return "Bevel";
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
        case ProMeshTool::TransformUV: return "Transform UV";
        case ProMeshTool::Smooth: return "Smooth Shading";
        case ProMeshTool::Flat: return "Flat Shading";
        case ProMeshTool::LoopCut: return "Loop Cut";
        case ProMeshTool::Bridge: return "Bridge";
        case ProMeshTool::Mirror: return "Mirror";
        case ProMeshTool::Array: return "Array";
        case ProMeshTool::Solidify: return "Solidify";
        case ProMeshTool::Boolean: return "Boolean";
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
        case ProMeshTool::Bevel: return "Bevel";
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
        case ProMeshTool::TransformUV: return "Move UV";
        case ProMeshTool::Smooth: return "Smooth";
        case ProMeshTool::Flat: return "Flat";
        case ProMeshTool::LoopCut: return "Loop Cut";
        case ProMeshTool::Bridge: return "Bridge";
        case ProMeshTool::Mirror: return "Mirror";
        case ProMeshTool::Array: return "Array";
        case ProMeshTool::Solidify: return "Solidify";
        case ProMeshTool::Boolean: return "Boolean";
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
        case ProMeshTool::Bevel: return "Bevel the selected edges into chamfer strips.";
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
        case ProMeshTool::TransformUV: return "Offset, scale and rotate the UVs of the selected faces.";
        case ProMeshTool::Smooth: return "Smooth-shade the selected faces.";
        case ProMeshTool::Flat: return "Flat-shade the selected faces.";
        case ProMeshTool::LoopCut: return "Insert edge loops across the quad ring of the selected edge.";
        case ProMeshTool::Bridge: return "Bridge two selected faces of equal corner count into a tube.";
        case ProMeshTool::Mirror: return "Mirror the whole mesh across an axis plane (welds the seam).";
        case ProMeshTool::Array: return "Repeat the whole mesh in a row along an axis.";
        case ProMeshTool::Solidify: return "Give the mesh wall thickness (closed shell).";
        case ProMeshTool::Boolean: return "Combine with another selected ProMesh actor (union / difference / intersect).";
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
        case ProMeshTool::Bevel: return Icon::PmBevel;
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
        case ProMeshTool::TransformUV: return Icon::PmBoxUV;
        case ProMeshTool::Smooth: return Icon::PmSmoothShading;
        case ProMeshTool::Flat: return Icon::PmFlatShading;
        case ProMeshTool::LoopCut: return Icon::LandscapeCellGrid;
        case ProMeshTool::Bridge: return Icon::StaticMesh;
        case ProMeshTool::Mirror: return Icon::Refresh;
        case ProMeshTool::Array: return Icon::LandscapeComponentGrid;
        case ProMeshTool::Solidify: return Icon::Cube;
        case ProMeshTool::Boolean: return Icon::Focus;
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

Icon PrimIcon(ProMesh::PrimitiveKind kind) {
    using K = ProMesh::PrimitiveKind;
    switch (kind) {
        case K::Box: return Icon::Cube;
        case K::Plane: return Icon::Plane;
        case K::Cylinder: return Icon::StaticMesh;
        case K::Sphere: return Icon::Dot;
        case K::Cone: return Icon::LandscapeFlatten;
        case K::Torus: return Icon::Refresh;
        case K::Capsule: return Icon::Dot;
        case K::Prism: return Icon::StaticMesh;
        case K::Stairs: return Icon::PmPrimStairs;
        case K::Ramp: return Icon::PmPrimRamp;
        case K::Arch: return Icon::PmPrimArch;
        case K::Doorway: return Icon::PmPrimArch;
        case K::Window: return Icon::Plane;
        case K::Wall: return Icon::Cube;
        case K::Slab: return Icon::Cube;
        case K::CustomPolygon: return Icon::LandscapeComponentGrid;
        case K::Empty: return Icon::Plane;
        case K::Count: return Icon::Cube;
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
    // Selected parametric primitive's shape properties are available in every
    // category, above the category content.
    DrawParametricProps(ui, content, cy);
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

    // Grow / Shrink / Linked / Inner — quick selection-set ops (all categories).
    ui.Panel({body.x, y, body.w, rowH + 4.0f}, t.surface2);
    const f32 qw = (body.w - pad * 2.0f - 6.0f * 3.0f) / 4.0f;
    struct QuickOp {
        const char* id;
        const char* label;
        const char* tip;
        ProMeshSelectOp op;
    };
    const QuickOp quick[] = {
        {"pm.sel.grow", "Grow", "Grow the selection by one ring of neighbours.", ProMeshSelectOp::Grow},
        {"pm.sel.shrink", "Shrink", "Shrink the selection by one ring.", ProMeshSelectOp::Shrink},
        {"pm.sel.linked", "Linked", "Select the whole connected island.", ProMeshSelectOp::Linked},
        {"pm.sel.inner", "Inner", "Fill the region enclosed by the current selection.",
         ProMeshSelectOp::Inner}};
    for (int i = 0; i < 4; ++i) {
        const Rect r{body.x + pad + (qw + 6.0f) * i, y + 2.0f, qw, rowH};
        if (ui.Button(Slate::Context::ID(quick[i].id), r, quick[i].label)) m_selectOp = quick[i].op;
        ui.Tooltip(Slate::Context::ID(std::string(quick[i].id) + ".tip"), r, quick[i].tip);
    }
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
            m_toolActive = false;  // never auto-select a tool; wait for a click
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
    const bool on = m_toolActive && m_tool == tool;
    const Color ic = on ? Color::RGB(255, 255, 255) : ui.theme().textDim;
    const bool clicked = ui.IconTextButton(
        Slate::Context::ID(std::string("pm.tool.") + ToolName(tool)), r, ToolIcon(tool),
        ToolShort(tool), ic, on, 18.0f);
    if (clicked) {
        m_tool = tool;
        m_toolActive = true;  // an explicit click is what activates a tool
        m_enterTool = true;  // EditorScreen decides if this tool enters a confirm mode
        m_enterToolWhich = tool;
    }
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
    if (!m_toolActive) return;  // nothing selected -> no params, no Apply button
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
    } else if (m_tool == ProMeshTool::Bevel) {
        rowLabel("Amount", "bevel");
        Slate::SpinBoxOptions o;
        o.min = 0.0;
        o.delta = 0.01;
        o.suffix = " m";
        ui.SpinBox(Slate::Context::ID("pm.tool.bevel.amt"), {fieldX, y, fieldW, kRow}, m_bevel, o);
        y += kRow + 4.0f;
        rowLabel("Segments", "bevelseg");
        f32 segf = static_cast<f32>(m_bevelSegments);
        Slate::SpinBoxOptions so;
        so.min = 1.0;
        so.max = 32.0;
        so.delta = 1.0;
        so.speed = 0.15;
        so.minFractionalDigits = 0;
        so.maxFractionalDigits = 0;
        if (ui.SpinBox(Slate::Context::ID("pm.tool.bevel.seg"), {fieldX, y, fieldW, kRow}, segf, so)
                .changed) {
            m_bevelSegments = static_cast<u32>(std::lround(std::clamp(segf, 1.0f, 32.0f)));
        }
        y += kRow + 4.0f;
        ui.LabelIn({body.x + 12.0f, y + 2.0f, body.w - 24.0f, kRow},
                   "Select edges to bevel. Segments > 1 rounds the edge.", t.textDim);
        y += kRow;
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
    } else if (m_tool == ProMeshTool::TransformUV) {
        rowLabel("Offset U", "uvoffu");
        Slate::SpinBoxOptions uo;
        uo.delta = 0.01;
        ui.SpinBox(Slate::Context::ID("pm.tool.uv.offu"), {fieldX, y, fieldW, kRow}, m_uvOffX, uo);
        y += kRow + 4.0f;
        rowLabel("Offset V", "uvoffv");
        ui.SpinBox(Slate::Context::ID("pm.tool.uv.offv"), {fieldX, y, fieldW, kRow}, m_uvOffY, uo);
        y += kRow + 4.0f;
        rowLabel("Scale", "uvtscale");
        Slate::SpinBoxOptions so;
        so.min = 0.01;
        so.delta = 0.05;
        ui.SpinBox(Slate::Context::ID("pm.tool.uv.tscale"), {fieldX, y, fieldW, kRow}, m_uvScale, so);
        y += kRow + 4.0f;
        rowLabel("Rotation", "uvtrot");
        Slate::SpinBoxOptions ro;
        ro.delta = 1.0;
        ro.suffix = " deg";
        ui.SpinBox(Slate::Context::ID("pm.tool.uv.trot"), {fieldX, y, fieldW, kRow}, m_uvRot, ro);
        y += kRow + 4.0f;
    } else if (m_tool == ProMeshTool::LoopCut) {
        rowLabel("Cuts", "loopcuts");
        f32 cf = static_cast<f32>(m_loopCuts);
        Slate::SpinBoxOptions co;
        co.min = 1.0;
        co.max = 32.0;
        co.delta = 1.0;
        co.speed = 0.15;
        co.minFractionalDigits = 0;
        co.maxFractionalDigits = 0;
        if (ui.SpinBox(Slate::Context::ID("pm.tool.loop.cuts"), {fieldX, y, fieldW, kRow}, cf, co)
                .changed)
            m_loopCuts = static_cast<u32>(std::lround(std::clamp(cf, 1.0f, 32.0f)));
        y += kRow + 4.0f;
        if (m_loopCuts == 1) {
            rowLabel("Position", "looppos");
            Slate::SpinBoxOptions po;
            po.min = 0.02;
            po.max = 0.98;
            po.delta = 0.01;
            ui.SpinBox(Slate::Context::ID("pm.tool.loop.pos"), {fieldX, y, fieldW, kRow}, m_loopPos, po);
            y += kRow + 4.0f;
        }
        ui.LabelIn({body.x + 12.0f, y + 2.0f, body.w - 24.0f, kRow},
                   "Edge mode: pick an edge, apply to cut across its quad ring.", t.textDim);
        y += kRow;
    } else if (m_tool == ProMeshTool::Mirror) {
        rowLabel("Axis", "miraxis");
        const f32 segW = (fieldW - 12.0f) / 3.0f;
        const char* an[3] = {"X", "Y", "Z"};
        const char* aid[3] = {"pm.mir.x", "pm.mir.y", "pm.mir.z"};
        for (int s = 0; s < 3; ++s) {
            const Rect r{fieldX + static_cast<f32>(s) * (segW + 6.0f), y, segW, kRow};
            if (ui.Selectable(Slate::Context::ID(aid[s]), r, an[s], m_mirrorAxis == s))
                m_mirrorAxis = s;
        }
        y += kRow + 4.0f;
        ui.Checkbox(Slate::Context::ID("pm.mir.weld"), {body.x + 12.0f, y, body.w - 24.0f, kRow},
                    "Weld Seam", m_mirrorWeld);
        y += kRow + 4.0f;
        ui.LabelIn({body.x + 12.0f, y + 2.0f, body.w - 24.0f, kRow},
                   "Mirrors the whole mesh across the local origin.", t.textDim);
        y += kRow;
    } else if (m_tool == ProMeshTool::Array) {
        rowLabel("Count", "arrcount");
        f32 nf = static_cast<f32>(m_arrayCount);
        Slate::SpinBoxOptions no;
        no.min = 2.0;
        no.max = 64.0;
        no.delta = 1.0;
        no.speed = 0.15;
        no.minFractionalDigits = 0;
        no.maxFractionalDigits = 0;
        if (ui.SpinBox(Slate::Context::ID("pm.tool.arr.count"), {fieldX, y, fieldW, kRow}, nf, no)
                .changed)
            m_arrayCount = static_cast<u32>(std::lround(std::clamp(nf, 2.0f, 64.0f)));
        y += kRow + 4.0f;
        rowLabel("Axis", "arraxis");
        const f32 segW = (fieldW - 12.0f) / 3.0f;
        const char* an[3] = {"X", "Y", "Z"};
        const char* aid[3] = {"pm.arr.x", "pm.arr.y", "pm.arr.z"};
        for (int s = 0; s < 3; ++s) {
            const Rect r{fieldX + static_cast<f32>(s) * (segW + 6.0f), y, segW, kRow};
            if (ui.Selectable(Slate::Context::ID(aid[s]), r, an[s], m_arrayAxis == s))
                m_arrayAxis = s;
        }
        y += kRow + 4.0f;
        rowLabel("Spacing", "arrspace");
        Slate::SpinBoxOptions po;
        po.delta = 0.05;
        po.suffix = " m";
        ui.SpinBox(Slate::Context::ID("pm.tool.arr.space"), {fieldX, y, fieldW, kRow}, m_arraySpacing, po);
        y += kRow + 4.0f;
    } else if (m_tool == ProMeshTool::Solidify) {
        rowLabel("Thickness", "solid");
        Slate::SpinBoxOptions o;
        o.min = 0.001;
        o.delta = 0.01;
        o.suffix = " m";
        ui.SpinBox(Slate::Context::ID("pm.tool.solid.thk"), {fieldX, y, fieldW, kRow}, m_solidify, o);
        y += kRow + 4.0f;
    } else if (m_tool == ProMeshTool::Boolean) {
        rowLabel("Operation", "boolop");
        const f32 segW = (fieldW - 12.0f) / 3.0f;
        const char* bn[3] = {"Union", "Diff", "Inter"};
        const char* bid[3] = {"pm.bool.u", "pm.bool.d", "pm.bool.i"};
        for (int s = 0; s < 3; ++s) {
            const Rect r{fieldX + static_cast<f32>(s) * (segW + 6.0f), y, segW, kRow};
            if (ui.Selectable(Slate::Context::ID(bid[s]), r, bn[s], m_boolOp == s)) m_boolOp = s;
        }
        y += kRow + 4.0f;
        ui.LabelIn({body.x + 12.0f, y + 2.0f, body.w - 24.0f, kRow * 2.0f},
                   "Select this actor plus one other ProMesh actor, then apply.", t.textDim);
        y += kRow + 12.0f;
    } else if (m_tool == ProMeshTool::Bridge) {
        ui.LabelIn({body.x + 12.0f, y + 2.0f, body.w - 24.0f, kRow * 2.0f},
                   "Face mode: select exactly two faces of equal corner count.", t.textDim);
        y += kRow + 12.0f;
    }

    // Mode-driven tools (Extrude) confirm in the viewport via the Done / Cancel
    // bar instead of an inline Apply button.
    if (m_tool == ProMeshTool::Extrude) {
        ui.LabelIn({body.x + 12.0f, y + 4.0f, body.w - 24.0f, kRow * 2.0f},
                   m_toolModeActive ? "Pick faces in the viewport, then Done."
                                    : "Click Extrude, then pick faces to extrude.",
                   t.textDim);
        y += kRow + 12.0f;
        return;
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
    static constexpr ProMeshTool kTools[] = {
        ProMeshTool::Extrude,  ProMeshTool::Inset,       ProMeshTool::Bevel,
        ProMeshTool::LoopCut,  ProMeshTool::Bridge,      ProMeshTool::Duplicate,
        ProMeshTool::DeleteFaces, ProMeshTool::Weld,     ProMeshTool::Boolean};
    DrawToolGrid(ui, body, y, kTools, static_cast<int>(std::size(kTools)));
    DrawActiveToolParams(ui, body, y);
}

void ProMeshPanel::DrawMesh(Slate::Context& ui, const Rect& body, f32& y) {
    static constexpr ProMeshTool kTools[] = {
        ProMeshTool::Subdivide, ProMeshTool::Triangulate, ProMeshTool::FillHoles,
        ProMeshTool::Mirror,    ProMeshTool::Array,       ProMeshTool::Solidify,
        ProMeshTool::Cleanup};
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
    static constexpr ProMeshTool kTools[] = {ProMeshTool::BoxUV, ProMeshTool::TransformUV};
    DrawToolGrid(ui, body, y, kTools, static_cast<int>(std::size(kTools)));
    DrawActiveToolParams(ui, body, y);
}

void ProMeshPanel::DrawCreate(Slate::Context& ui, const Rect& body, f32& y) {
    Slate::Theme& t = ui.theme();

    ui.LabelIn({body.x + 12.0f, y + 4.0f, body.w - 24.0f, 20.0f}, "Primitives", t.textDim);
    y += 26.0f;

    // A grid of primitives (no dropdown, no dimensions). Clicking one arms
    // interactive placement: EditorScreen then drops it where the user clicks
    // in the viewport, with Accept / Cancel shown there.
    static const ProMesh::PrimitiveKind kKinds[] = {
        ProMesh::PrimitiveKind::Box,      ProMesh::PrimitiveKind::Sphere,
        ProMesh::PrimitiveKind::Cylinder, ProMesh::PrimitiveKind::Cone,
        ProMesh::PrimitiveKind::Plane,    ProMesh::PrimitiveKind::Torus,
        ProMesh::PrimitiveKind::Capsule,  ProMesh::PrimitiveKind::Prism,
        ProMesh::PrimitiveKind::Stairs,   ProMesh::PrimitiveKind::Ramp,
        ProMesh::PrimitiveKind::Arch,     ProMesh::PrimitiveKind::Doorway,
        ProMesh::PrimitiveKind::Window,   ProMesh::PrimitiveKind::Wall,
        ProMesh::PrimitiveKind::Slab,
    };
    const f32 pad = 8.0f, gap = 6.0f;
    const int cols = 2;
    const f32 cellW = (body.w - pad * 2.0f - gap * (cols - 1)) / static_cast<f32>(cols);
    const int count = static_cast<int>(std::size(kKinds));
    for (int i = 0; i < count; ++i) {
        const ProMesh::PrimitiveKind kind = kKinds[i];
        const int col = i % cols, rowi = i / cols;
        const Rect r{body.x + pad + static_cast<f32>(col) * (cellW + gap),
                     y + static_cast<f32>(rowi) * (kToolCellH + gap), cellW, kToolCellH};
        const bool on = m_placingActive && m_primitive == kind;
        const Color ic = on ? Color::RGB(255, 255, 255) : t.textDim;
        if (ui.IconTextButton(
                Slate::Context::ID(std::string("pm.prim.") + ProMesh::PrimitiveName(kind)), r,
                PrimIcon(kind), ProMesh::PrimitiveName(kind), ic, on, 18.0f)) {
            m_primitive = kind;
            m_params = ProMesh::DefaultPrimitiveParams(kind);
            m_armPlace = true;
        }
        ui.Tooltip(Slate::Context::ID(std::string("pm.prim.tip.") + ProMesh::PrimitiveName(kind)), r,
                   std::string(ProMesh::PrimitiveName(kind)) + "\n" +
                       ProMesh::PrimitiveDescription(kind));
    }
    const int rows = (count + cols - 1) / cols;
    y += static_cast<f32>(rows) * (kToolCellH + gap) + 8.0f;

    ui.LabelIn({body.x + 12.0f, y, body.w - 24.0f, 20.0f},
               m_placingActive ? "Click in the viewport to place it." : "Pick a primitive to place.",
               m_placingActive ? t.text : t.textDim);
    y += 26.0f;
}

void ProMeshPanel::SetParametricTarget(bool has, ProMesh::PrimitiveKind kind,
                                       const ProMesh::PrimitiveParams& params, u64 stamp) {
    m_hasParametric = has;
    if (!has) {
        m_paramStamp = 0;
        return;
    }
    m_paramKind = kind;
    // Re-sync the edit buffer only when the target (or its kind) changes, so an
    // in-progress spin-box edit is not overwritten by the value we just applied.
    if (stamp != m_paramStamp) {
        m_paramStamp = stamp;
        m_paramEdit = params;
        m_paramDirty = false;
    }
}

void ProMeshPanel::DrawParametricProps(Slate::Context& ui, const Rect& body, f32& y) {
    if (!m_hasParametric) return;
    Slate::Theme& t = ui.theme();

    y += 6.0f;
    if (!Section(ui, body, y, "primprops",
                 (std::string(ProMesh::PrimitiveName(m_paramKind)) + " Properties").c_str(),
                 m_openPrimProps)) {
        return;
    }
    y += 4.0f;

    const f32 labelW = 104.0f;
    const f32 fieldX = body.x + 12.0f + labelW + 8.0f;
    const f32 fieldW = std::max(body.w - (fieldX - body.x) - 12.0f, 48.0f);
    ProMesh::PrimitiveParams& p = m_paramEdit;

    auto label = [&](std::string_view s) {
        ui.LabelIn({body.x + 12.0f, y, labelW, kRow}, s, t.textDim);
    };
    // Metric length field.
    auto len = [&](const char* id, std::string_view name, f32& value, f64 lo) {
        label(name);
        Slate::SpinBoxOptions o;
        o.min = lo;
        o.delta = 0.01;
        o.speed = 0.01;
        o.suffix = " m";
        if (ui.SpinBox(Slate::Context::ID(id), {fieldX, y, fieldW, kRow}, value, o).changed)
            m_paramDirty = true;
        y += kRow + 4.0f;
    };
    // Integer count field (edited through a float mirror).
    auto count = [&](const char* id, std::string_view name, u32& value, int lo, int hi) {
        label(name);
        f32 f = static_cast<f32>(value);
        Slate::SpinBoxOptions o;
        o.min = static_cast<f64>(lo);
        o.max = static_cast<f64>(hi);
        o.delta = 1.0;
        o.speed = 0.15;
        o.minFractionalDigits = 0;
        o.maxFractionalDigits = 0;
        if (ui.SpinBox(Slate::Context::ID(id), {fieldX, y, fieldW, kRow}, f, o).changed) {
            value = static_cast<u32>(std::lround(std::clamp<f32>(f, static_cast<f32>(lo),
                                                                static_cast<f32>(hi))));
            m_paramDirty = true;
        }
        y += kRow + 4.0f;
    };
    auto deg = [&](const char* id, std::string_view name, f32& value, f64 lo, f64 hi) {
        label(name);
        Slate::SpinBoxOptions o;
        o.min = lo;
        o.max = hi;
        o.delta = 1.0;
        o.suffix = " deg";
        if (ui.SpinBox(Slate::Context::ID(id), {fieldX, y, fieldW, kRow}, value, o).changed)
            m_paramDirty = true;
        y += kRow + 4.0f;
    };
    auto check = [&](const char* id, std::string_view name, bool& value) {
        if (ui.Checkbox(Slate::Context::ID(id), {body.x + 12.0f, y, body.w - 24.0f, kRow}, name,
                        value))
            m_paramDirty = true;
        y += kRow + 4.0f;
    };

    using K = ProMesh::PrimitiveKind;
    switch (m_paramKind) {
        case K::Box:
            len("pm.pp.w", "Width", p.width, 0.01);
            len("pm.pp.h", "Height", p.height, 0.01);
            len("pm.pp.d", "Depth", p.depth, 0.01);
            count("pm.pp.sx", "Subdivisions X", p.subdivisionsX, 1, 64);
            count("pm.pp.sy", "Subdivisions Y", p.subdivisionsY, 1, 64);
            count("pm.pp.sz", "Subdivisions Z", p.subdivisionsZ, 1, 64);
            break;
        case K::Plane:
            len("pm.pp.w", "Width", p.width, 0.01);
            len("pm.pp.d", "Depth", p.depth, 0.01);
            count("pm.pp.sx", "Subdivisions X", p.subdivisionsX, 1, 128);
            count("pm.pp.sz", "Subdivisions Z", p.subdivisionsZ, 1, 128);
            break;
        case K::Cylinder:
            len("pm.pp.r", "Radius", p.radius, 0.01);
            len("pm.pp.h", "Height", p.height, 0.01);
            count("pm.pp.sd", "Sides", p.sides, 3, 256);
            count("pm.pp.sg", "Height Segments", p.segments, 1, 128);
            check("pm.pp.cap", "Caps", p.caps);
            break;
        case K::Sphere:
            len("pm.pp.r", "Radius", p.radius, 0.01);
            count("pm.pp.sd", "Sides", p.sides, 3, 256);
            count("pm.pp.rg", "Rings", p.rings, 2, 256);
            deg("pm.pp.ar", "Arc (180=full)", p.angularRange, 1.0, 180.0);
            break;
        case K::Cone:
            len("pm.pp.r", "Base Radius", p.radius, 0.01);
            len("pm.pp.tr", "Top Radius", p.topRadius, 0.0);
            len("pm.pp.h", "Height", p.height, 0.01);
            count("pm.pp.sd", "Sides", p.sides, 3, 256);
            count("pm.pp.sg", "Height Segments", p.segments, 1, 128);
            check("pm.pp.cap", "Caps", p.caps);
            break;
        case K::Torus:
            len("pm.pp.mr", "Major Radius", p.majorRadius, 0.01);
            len("pm.pp.nr", "Minor Radius", p.minorRadius, 0.01);
            count("pm.pp.sd", "Sides", p.sides, 3, 256);
            count("pm.pp.rg", "Rings", p.rings, 3, 256);
            deg("pm.pp.ar", "Arc (360=full)", p.angularRange, 1.0, 360.0);
            break;
        case K::Capsule:
            len("pm.pp.r", "Radius", p.radius, 0.01);
            len("pm.pp.h", "Height", p.height, 0.01);
            count("pm.pp.sd", "Sides", p.sides, 3, 256);
            count("pm.pp.rg", "Cap Rings", p.rings, 2, 128);
            break;
        case K::Prism:
            len("pm.pp.r", "Radius", p.radius, 0.01);
            len("pm.pp.h", "Height", p.height, 0.01);
            count("pm.pp.sd", "Sides", p.sides, 3, 64);
            break;
        case K::Stairs: {
            len("pm.pp.w", "Width", p.width, 0.01);
            len("pm.pp.h", "Total Height", p.height, 0.01);
            len("pm.pp.d", "Run / Length", p.depth, 0.01);
            // Construction style: a two-button segmented control.
            label("Style");
            {
                const f32 segW = (fieldW - 6.0f) * 0.5f;
                const char* names[2] = {"Closed", "Open"};
                const char* ids[2] = {"pm.pp.styC", "pm.pp.styO"};
                for (u32 s = 0; s < 2; ++s) {
                    const Rect r{fieldX + static_cast<f32>(s) * (segW + 6.0f), y, segW, kRow};
                    if (ui.Selectable(Slate::Context::ID(ids[s]), r, names[s],
                                      p.stairStyle == s) &&
                        p.stairStyle != s) {
                        p.stairStyle = s;
                        m_paramDirty = true;
                    }
                }
                y += kRow + 4.0f;
            }
            if (p.stairStyle == 1) len("pm.pp.ts", "Tread Thickness", p.thickness, 0.01);
            check("pm.pp.auto", "Auto Step Count", p.autoStepCount);
            if (p.autoStepCount) {
                len("pm.pp.tr", "Step Depth", p.tread, 0.02);
                ProMesh::PrimitiveParams derived = p;
                ProMesh::ApplyPrimitiveDerivations(K::Stairs, derived);
                label("Steps");
                ui.LabelIn({fieldX, y, fieldW, kRow}, std::to_string(derived.steps), t.text);
                y += kRow + 4.0f;
            } else {
                count("pm.pp.st", "Step Count", p.steps, 1, 256);
            }
            break;
        }
        case K::Ramp:
            len("pm.pp.w", "Width", p.width, 0.01);
            len("pm.pp.h", "Height", p.height, 0.01);
            len("pm.pp.d", "Length", p.depth, 0.01);
            break;
        case K::Arch:
            len("pm.pp.r", "Radius", p.radius, 0.01);
            len("pm.pp.th", "Wall Thickness", p.thickness, 0.01);
            len("pm.pp.d", "Depth", p.depth, 0.01);
            deg("pm.pp.ar", "Angular Range", p.angularRange, 1.0, 359.0);
            len("pm.pp.lg", "Leg Height", p.legHeight, 0.0);
            count("pm.pp.sg", "Segments", p.segments, 2, 128);
            break;
        case K::Doorway:
            len("pm.pp.w", "Opening Width", p.width, 0.01);
            len("pm.pp.h", "Total Height", p.height, 0.01);
            len("pm.pp.d", "Wall Depth", p.depth, 0.01);
            len("pm.pp.hh", "Header Height", p.headerHeight, 0.0);
            break;
        case K::Window:
            len("pm.pp.w", "Opening Width", p.width, 0.01);
            len("pm.pp.h", "Opening Height", p.height, 0.01);
            len("pm.pp.d", "Wall Depth", p.depth, 0.01);
            count("pm.pp.mx", "Vertical Bars", p.mullionsX, 0, 16);
            count("pm.pp.my", "Horizontal Bars", p.mullionsY, 0, 16);
            len("pm.pp.sd", "Sill Projection", p.sillDepth, 0.0);
            break;
        case K::Wall:
            len("pm.pp.w", "Length", p.width, 0.01);
            len("pm.pp.h", "Height", p.height, 0.01);
            len("pm.pp.d", "Thickness", p.depth, 0.01);
            break;
        case K::Slab:
            len("pm.pp.w", "Width", p.width, 0.01);
            len("pm.pp.d", "Depth", p.depth, 0.01);
            len("pm.pp.h", "Thickness", p.height, 0.01);
            break;
        default:
            ui.LabelIn({body.x + 12.0f, y, body.w - 24.0f, kRow},
                       "This primitive has no editable properties.", t.textDim);
            y += kRow + 4.0f;
            break;
    }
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
