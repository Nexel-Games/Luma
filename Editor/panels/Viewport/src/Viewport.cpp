#include "Luma/Profiling/Profiler.h"
#include <format>
#include "Luma/Editor/Panels/Viewport.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <unordered_set>

#include "Luma/Gizmo/TransformGizmo.h"
#include "Luma/Math/Math.h"
#include "Luma/Math/Transform.h"
#include "Luma/Scene/Components.h"
#include "Luma/Scene/Hierarchy.h"
#include "Luma/Slate/Icons.h"
#include "Luma/Slate/ViewportToolbar.h"

namespace Luma::Editor::Panels {

using Slate::Align;
using Slate::Color;
using Slate::Icon;

namespace {

// Shared viewport pill-toolbar widgets (also used by the Rig Builder viewport).
using Slate::ViewportToolbar::Clicked;
using Slate::ViewportToolbar::DropPill;
using Slate::ViewportToolbar::DropPillWidth;
using Slate::ViewportToolbar::IconToggle;
using Slate::ViewportToolbar::kIconBtnW;
using Slate::ViewportToolbar::kInset;
using Slate::ViewportToolbar::kPillH;
using Slate::ViewportToolbar::kPillIcon;
using Slate::ViewportToolbar::PillChrome;

std::string FormatStep(f32 v) {
    char buf[24];
    std::snprintf(buf, sizeof(buf), "%g", static_cast<double>(v));
    return buf;
}

Math::Vec3 OrbitOffset(f32 yaw, f32 pitch) {
    return {std::cos(pitch) * std::sin(yaw), std::sin(pitch), std::cos(pitch) * std::cos(yaw)};
}

}  // namespace

const char* ViewportPanel::ViewModeName(ViewMode mode) {
    switch (mode) {
        case ViewMode::Lit: return "Lit";
        case ViewMode::Unlit: return "Unlit";
        case ViewMode::LightingOnly: return "Lighting Only";
        case ViewMode::BaseColor: return "Base Color";
        case ViewMode::WorldNormal: return "World Normal";
        case ViewMode::Roughness: return "Roughness";
        case ViewMode::Metallic: return "Metallic";
        case ViewMode::IndirectLightingOnly: return "GI: Indirect Only";
        case ViewMode::ProbeCoverage: return "GI: Probe Coverage";
        case ViewMode::RadianceRepresentation: return "GI: Radiance";
        case ViewMode::GIUpdateRegions: return "GI: Update Regions";
        case ViewMode::TemporalHistory: return "GI: Temporal History";
        case ViewMode::PerformanceMetrics: return "GI: Performance";
    }
    return "Lit";
}

f32 ViewportPanel::CameraSpeedUnits(int setting) {
    static const f32 kSpeeds[8] = {0.5f, 1.0f, 2.0f, 4.0f, 8.0f, 16.0f, 32.0f, 64.0f};
    return kSpeeds[std::clamp(setting, 1, 8) - 1];
}

// --- Menus -----------------------------------------------------------------------

std::vector<Slate::MenuEntry> ViewportPanel::BuildCameraMenu(PanelContext& ctx) {
    Slate::MenuBuilder b;
    b.BeginSection("Field of View");
    struct Preset {
        const char* label;
        f32 degrees;
    };
    static const Preset kPresets[] = {
        {"Narrow (45)", 45.0f}, {"Default (52)", 51.57f}, {"Wide (75)", 75.0f},
        {"Ultra Wide (90)", 90.0f}};
    for (const Preset& p : kPresets) {
        const f32 rad = Math::Radians(p.degrees);
        Slate::MenuEntryOptions o;
        o.checked = std::fabs(m_settings.fovYRadians - rad) < 0.01f;
        b.AddEntry(p.label, Icon::None, [this, rad] { m_settings.fovYRadians = rad; }, o);
    }

    b.BeginSection("Camera");
    {
        Slate::MenuEntryOptions o;
        o.shortcut = "F";
        o.enabled = static_cast<bool>(ctx.onFocusEntity) && ctx.scene->IsValid(*ctx.selected);
        o.tooltip = "Frame the selected actor.";
        auto focus = ctx.onFocusEntity;
        const Entity sel = *ctx.selected;
        b.AddEntry("Frame Selected", Icon::Focus,
                   [focus, sel] {
                       if (focus) focus(sel);
                   },
                   o);
    }
    {
        Slate::MenuEntryOptions o;
        o.enabled = static_cast<bool>(ctx.onResetCamera);
        o.tooltip = "Return the camera to its default orbit around the origin.";
        auto reset = ctx.onResetCamera;
        b.AddEntry("Reset Camera", Icon::Reset,
                   [reset] {
                       if (reset) reset();
                   },
                   o);
    }
    return b.Build();
}

std::vector<Slate::MenuEntry> ViewportPanel::BuildViewModeMenu() {
    Slate::MenuBuilder b;
    auto mode = [&](ViewMode m, Slate::MenuIcon icon, const char* tip) {
        Slate::MenuEntryOptions o;
        o.checked = (m_settings.viewMode == m);
        o.tooltip = tip;
        b.AddEntry(ViewModeName(m), icon, [this, m] { m_settings.viewMode = m; }, o);
    };
    b.BeginSection("View Mode");
    mode(ViewMode::Lit, Slate::MenuIcon::Texture(m_icons.lit, Icon::Light),
         "Final lit image with post processing.");
    mode(ViewMode::Unlit, Slate::MenuIcon::Texture(m_icons.unlit, Icon::Sphere),
         "Base color only, without lighting.");
    mode(ViewMode::LightingOnly, Icon::Light,
         "Lighting on neutral grey surfaces (materials ignored).");
    b.BeginSection("Buffer Visualization");
    mode(ViewMode::BaseColor, Icon::Image, "G-buffer base color.");
    mode(ViewMode::WorldNormal, Icon::Image, "World-space normals (XYZ as RGB).");
    mode(ViewMode::Roughness, Icon::Image, "G-buffer roughness (black = smooth).");
    mode(ViewMode::Metallic, Icon::Image, "G-buffer metallic (white = metal).");
    b.BeginSection("Lumenite GI");
    mode(ViewMode::IndirectLightingOnly, Icon::Light, "Lumenite indirect diffuse illumination only.");
    mode(ViewMode::ProbeCoverage, Icon::Sphere, "Lumenite probe grid coverage (green = valid, red = excluded).");
    mode(ViewMode::RadianceRepresentation, Icon::Light, "Lumenite probe radiance field.");
    mode(ViewMode::GIUpdateRegions, Icon::Image, "Lumenite probe grid cells and update regions.");
    mode(ViewMode::TemporalHistory, Icon::Image, "Lumenite temporal and screen-space bounce history.");
    mode(ViewMode::PerformanceMetrics, Icon::Image, "Lumenite GI probe density / cost heatmap.");
    return b.Build();
}

std::vector<Slate::MenuEntry> ViewportPanel::BuildShowMenu() {
    Slate::MenuBuilder b;
    auto flag = [&](const char* label, bool* value, const char* tip) {
        Slate::MenuEntryOptions o;
        o.checked = *value;
        o.tooltip = tip;
        b.AddEntry(label, Icon::None, [value] { *value = !*value; }, o);
    };
    b.BeginSection("Show");
    flag("Grid", &m_settings.showGrid, "The ground reference grid.");
    flag("Stats", &m_settings.showStats, "Frame time and FPS in the viewport corner.");
    b.BeginSection("Physics Debug");
    flag("Collision Shapes", &m_settings.showPhysicsColliders,
         "Wireframes for CRXSH colliders, character capsules, vehicle wheels and suspension.");
    flag("Deformable Points & Edges", &m_settings.showPhysicsDeformables,
         "Cloth and soft-body simulation points and structural surface edges.");
    b.BeginSection("Navigation Debug");
    flag("Navigation", &m_settings.showNavigation,
         "Generated navigation cells: green walkable and red blocked.");
    b.BeginSection("Post Processing");
    flag("Bloom", &m_settings.showBloom, "Scene bloom (from the active post-process volume).");
    flag("Eye Adaptation", &m_settings.showEyeAdaptation,
         "Automatic exposure (from the active post-process volume).");
    return b.Build();
}

// kind: 0 = location, 1 = rotation, 2 = scale (Unreal's default grid lists;
// location converted from Unreal centimeters to Luma meters).
std::vector<Slate::MenuEntry> ViewportPanel::BuildSnapMenu(PanelContext& ctx, int kind) {
    GizmoSnap& snap = ctx.gizmo->Snap();
    static const f32 kLocation[] = {0.01f, 0.05f, 0.1f, 0.5f, 1.0f, 5.0f, 10.0f, 50.0f};
    static const f32 kRotation[] = {5.0f, 10.0f, 15.0f, 30.0f, 45.0f, 60.0f, 90.0f, 120.0f};
    static const f32 kScale[] = {1.0f, 0.5f, 0.25f, 0.125f, 0.1f, 0.0625f};
    const f32* values = kind == 0 ? kLocation : (kind == 1 ? kRotation : kScale);
    const int count = kind == 2 ? 6 : 8;
    bool* enabled = kind == 0 ? &snap.translate : (kind == 1 ? &snap.rotate : &snap.scale);
    f32* step = kind == 0 ? &snap.translateStep
                          : (kind == 1 ? &snap.rotateStepDeg : &snap.scaleStep);

    Slate::MenuBuilder b;
    b.BeginSection(kind == 0 ? "Location Grid (m)"
                             : (kind == 1 ? "Rotation Grid (degrees)" : "Scale Grid"));
    for (int i = 0; i < count; ++i) {
        const f32 v = values[i];
        Slate::MenuEntryOptions o;
        o.checked = std::fabs(*step - v) < 1e-5f;
        b.AddEntry(FormatStep(v), Icon::None,
                   [step, enabled, v] {
                       *step = v;
                       *enabled = true;  // picking a size turns snapping on
                   },
                   o);
    }
    b.BeginSection();
    {
        Slate::MenuEntryOptions o;
        o.checked = *enabled;
        b.AddEntry("Snapping Enabled", Icon::None, [enabled] { *enabled = !*enabled; }, o);
    }
    return b.Build();
}

std::vector<Slate::MenuEntry> ViewportPanel::BuildCameraSpeedMenu() {
    Slate::MenuBuilder b;
    b.BeginSection("Camera Speed");
    for (int s = 1; s <= 8; ++s) {
        char label[40];
        std::snprintf(label, sizeof(label), "%d   (%g m/s)", s,
                      static_cast<double>(CameraSpeedUnits(s)));
        Slate::MenuEntryOptions o;
        o.checked = m_settings.cameraSpeed == s;
        b.AddEntry(label, Icon::None, [this, s] { m_settings.cameraSpeed = s; }, o);
    }
    return b.Build();
}

std::vector<Slate::MenuEntry> ViewportPanel::BuildProMeshSelectMenu(PanelContext& ctx) {
    Slate::MenuBuilder b;
    auto op = ctx.onProMeshSelectOp;
    const bool hasSel = ctx.proMeshHasSelection;
    auto entry = [&](const char* label, Icon icon, int code, const char* tip, bool enabled) {
        Slate::MenuEntryOptions o;
        o.tooltip = tip;
        o.enabled = enabled && static_cast<bool>(op);
        b.AddEntry(label, icon, [op, code] {
            if (op) op(code);
        }, o);
    };
    b.BeginSection("Grow / Shrink");
    entry("Grow Selection", Icon::None, 0, "Add one ring of neighbouring elements.", hasSel);
    entry("Shrink Selection", Icon::None, 1, "Remove the selection's outer ring.", hasSel);
    b.BeginSection("Region");
    entry("Select Linked", Icon::None, 2, "Select the whole connected island.", hasSel);
    entry("Select Inner Faces", Icon::None, 3, "Fill the region enclosed by the selection.",
          hasSel);
    b.BeginSection("Face Loop");
    entry("Select Loop along X", Icon::None, 4, "Extend the selected faces into a strip along X.",
          hasSel);
    entry("Select Loop along Y", Icon::None, 5, "Extend the selected faces into a strip along Y.",
          hasSel);
    entry("Select Loop along Z", Icon::None, 6, "Extend the selected faces into a strip along Z.",
          hasSel);
    return b.Build();
}

// --- Toolbars ----------------------------------------------------------------------

Slate::Rect ViewportPanel::DrawToolbar(Slate::Context& ui, const Slate::Rect& body,
                                       PanelContext& ctx) {
    f32 x = body.x + kInset;
    const f32 y = body.y + kInset;

    const u64 camId = Slate::Context::ID("vp.camera");
    const char* camLabel = "Perspective";
    const Slate::Rect camR{x, y, DropPillWidth(ui, camLabel, kPillIcon), kPillH};
    if (DropPill(ui, camId, camR, m_icons.perspective, Icon::Camera, camLabel,
                 ui.IsMenuOpen(camId))) {
        ui.OpenMenuBelow(camId, camR, BuildCameraMenu(ctx));
    }
    ui.Tooltip(camId ^ 0x71Full, camR, "Camera\nField of view, Frame Selected and Reset Camera.");
    x = camR.Right() + 4.0f;

    const u64 modeId = Slate::Context::ID("vp.viewmode");
    const char* modeLabel = ViewModeName(m_settings.viewMode);
    const TextureHandle modeTex =
        m_settings.viewMode == ViewMode::Lit
            ? m_icons.lit
            : (m_settings.viewMode == ViewMode::Unlit ? m_icons.unlit : 0);
    const Slate::Rect modeR{x, y, DropPillWidth(ui, modeLabel, kPillIcon), kPillH};
    if (DropPill(ui, modeId, modeR, modeTex, Icon::Light, modeLabel, ui.IsMenuOpen(modeId))) {
        ui.OpenMenuBelow(modeId, modeR, BuildViewModeMenu());
    }
    ui.Tooltip(modeId ^ 0x71Full, modeR,
               "View Mode\nRender the viewport Lit, Unlit, Lighting Only, or as a "
               "G-buffer visualization (Base Color, World Normal, Roughness, Metallic).");
    x = modeR.Right() + 4.0f;

    const u64 showId = Slate::Context::ID("vp.show");
    const Slate::Rect showR{x, y, DropPillWidth(ui, "Show", kPillIcon), kPillH};
    if (DropPill(ui, showId, showR, m_icons.show, Icon::Eye, "Show", ui.IsMenuOpen(showId))) {
        ui.OpenMenuBelow(showId, showR, BuildShowMenu());
    }
    ui.Tooltip(showId ^ 0x71Full, showR,
               "Show\nToggle the grid, stats and post-process effects in this viewport.");
    return {camR.x, camR.y, showR.Right() - camR.x, kPillH};
}

Slate::Rect ViewportPanel::DrawTransformToolbar(Slate::Context& ui, const Slate::Rect& body,
                                                const Slate::Rect& left, PanelContext& ctx) {
    TransformGizmo& gizmo = *ctx.gizmo;
    const GizmoSnap& snap = gizmo.Snap();
    const std::string snapLabels[3] = {FormatStep(snap.translateStep),
                                       FormatStep(snap.rotateStepDeg),
                                       FormatStep(snap.scaleStep)};
    const std::string speedLabel = std::to_string(m_settings.cameraSpeed);
    constexpr f32 kGroupGap = 6.0f;
    f32 snapW[3];
    f32 total = kIconBtnW * 3.0f + 4.0f + kGroupGap + kIconBtnW + 4.0f;  // tools + space
    for (int i = 0; i < 3; ++i) {
        snapW[i] = DropPillWidth(ui, snapLabels[i], 0.0f);
        total += kGroupGap + kIconBtnW + snapW[i];
    }
    const f32 speedW = DropPillWidth(ui, speedLabel, kPillIcon);
    total += kGroupGap + speedW;

    f32 x = body.Right() - kInset - total;
    f32 y = body.y + kInset;
    if (x < left.Right() + 12.0f) {  // narrow viewport: second row
        x = std::max(body.x + kInset, body.Right() - kInset - total);
        y = left.Bottom() + 4.0f;
    }
    const f32 x0 = x;

    // [Translate][Rotate][Scale]
    const Slate::Rect tools{x, y, kIconBtnW * 3.0f + 4.0f, kPillH};
    PillChrome(ui, tools, false, false, Slate::Context::ID("vp.tools"));
    struct Tool {
        GizmoMode mode;
        TextureHandle tex;
        Icon fallback;
        const char* id;
    };
    const Tool kTools[3] = {{GizmoMode::Translate, m_icons.translate, Icon::Plus, "vp.t"},
                            {GizmoMode::Rotate, m_icons.rotate, Icon::Refresh, "vp.r"},
                            {GizmoMode::Scale, m_icons.scale, Icon::Cube, "vp.s"}};
    static const char* kToolTips[3] = {
        "Translate (W)\nMove the selected actor along an axis or plane.",
        "Rotate (E)\nRotate the selected actor around an axis.",
        "Scale (R)\nScale the selected actor along an axis, or uniformly from the center box."};
    for (int i = 0; i < 3; ++i) {
        const Slate::Rect r{x + 2.0f + kIconBtnW * static_cast<f32>(i), y, kIconBtnW, kPillH};
        if (IconToggle(ui, Slate::Context::ID(kTools[i].id), r, kTools[i].tex,
                       kTools[i].fallback, gizmo.Mode() == kTools[i].mode)) {
            gizmo.SetMode(kTools[i].mode);
        }
        ui.Tooltip(Slate::Context::ID(kTools[i].id) ^ 0x71Full, r, kToolTips[i]);
    }
    x = tools.Right() + kGroupGap;

    // World / Local
    {
        const bool local = gizmo.Space() == GizmoSpace::Local;
        const Slate::Rect r{x, y, kIconBtnW + 4.0f, kPillH};
        PillChrome(ui, r, false, false, Slate::Context::ID("vp.spacebg"));
        if (IconToggle(ui, Slate::Context::ID("vp.space"), r.Inset(2.0f, 0.0f),
                       local ? m_icons.localSpace : m_icons.worldSpace,
                       local ? Icon::Cube : Icon::Sphere, false)) {
            gizmo.SetSpace(local ? GizmoSpace::World : GizmoSpace::Local);
        }
        ui.Tooltip(Slate::Context::ID("tip.space"), r,
                   local ? "Coordinate System: Local\nHandles follow the actor's rotation. "
                           "Click for world space."
                         : "Coordinate System: World\nHandles align with the world axes. "
                           "Click for local space.");
        x = r.Right() + kGroupGap;
    }

    // Snapping: [toggle][value v] x3 (location / rotation / scale)
    const TextureHandle snapTex[3] = {m_icons.gridSnap, m_icons.rotate, m_icons.scale};
    const Icon snapFallback[3] = {Icon::Grip, Icon::Refresh, Icon::Cube};
    const char* snapIds[3] = {"vp.snap.t", "vp.snap.r", "vp.snap.s"};
    for (int i = 0; i < 3; ++i) {
        GizmoSnap& s = gizmo.Snap();
        bool* enabled = i == 0 ? &s.translate : (i == 1 ? &s.rotate : &s.scale);
        const Slate::Rect group{x, y, kIconBtnW + snapW[i], kPillH};
        const u64 valueId = Slate::Context::ID(snapIds[i]);
        PillChrome(ui, group, false, ui.IsMenuOpen(valueId), valueId ^ 0x55ull);
        if (IconToggle(ui, valueId ^ 0x1ull, {x, y, kIconBtnW, kPillH}, snapTex[i],
                       snapFallback[i], *enabled)) {
            *enabled = !*enabled;
        }
        static const char* kSnapTips[3] = {
            "Location Grid Snap\nSnap movement to the location grid. Click to toggle.",
            "Rotation Snap\nSnap rotation to fixed angle steps. Click to toggle.",
            "Scale Snap\nSnap scale to fixed increments. Click to toggle."};
        static const char* kSizeTips[3] = {
            "Location Grid Size\nGrid increment in meters.",
            "Rotation Snap Angle\nAngle increment in degrees.",
            "Scale Snap Increment\nScale increment per step."};
        ui.Tooltip(valueId ^ 0x71Aull, {x, y, kIconBtnW, kPillH}, kSnapTips[i]);
        const Slate::Rect valueR{x + kIconBtnW, y, snapW[i], kPillH};
        const bool hot = valueR.Contains(ui.mouse());
        if (Clicked(ui, valueId, valueR)) {
            ui.OpenMenuBelow(valueId, valueR, BuildSnapMenu(ctx, i));
        }
        ui.Tooltip(valueId ^ 0x71Bull, valueR, kSizeTips[i]);
        Slate::Theme& t = ui.theme();
        const Slate::Font& f = ui.uiFont();
        ui.drawList().AddText(f, {valueR.x + 6.0f, y + (kPillH - f.LineHeight()) * 0.5f},
                              snapLabels[i], *enabled ? t.text : t.textDim);
        Slate::DrawIcon(ui, {valueR.Right() - 19.0f, y + (kPillH - 14.0f) * 0.5f, 14.0f, 14.0f},
                        Icon::ChevronDown, hot ? t.text : t.textDim);
        x = group.Right() + kGroupGap;
    }

    // Camera speed
    const u64 speedId = Slate::Context::ID("vp.speed");
    const Slate::Rect speedR{x, y, speedW, kPillH};
    if (DropPill(ui, speedId, speedR, m_icons.cameraSpeed, Icon::Camera, speedLabel,
                 ui.IsMenuOpen(speedId), kPillIcon)) {
        ui.OpenMenuBelow(speedId, speedR, BuildCameraSpeedMenu());
    }
    ui.Tooltip(speedId ^ 0x71Full, speedR,
               "Camera Speed\nFly speed while holding the right mouse button (W/A/S/D/Q/E). "
               "Scroll while flying to change it.");
    return {x0, y, speedR.Right() - x0, kPillH};
}

void ViewportPanel::DrawStats(Slate::Context& ui, const Slate::Rect& body, f32 top) {
    const auto& stats = Profiling::Global().Average();
    if (!m_settings.showStats || !stats.frames) return;
    const auto& t = ui.theme();
    const auto& font = ui.monoFont();
    const auto& c = stats.counters;
    const std::string summary = std::format("{:.0f} FPS   Frame {:.2f}   CPU {:.2f}   GPU {:.2f} ms",
                                            stats.fps, stats.frameMs, stats.cpuMs, stats.gpuMs);
    const std::string geometry = std::format("{} draws   {} triangles   {} / {} instances culled",
                                             c.drawCalls, c.triangles, c.culledInstances, c.instances);
    const f32 line = font.LineHeight();
    const f32 w = std::min(body.w, std::max({font.Measure(summary).x, font.Measure(geometry).x, 560.0f}) + 16);
    const f32 h = std::min(body.Bottom() - top, (3 + std::max(stats.cpu.size(), stats.gpu.size())) * line + 12);
    if (h <= 0) return;
    const Slate::Rect box{body.Right() - w, top, w, h};
    ui.PushClip(box);
    ui.drawList().AddRectFilledRounded(box, t.surface0.WithAlpha(220), t.radius.sm);
    const f32 x = box.x + 8, y = top + 5;
    auto label = [&](f32 px, f32 py, const std::string& value) {
        ui.drawList().AddText(font, {px, py}, value, t.text);
    };
    label(x, y, summary);
    label(x, y + line, geometry);
    auto column = [&](f32 px, const char* heading, const std::vector<Profiling::Timing>& times) {
        label(px, y + line * 2, heading);
        f32 row = y + line * 3;
        for (const auto& timing : times) {
            label(px + timing.depth * 6, row, std::format("{} {:.2f}", timing.name, timing.ms));
            row += line;
        }
    };
    column(x, "CPU scopes (ms)", stats.cpu);
    column(x + w * 0.5f, "GPU passes (ms)", stats.gpu);
    ui.PopClip();
}

// --- Navigation (Unreal level-editor controls) ---------------------------------------

void ViewportPanel::Navigate(Slate::Context& ui, const Slate::Rect& body, PanelContext& ctx) {
    using Math::Vec3;
    // Play shows the game camera; the editor orbit/fly camera must not move
    // (and scroll must not resize the gizmo via camDistance) in the game view.
    if (ctx.playing) return;
    f32& yaw = *ctx.camYaw;
    f32& pitch = *ctx.camPitch;
    f32& dist = *ctx.camDistance;
    Vec3& target = *ctx.camTarget;
    const Slate::Vec2 d = ui.mouseDelta();
    constexpr f32 kLook = 0.0045f;
    const f32 dt = std::clamp(m_dt, 0.0f, 0.1f);
    const bool inView = body.Contains(ui.mouse());

    // Right mouse: look around in place + WASD/QE fly (only when the press
    // started inside the view).
    if (ui.mousePressed(1)) m_flying = inView;
    if (!ui.isMouseDown(1)) m_flying = false;
    if (m_flying) {
        const Vec3 eye = target + OrbitOffset(yaw, pitch) * dist;
        yaw -= d.x * kLook;
        pitch = std::clamp(pitch + d.y * kLook, -1.5f, 1.5f);
        const Vec3 offset = OrbitOffset(yaw, pitch);
        const Vec3 forward = offset * -1.0f;
        const Vec3 right = Math::Normalize(Math::Cross(forward, Vec3(0, 1, 0)));
        Vec3 move{0, 0, 0};
        if (ui.keyHeld(87)) move = move + forward;            // W
        if (ui.keyHeld(83)) move = move - forward;            // S
        if (ui.keyHeld(68)) move = move + right;              // D
        if (ui.keyHeld(65)) move = move - right;              // A
        if (ui.keyHeld(69)) move = move + Vec3(0, 1, 0);      // E
        if (ui.keyHeld(81)) move = move - Vec3(0, 1, 0);      // Q
        Vec3 newEye = eye;
        if (Math::Dot(move, move) > 0.0f) {
            newEye = eye + Math::Normalize(move) * (CameraSpeedUnits(m_settings.cameraSpeed) * dt);
        }
        target = newEye - offset * dist;  // eye stays put while looking
        if (ui.scrollDelta() != 0.0f) {
            m_settings.cameraSpeed =
                std::clamp(m_settings.cameraSpeed + (ui.scrollDelta() > 0.0f ? 1 : -1), 1, 8);
        }
        ui.RequestCursor(CursorShape::Arrow);
        return;
    }

    // Alt + left drag: orbit the pivot.
    if (ui.altDown() && ui.mousePressed(0) && inView) m_altOrbit = true;
    if (!ui.isMouseDown(0)) m_altOrbit = false;
    if (m_altOrbit) {
        yaw -= d.x * 0.01f;
        pitch = std::clamp(pitch + d.y * 0.01f, -1.5f, 1.5f);
        return;
    }

    // Middle drag: pan in the view plane.
    if (ui.isMouseDown(2) && inView) {
        const Vec3 forward = OrbitOffset(yaw, pitch) * -1.0f;
        const Vec3 right = Math::Normalize(Math::Cross(forward, Vec3(0, 1, 0)));
        const Vec3 up = Math::Cross(right, forward);
        const f32 k = dist * 0.0016f;
        target = target - right * (d.x * k) + up * (d.y * k);
        return;
    }

    // Wheel: dolly toward / away from the pivot.
    if (inView && ui.scrollDelta() != 0.0f) {
        dist = std::clamp(dist * std::pow(0.88f, ui.scrollDelta()), 0.5f, 500.0f);
    }
}

void ViewportPanel::RestoreDrag(PanelContext& ctx) {
    auto write = [&](Entity e, const GizmoTransform& t) {
        if (!ctx.scene->IsValid(e)) return;
        auto* tf = ctx.scene->Registry().try_get<TransformComponent>(e);
        if (!tf) return;
        tf->position = t.position;
        tf->rotationEuler = t.rotationEuler;
        tf->scale = t.scale;
    };
    const Entity sel = *ctx.selected;
    // The active object's start is a world transform for skeleton joints (whose
    // component is local to a parent bone) and a plain local transform otherwise.
    if (ctx.scene->IsValid(sel) &&
        ctx.scene->Registry().all_of<SkeletonJointComponent>(sel)) {
        const Math::Mat4 world =
            Math::Translate(m_primaryStart.position) *
            Math::RotateY(Math::Radians(m_primaryStart.rotationEuler.y)) *
            Math::RotateX(Math::Radians(m_primaryStart.rotationEuler.x)) *
            Math::RotateZ(Math::Radians(m_primaryStart.rotationEuler.z)) *
            Math::Scale(m_primaryStart.scale);
        SetSkeletonJointWorldMatrix(*ctx.scene, sel, world);
    } else {
        write(sel, m_primaryStart);
    }
    for (auto& [e, start] : m_groupStart) write(e, start);
}

void ViewportPanel::Draw(Slate::Context& ui, const Slate::Rect& body, PanelContext& ctx) {
    Slate::Theme& t = ui.theme();
    m_rect = body;

    // Frame timing (UI clock).
    const f32 now = ui.time();
    if (m_lastTime >= 0.0f) {
        m_dt = now - m_lastTime;
        const f32 ms = m_dt * 1000.0f;
        m_frameMs = m_frameMs <= 0.0f ? ms : m_frameMs + (ms - m_frameMs) * 0.08f;
    }
    m_lastTime = now;

    if (m_texture) {
        ui.Image(m_texture, body);
    } else {
        ui.Panel(body, t.surface0);
        ui.LabelIn(body, "3D Viewport", t.textDim, Align::Center);
    }
    if (ctx.drawViewportCanvas) ctx.drawViewportCanvas(ui, body);

    const Slate::Rect leftBar = DrawToolbar(ui, body, ctx);
    const Slate::Rect rightBar = DrawTransformToolbar(ui, body, leftBar, ctx);
    DrawStats(ui, body, rightBar.Bottom() + 6.0f);

    // Camera preview inset (bottom-right): the view rendered from the selected
    // camera. Mirrors the viewport aspect so the snapshot shows undistorted.
    if (m_cameraPreview != 0 && body.w > 60.0f && body.h > 60.0f) {
        const f32 margin = 8.0f;
        f32 fw = std::round(body.w * 0.22f);
        fw = std::clamp(fw, 140.0f, body.w - 2.0f * margin);
        f32 fh = fw * body.h / body.w;
        if (fh > body.h * 0.5f) {  // never let it dominate the view
            fh = body.h * 0.5f;
            fw = fh * body.w / body.h;
        }
        Slate::Rect frame{body.Right() - margin - fw, body.Bottom() - margin - fh, fw, fh};
        ui.drawList().AddRectShadow(frame, t.radius.sm, 0.5f, 6.0f);
        ui.PanelRounded(frame, t.surface2, t.radius.sm);
        const Slate::Rect image = frame.Inset(2.0f, 2.0f);
        ui.Image(m_cameraPreview, image);
        // Name strip along the top of the image.
        Slate::Rect strip{image.x, image.y, image.w, 16.0f};
        ui.Panel(strip, Color{18, 18, 22, 205});
        const std::string label = m_cameraPreviewName.empty()
                                      ? std::string("Camera")
                                      : m_cameraPreviewName;
        ui.LabelIn({strip.x + 6.0f, strip.y, strip.w - 12.0f, strip.h}, label, t.text, Align::Left);
    }
    const bool overToolbar = leftBar.Inset(-4.0f, -4.0f).Contains(ui.mouse()) ||
                             rightBar.Inset(-4.0f, -4.0f).Contains(ui.mouse());
    const bool inView = body.Contains(ui.mouse()) && !overToolbar;
    const bool navigating = ui.isMouseDown(1) || ui.altDown();

    const Math::Mat4 proj = Math::PerspectiveForViewport(
        m_settings.fovYRadians, body.w, body.h, ctx.nearZ, ctx.farZ);

    // Point placement mode (spline tools): clicks place points; nothing else
    // takes the left button.
    const bool placing = !ctx.playing && !ctx.landscapeMode && !ctx.proMeshMode && ctx.placementActive && ctx.placementActive();
    if (placing && body.w > 0.0f && body.h > 0.0f) {
        const Math::Mat4 inv = Math::Inverse(proj * *ctx.view);
        const f32 nx = (ui.mouse().x - body.x) / body.w * 2.0f - 1.0f;
        const f32 ny = (ui.mouse().y - body.y) / body.h * 2.0f - 1.0f;
        auto unproject = [&](f32 z) {
            const f32 x = inv.m[0] * nx + inv.m[4] * ny + inv.m[8] * z + inv.m[12];
            const f32 y = inv.m[1] * nx + inv.m[5] * ny + inv.m[9] * z + inv.m[13];
            const f32 zz = inv.m[2] * nx + inv.m[6] * ny + inv.m[10] * z + inv.m[14];
            const f32 w = inv.m[3] * nx + inv.m[7] * ny + inv.m[11] * z + inv.m[15];
            return Math::Vec3(x / w, y / w, zz / w);
        };
        const Math::Vec3 origin = unproject(0.0f);
        const Math::Vec3 dir = Math::Normalize(unproject(1.0f) - origin);
        if (ctx.onPlacementHover)
            ctx.onPlacementHover(origin, inView && !navigating ? dir : Math::Vec3(0.0f, 0.0f, 0.0f));
        if (inView && !navigating && ui.mousePressed(0)) {
            m_placeArmed = true;
            m_pressPos = ui.mouse();
        }
        if (m_placeArmed && ui.mouseReleased(0)) {
            m_placeArmed = false;
            const f32 dx = ui.mouse().x - m_pressPos.x, dy = ui.mouse().y - m_pressPos.y;
            if (dx * dx + dy * dy < 16.0f && ctx.onPlacementClick) {
                ctx.onPlacementClick(origin, dir);
                if (ctx.propertyEdit) ctx.propertyEdit->changed = true;  // one undo step per point
            }
        }
        if (!ui.isMouseDown(0) && !ui.mouseReleased(0)) m_placeArmed = false;
    } else if (!(ctx.proMeshMode && ctx.proMeshPlacing)) {
        // ProMesh primitive placement (below) arms the same press flag; clearing
        // it here every frame would drop its click before the release.
        m_placeArmed = false;
    }

    // Edit handles of the selected actor (spline points, ...): hit-tested before
    // the gizmo; a grabbed handle slides on a plane through it until release.
    bool handleBusy = placing;
    if (!placing && !ctx.playing && !ctx.landscapeMode && !ctx.proMeshMode && ctx.viewportHandles && ctx.onViewportHandleMoved && body.w > 0.0f &&
        body.h > 0.0f) {
        const std::vector<Math::Vec3> handles = ctx.viewportHandles();
        const Math::Mat4 viewProj = proj * *ctx.view;
        const Math::Mat4 invViewProj = Math::Inverse(viewProj);
        const f32 mx = (ui.mouse().x - body.x) / body.w * 2.0f - 1.0f;
        const f32 my = (ui.mouse().y - body.y) / body.h * 2.0f - 1.0f;
        auto unproject = [&](f32 z) {
            const Math::Mat4& m = invViewProj;
            const f32 x = m.m[0] * mx + m.m[4] * my + m.m[8] * z + m.m[12];
            const f32 y = m.m[1] * mx + m.m[5] * my + m.m[9] * z + m.m[13];
            const f32 zz = m.m[2] * mx + m.m[6] * my + m.m[10] * z + m.m[14];
            const f32 w = m.m[3] * mx + m.m[7] * my + m.m[11] * z + m.m[15];
            return Math::Vec3(x / w, y / w, zz / w);
        };
        const Math::Vec3 rayOrigin = unproject(0.0f);
        const Math::Vec3 rayDir = Math::Normalize(unproject(1.0f) - rayOrigin);
        auto onPlane = [&](Math::Vec3& hit) {
            const f32 denom = Math::Dot(rayDir, m_handlePlaneNormal);
            if (std::abs(denom) < 1e-4f) return false;
            const f32 t = Math::Dot(m_handlePlanePoint - rayOrigin, m_handlePlaneNormal) / denom;
            if (t <= 0.0f) return false;
            hit = rayOrigin + rayDir * t;
            return true;
        };
        // The handle under the pointer (within 9 px of its screen position,
        // nearest to the camera when several overlap).
        i32 hovered = -1;
        if (m_handleDrag < 0 && inView && !navigating && !ctx.gizmo->Dragging()) {
            f32 best = 81.0f, bestDepth = 2.0f;
            for (usize i = 0; i < handles.size(); ++i) {
                const Math::Vec3& p = handles[i];
                const Math::Mat4& m = viewProj;
                const f32 cx = m.m[0] * p.x + m.m[4] * p.y + m.m[8] * p.z + m.m[12];
                const f32 cy = m.m[1] * p.x + m.m[5] * p.y + m.m[9] * p.z + m.m[13];
                const f32 cz = m.m[2] * p.x + m.m[6] * p.y + m.m[10] * p.z + m.m[14];
                const f32 cw = m.m[3] * p.x + m.m[7] * p.y + m.m[11] * p.z + m.m[15];
                if (cw <= 1e-4f) continue;
                const f32 sx = body.x + (cx / cw * 0.5f + 0.5f) * body.w;
                const f32 sy = body.y + (cy / cw * 0.5f + 0.5f) * body.h;
                const f32 dx = sx - ui.mouse().x, dy = sy - ui.mouse().y;
                const f32 d2 = dx * dx + dy * dy, depth = cz / cw;
                if (d2 < 81.0f && (d2 < best - 4.0f || depth < bestDepth)) {
                    best = d2;
                    bestDepth = depth;
                    hovered = static_cast<i32>(i);
                }
            }
        }
        if (hovered >= 0 && ui.mousePressed(0)) {
            if (ctx.onViewportHandleSelect) ctx.onViewportHandleSelect(hovered);
            // Grab: horizontal plane through the handle, or (Ctrl) a vertical
            // plane facing the camera to raise / lower it.
            m_handleDrag = hovered;
            const Math::Vec3 p = handles[static_cast<usize>(hovered)];
            m_handlePlanePoint = p;
            if (ui.ctrlDown()) {
                Math::Vec3 n = rayDir;
                n.y = 0.0f;
                m_handlePlaneNormal = Math::Dot(n, n) > 1e-6f ? Math::Normalize(n) : Math::Vec3(0.0f, 0.0f, 1.0f);
            } else {
                m_handlePlaneNormal = {0.0f, 1.0f, 0.0f};
            }
            Math::Vec3 hit;
            m_handleGrabOffset = onPlane(hit) ? p - hit : Math::Vec3(0.0f, 0.0f, 0.0f);
        }
        if (m_handleDrag >= 0) {
            if (!ui.isMouseDown(0) || static_cast<usize>(m_handleDrag) >= handles.size()) {
                m_handleDrag = -1;
            } else {
                Math::Vec3 hit;
                if (onPlane(hit)) {
                    Math::Vec3 next = hit + m_handleGrabOffset;
                    const Math::Vec3 prev = handles[static_cast<usize>(m_handleDrag)];
                    if (m_handlePlaneNormal.y > 0.5f) next.y = prev.y;
                    else next = {prev.x, next.y, prev.z};
                    const GizmoSnap& snap = ctx.gizmo->Snap();
                    if (snap.translate && snap.translateStep > 0.0f) {
                        auto round = [&](f32 v) { return std::round(v / snap.translateStep) * snap.translateStep; };
                        if (m_handlePlaneNormal.y > 0.5f) next = {round(next.x), next.y, round(next.z)};
                        else next.y = round(next.y);
                    }
                    const Math::Vec3 d = next - prev;
                    if (Math::Dot(d, d) > 1e-10f) {
                        ctx.onViewportHandleMoved(static_cast<u32>(m_handleDrag), next);
                        if (ctx.propertyEdit) ctx.propertyEdit->changed = true;
                    }
                }
                if (ctx.propertyEdit) ctx.propertyEdit->active = true;  // one undo step per drag
            }
        }
        handleBusy = m_handleDrag >= 0 || hovered >= 0;
        if (ctx.onViewportHandleHover) ctx.onViewportHandleHover(m_handleDrag >= 0 ? m_handleDrag : hovered);
    } else {
        m_handleDrag = -1;
        if (ctx.onViewportHandleHover) ctx.onViewportHandleHover(-1);
    }

    // Transform gizmo (left mouse) on the selected actor.
    TransformGizmo& gizmo = *ctx.gizmo;
    bool gizmoBusy = handleBusy;
    const Entity primary = *ctx.selected;
    const bool canGizmo = !placing && !ctx.playing && !ctx.landscapeMode && !ctx.proMeshMode && ctx.scene->IsValid(primary) &&
                          ctx.scene->Registry().all_of<TransformComponent>(primary);

    if (ctx.proMeshMode) {
        if (ctx.proMeshPlacePending && ctx.scene->IsValid(*ctx.selected)) {
            // Pending primitive placement: the gizmo moves / rotates / scales the
            // just-dropped actor until the user accepts or cancels it.
            if (m_gizmoDragging && ui.keyEscape()) {
                gizmo.Cancel();
                m_gizmoDragging = false;
                if (ctx.onProMeshPlaceGizmoEnd) ctx.onProMeshPlaceGizmoEnd(false);
            }
            GizmoInput in;
            in.view = *ctx.view;
            in.proj = proj;
            in.viewportX = body.x;
            in.viewportY = body.y;
            in.viewportW = body.w;
            in.viewportH = body.h;
            in.mouseX = ui.mouse().x;
            in.mouseY = ui.mouse().y;
            in.scale = *ctx.gizmoScale;
            in.leftDown = (inView || gizmo.Dragging()) && ui.isMouseDown(0) && !m_altOrbit;
            in.leftPressed = inView && !navigating && ui.mousePressed(0);
            const GizmoTransform cur{ctx.proMeshPlacePivot, ctx.proMeshPlaceRotation,
                                     ctx.proMeshPlaceScale};
            GizmoTransform next;
            const bool changed = gizmo.Update(cur, in, next);
            if (!m_gizmoDragging && gizmo.Dragging()) {
                m_gizmoDragging = true;
                if (ctx.onProMeshPlaceGizmoBegin) ctx.onProMeshPlaceGizmoBegin();
            }
            if (changed && ctx.onProMeshPlaceGizmo) {
                ctx.onProMeshPlaceGizmo(next.position, next.rotationEuler, next.scale,
                                        static_cast<int>(gizmo.Mode()));
            }
            gizmoBusy = gizmo.Dragging() || gizmo.Hovered() != GizmoHandle::None;
            if (m_gizmoDragging && !gizmo.Dragging()) {
                m_gizmoDragging = false;
                if (ctx.onProMeshPlaceGizmoEnd) ctx.onProMeshPlaceGizmoEnd(true);
            }
        } else {
        // ProMesh geometry transform: the gizmo sits at the selection pivot and
        // the EditorScreen applies its delta to the selected vertices only.
        if (m_gizmoDragging && ui.keyEscape()) {
            gizmo.Cancel();
            m_gizmoDragging = false;
            if (ctx.onProMeshGizmoEnd) ctx.onProMeshGizmoEnd(false);
        }
        if (m_gizmoDragging && !ctx.proMeshHasSelection) {
            gizmo.Cancel();
            m_gizmoDragging = false;
            if (ctx.onProMeshGizmoEnd) ctx.onProMeshGizmoEnd(false);
        }
        if (ctx.proMeshHasTarget && ctx.proMeshHasSelection) {
            GizmoInput in;
            in.view = *ctx.view;
            in.proj = proj;
            in.viewportX = body.x;
            in.viewportY = body.y;
            in.viewportW = body.w;
            in.viewportH = body.h;
            in.mouseX = ui.mouse().x;
            in.mouseY = ui.mouse().y;
            in.scale = *ctx.gizmoScale;
            in.leftDown = (inView || gizmo.Dragging()) && ui.isMouseDown(0) && !m_altOrbit;
            in.leftPressed = inView && !navigating && ui.mousePressed(0);
            const GizmoTransform cur{ctx.proMeshPivot, Math::Vec3{0.0f, 0.0f, 0.0f},
                                     Math::Vec3{1.0f, 1.0f, 1.0f}};
            GizmoTransform next;
            const bool changed = gizmo.Update(cur, in, next);
            if (!m_gizmoDragging && gizmo.Dragging()) {
                m_gizmoDragging = true;
                if (ctx.onProMeshGizmoBegin) ctx.onProMeshGizmoBegin();
            }
            if (changed && ctx.onProMeshGizmoDrag) {
                ctx.onProMeshGizmoDrag(next.position, next.rotationEuler, next.scale,
                                       static_cast<int>(gizmo.Mode()));
            }
            gizmoBusy = gizmo.Dragging() || gizmo.Hovered() != GizmoHandle::None;
        }
        if (m_gizmoDragging && !gizmo.Dragging()) {
            m_gizmoDragging = false;
            if (ctx.onProMeshGizmoEnd) ctx.onProMeshGizmoEnd(true);
        }
        }  // else (not pending placement)
    } else {
    // Escape cancels an active drag: restore every captured transform and close
    // the transaction without recording it.
    if (m_gizmoDragging && ui.keyEscape()) {
        RestoreDrag(ctx);
        gizmo.Cancel();
        m_gizmoDragging = false;
        m_groupStart.clear();
        if (ctx.onTransformEnd) ctx.onTransformEnd(false);
    }
    // The active object vanished mid-drag (e.g. deleted): abandon safely.
    if (m_gizmoDragging && !canGizmo) {
        gizmo.Cancel();
        m_gizmoDragging = false;
        m_groupStart.clear();
        if (ctx.onTransformEnd) ctx.onTransformEnd(false);
    }

    // A selected sub-element (one spline point): the gizmo sits on it and
    // moves it (translate only); the actor stays where it is.
    Math::Vec3 subPos{0.0f, 0.0f, 0.0f};
    const bool subTarget = canGizmo && !m_gizmoDragging && ctx.subTargetPosition && ctx.subTargetPosition(subPos);
    if (subTarget) {
        if (gizmo.Mode() != GizmoMode::Translate) gizmo.SetMode(GizmoMode::Translate);
        GizmoInput in;
        in.view = *ctx.view;
        in.proj = proj;
        in.viewportX = body.x;
        in.viewportY = body.y;
        in.viewportW = body.w;
        in.viewportH = body.h;
        in.mouseX = ui.mouse().x;
        in.mouseY = ui.mouse().y;
        in.scale = *ctx.gizmoScale;
        in.leftDown = (inView || gizmo.Dragging()) && ui.isMouseDown(0) && !m_altOrbit;
        in.leftPressed = inView && !navigating && !handleBusy && ui.mousePressed(0);
        const GizmoTransform cur{subPos, {0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f}};
        GizmoTransform next;
        if (gizmo.Update(cur, in, next) && ctx.onSubTargetMoved) {
            ctx.onSubTargetMoved(next.position);
            if (ctx.propertyEdit) ctx.propertyEdit->changed = true;
        }
        if (gizmo.Dragging() && ctx.propertyEdit) ctx.propertyEdit->active = true;  // one undo step per drag
        gizmoBusy = handleBusy || gizmo.Dragging() || gizmo.Hovered() != GizmoHandle::None;
    } else if (canGizmo) {
        auto& tf = ctx.scene->Registry().get<TransformComponent>(primary);
        GizmoInput in;
        in.view = *ctx.view;
        in.proj = proj;
        in.viewportX = body.x;
        in.viewportY = body.y;
        in.viewportW = body.w;
        in.viewportH = body.h;
        in.mouseX = ui.mouse().x;
        in.mouseY = ui.mouse().y;
        in.scale = *ctx.gizmoScale;
        in.leftDown = (inView || gizmo.Dragging()) && ui.isMouseDown(0) && !m_altOrbit;
        in.leftPressed = inView && !navigating && !handleBusy && ui.mousePressed(0);
        GizmoTransform cur{tf.position, tf.rotationEuler, tf.scale};
        const bool skeletonJoint =
            ctx.scene->Registry().all_of<SkeletonJointComponent>(primary);
        if (skeletonJoint) {
            const Math::Mat4 world = SkeletonJointWorldMatrix(*ctx.scene, primary);
            Math::Vec3 position, scale;
            Math::Quat rotation;
            if (Math::DecomposeTRS(world, position, rotation, scale)) {
                cur = {position, Math::EulerYXZDegrees(rotation), scale};
            }
        }
        GizmoTransform next;
        const bool changed = gizmo.Update(cur, in, next);

        // A drag just began (the hit-test accepted a handle this frame): snapshot
        // the active object and every co-selected actor, and open an undo
        // transaction. Group manipulation does not apply to skeleton joints,
        // whose transforms are local to a parent bone.
        if (!m_gizmoDragging && gizmo.Dragging()) {
            m_gizmoDragging = true;
            m_primaryStart = cur;
            m_groupStart.clear();
            // Entities that move rigidly with this drag: every selected actor and
            // all of their descendants. The Outliner hierarchy is world-space, so
            // a parent's transform does not move its children automatically; we
            // move the whole subtree here so parenting behaves as expected. Each
            // entity is captured once, and the active object (driven directly) and
            // skeleton joints (whose children follow via the joint world matrix)
            // are excluded.
            if (!skeletonJoint) {
                auto& reg = ctx.scene->Registry();
                std::unordered_set<Entity> seen;
                seen.insert(primary);
                auto consider = [&](Entity e) {
                    if (!ctx.scene->IsValid(e) || !seen.insert(e).second) return;
                    if (!reg.all_of<TransformComponent>(e) ||
                        reg.all_of<SkeletonJointComponent>(e))
                        return;
                    const auto& etf = reg.get<TransformComponent>(e);
                    m_groupStart.push_back({e, {etf.position, etf.rotationEuler, etf.scale}});
                };
                std::vector<Entity> roots;
                if (ctx.selection && !ctx.selection->empty())
                    roots = *ctx.selection;
                else
                    roots.push_back(primary);
                for (Entity root : roots) {
                    consider(root);
                    for (Entity d : DescendantsOf(*ctx.scene, root)) consider(d);
                }
            }
            if (ctx.onTransformBegin) ctx.onTransformBegin();
        }

        if (changed) {
            if (skeletonJoint) {
                const Math::Mat4 desiredWorld =
                    Math::Translate(next.position) * Math::RotateY(Math::Radians(next.rotationEuler.y)) *
                    Math::RotateX(Math::Radians(next.rotationEuler.x)) *
                    Math::RotateZ(Math::Radians(next.rotationEuler.z)) * Math::Scale(next.scale);
                SetSkeletonJointWorldMatrix(*ctx.scene, primary, desiredWorld);
            } else {
                tf.position = next.position;
                tf.rotationEuler = next.rotationEuler;
                tf.scale = next.scale;
            }
            // Mirror the same manipulation onto the co-selected actors, around the
            // active object's pivot.
            for (auto& [e, start] : m_groupStart) {
                if (!ctx.scene->IsValid(e)) continue;
                const GizmoTransform r =
                    ApplyGizmoGroupDelta(gizmo.Mode(), m_primaryStart, next, start);
                auto& etf = ctx.scene->Registry().get<TransformComponent>(e);
                etf.position = r.position;
                etf.rotationEuler = r.rotationEuler;
                etf.scale = r.scale;
            }
        }
        gizmoBusy = handleBusy || gizmo.Dragging() || gizmo.Hovered() != GizmoHandle::None;
    }

    // A drag just finished (released without cancelling): commit one undo step.
    if (m_gizmoDragging && !gizmo.Dragging()) {
        m_gizmoDragging = false;
        m_groupStart.clear();
        if (ctx.onTransformEnd) ctx.onTransformEnd(true);
    }
    }  // !ctx.proMeshMode

    // World ray through a viewport pixel.
    auto rayThrough = [&](Slate::Vec2 px, Math::Vec3& origin, Math::Vec3& dir) {
        const Math::Mat4 inv = Math::Inverse(proj * *ctx.view);
        const f32 nx = (px.x - body.x) / body.w * 2.0f - 1.0f;
        const f32 ny = (px.y - body.y) / body.h * 2.0f - 1.0f;
        auto unproject = [&](f32 z) {
            const f32 x = inv.m[0] * nx + inv.m[4] * ny + inv.m[8] * z + inv.m[12];
            const f32 y = inv.m[1] * nx + inv.m[5] * ny + inv.m[9] * z + inv.m[13];
            const f32 zz = inv.m[2] * nx + inv.m[6] * ny + inv.m[10] * z + inv.m[14];
            const f32 w = inv.m[3] * nx + inv.m[7] * ny + inv.m[11] * z + inv.m[15];
            return Math::Vec3(x / w, y / w, zz / w);
        };
        origin = unproject(0.0f);
        dir = Math::Normalize(unproject(1.0f) - origin);
    };
    // Landscape mode owns left-drag input: a stroke starts with a left press
    // inside the viewport and runs until release; every frame of it applies the
    // active tool along the pointer ray. The hover ray drives the brush cursor.
    if (ctx.landscapeMode && body.w > 0.0f && body.h > 0.0f) {
        Math::Vec3 origin, direction;
        rayThrough(ui.mouse(), origin, direction);
        // A zero direction = the pointer is off the landscape view (hides the brush).
        if (ctx.onLandscapeHover) {
            ctx.onLandscapeHover(origin, inView && !navigating ? direction : Math::Vec3(0.0f, 0.0f, 0.0f));
        }
        if (inView && !navigating && ui.mousePressed(0)) m_landscapeStroke = true;
        if (m_landscapeStroke && ui.isMouseDown(0) && !navigating && ctx.onLandscapeStroke) {
            ctx.onLandscapeStroke(origin, direction, ui.shiftDown());
        }
        if (m_landscapeStroke && (!ui.isMouseDown(0) || navigating)) {
            m_landscapeStroke = false;
            if (ctx.onLandscapeStrokeEnd) ctx.onLandscapeStrokeEnd();
        }
    } else if (m_landscapeStroke) {
        m_landscapeStroke = false;
        if (ctx.onLandscapeStrokeEnd) ctx.onLandscapeStrokeEnd();
    }
    // A material dropped from the Content Browser goes on the actor under the
    // cursor.
    if (body.w > 0.0f && body.h > 0.0f) {
        if (const Slate::DragPayload* drop = ui.AcceptDrop(body, "asset/material")) {
            if (ctx.onDropMaterial) {
                Math::Vec3 origin, dir;
                rayThrough(ui.mouse(), origin, dir);
                ctx.onDropMaterial(origin, dir, drop->data);
            }
        }
        // A LumeX Effect: onto the effect actor under the cursor, or placed.
        if (const Slate::DragPayload* drop = ui.AcceptDrop(body, "asset/lumex")) {
            if (ctx.onDropLumeX) {
                Math::Vec3 origin, dir;
                rayThrough(ui.mouse(), origin, dir);
                ctx.onDropLumeX(origin, dir, drop->data);
            }
        }
        // A static mesh: previewed while it is dragged over the viewport,
        // placed on release (Unreal's drop preview + actor factory).
        if (const Slate::DragPayload* drop = ui.AcceptDrop(body, "asset/mesh")) {
            if (ctx.onDropMesh) {
                Math::Vec3 origin, dir;
                rayThrough(ui.mouse(), origin, dir);
                ctx.onDropMesh(origin, dir, drop->data);
            }
            m_meshPreviewing = false;
        }
        // A prefab: a linked instance on the surface under the cursor.
        if (const Slate::DragPayload* drop = ui.AcceptDrop(body, "asset/prefab")) {
            if (ctx.onDropPrefab) {
                Math::Vec3 origin, dir;
                rayThrough(ui.mouse(), origin, dir);
                ctx.onDropPrefab(origin, dir, drop->data);
            }
        }
        const Slate::DragPayload* dragging = ui.ActiveDrag();
        if (dragging && dragging->type == "asset/mesh" && body.Contains(ui.mouse()) &&
            ctx.onMeshDragPreview) {
            Math::Vec3 origin, dir;
            rayThrough(ui.mouse(), origin, dir);
            ctx.onMeshDragPreview(origin, dir, dragging->data);
            m_meshPreviewing = true;
        } else if (m_meshPreviewing) {
            // Left the viewport, cancelled (Escape) or dropped elsewhere.
            if (ctx.onMeshDragEnd) ctx.onMeshDragEnd();
            m_meshPreviewing = false;
        }
    }

    // ProMesh primitive placement (Create grid): a hover shows the ghost where
    // the cursor hits the scene; a click released without dragging drops the
    // armed primitive. It takes the left button, so geometry picking below is
    // suppressed while placing.
    const bool pmPlacing = ctx.proMeshMode && ctx.proMeshPlacing;
    if (pmPlacing && body.w > 0.0f && body.h > 0.0f) {
        const Math::Mat4 inv = Math::Inverse(proj * *ctx.view);
        const f32 nx = (ui.mouse().x - body.x) / body.w * 2.0f - 1.0f;
        const f32 ny = (ui.mouse().y - body.y) / body.h * 2.0f - 1.0f;
        auto unproject = [&](f32 z) {
            const f32 x = inv.m[0] * nx + inv.m[4] * ny + inv.m[8] * z + inv.m[12];
            const f32 y = inv.m[1] * nx + inv.m[5] * ny + inv.m[9] * z + inv.m[13];
            const f32 zz = inv.m[2] * nx + inv.m[6] * ny + inv.m[10] * z + inv.m[14];
            const f32 w = inv.m[3] * nx + inv.m[7] * ny + inv.m[11] * z + inv.m[15];
            return Math::Vec3(x / w, y / w, zz / w);
        };
        const Math::Vec3 origin = unproject(0.0f);
        const Math::Vec3 dir = Math::Normalize(unproject(1.0f) - origin);
        if (ctx.onProMeshPlaceHover)
            ctx.onProMeshPlaceHover(origin,
                                    inView && !navigating ? dir : Math::Vec3(0.0f, 0.0f, 0.0f));
        if (inView && !navigating && ui.mousePressed(0)) {
            m_placeArmed = true;
            m_pressPos = ui.mouse();
        }
        if (m_placeArmed && ui.mouseReleased(0)) {
            m_placeArmed = false;
            const f32 dx = ui.mouse().x - m_pressPos.x, dy = ui.mouse().y - m_pressPos.y;
            if (dx * dx + dy * dy < 16.0f && ctx.onProMeshPlaceClick)
                ctx.onProMeshPlaceClick(origin, dir);
        }
        if (!ui.isMouseDown(0) && !ui.mouseReleased(0)) m_placeArmed = false;
    }

    // Click-select: a left press released without dragging picks the element
    // under the cursor (empty space clears). In ProMesh mode a drag past the
    // click threshold becomes a marquee box-select instead.
    if (!ctx.playing && !ctx.landscapeMode && !pmPlacing && ui.mousePressed(0) && inView && !navigating && !gizmoBusy) {
        m_pickArmed = true;
        m_pressPos = ui.mouse();
    }
    if (m_pickArmed && gizmo.Dragging()) m_pickArmed = false;

    // Marquee: while held and dragged (ProMesh mode, not Alt-orbit), draw the
    // selection rectangle; it is applied on release below.
    const bool pmBox = ctx.proMeshMode && static_cast<bool>(ctx.onProMeshBoxSelect) && m_pickArmed &&
                       !ui.altDown() && body.w > 0.0f && body.h > 0.0f;
    if (pmBox && ui.isMouseDown(0)) {
        const f32 dx = ui.mouse().x - m_pressPos.x, dy = ui.mouse().y - m_pressPos.y;
        if (dx * dx + dy * dy >= 16.0f) {
            const Slate::Rect r{std::min(m_pressPos.x, ui.mouse().x),
                                std::min(m_pressPos.y, ui.mouse().y), std::fabs(dx), std::fabs(dy)};
            ui.PanelRoundedBordered(r, Color::RGBA(90, 150, 230, 60), Color::RGB(120, 180, 255),
                                    0.0f, 1.0f);
        }
    }

    if (m_pickArmed && ui.mouseReleased(0)) {
        m_pickArmed = false;
        const f32 dx = ui.mouse().x - m_pressPos.x, dy = ui.mouse().y - m_pressPos.y;
        const bool dragged = dx * dx + dy * dy >= 16.0f;
        if (dragged && pmBox) {
            auto toNdc = [&](const Slate::Vec2& p) {
                return Math::Vec2((p.x - body.x) / body.w * 2.0f - 1.0f,
                                  (p.y - body.y) / body.h * 2.0f - 1.0f);
            };
            const Math::Vec2 a = toNdc(m_pressPos), c = toNdc(ui.mouse());
            const Math::Vec2 lo{std::min(a.x, c.x), std::min(a.y, c.y)};
            const Math::Vec2 hi{std::max(a.x, c.x), std::max(a.y, c.y)};
            ctx.onProMeshBoxSelect(proj * *ctx.view, lo, hi, ui.shiftDown(), ui.ctrlDown());
        } else if (!dragged) {
            const bool canPick = ctx.proMeshMode ? static_cast<bool>(ctx.onProMeshPickRay)
                                                 : static_cast<bool>(ctx.onPickRay);
            if (canPick && body.w > 0.0f && body.h > 0.0f) {
                const Math::Mat4 inv = Math::Inverse(proj * *ctx.view);
                const f32 nx = (ui.mouse().x - body.x) / body.w * 2.0f - 1.0f;
                const f32 ny = (ui.mouse().y - body.y) / body.h * 2.0f - 1.0f;
                auto unproject = [&](f32 z) {
                    const f32 x = inv.m[0] * nx + inv.m[4] * ny + inv.m[8] * z + inv.m[12];
                    const f32 y = inv.m[1] * nx + inv.m[5] * ny + inv.m[9] * z + inv.m[13];
                    const f32 zz = inv.m[2] * nx + inv.m[6] * ny + inv.m[10] * z + inv.m[14];
                    const f32 w = inv.m[3] * nx + inv.m[7] * ny + inv.m[11] * z + inv.m[15];
                    return Math::Vec3(x / w, y / w, zz / w);
                };
                const Math::Vec3 o = unproject(0.0f);
                const Math::Vec3 dir = Math::Normalize(unproject(1.0f) - o);
                if (ctx.proMeshMode && ctx.onProMeshPickRay) {
                    ctx.onProMeshPickRay(o, dir, ui.shiftDown());
                } else if (ctx.onPickRay) {
                    ctx.onPickRay(o, dir);
                }
            }
        }
    }
    if (!ui.isMouseDown(0) && !ui.mouseReleased(0)) m_pickArmed = false;

    // Right-click in ProMesh mode (a click, not a fly-drag) opens the selection
    // context menu at the cursor.
    if (ctx.proMeshMode && static_cast<bool>(ctx.onProMeshSelectOp)) {
        if (ui.mousePressed(1) && inView) m_rmbPressPos = ui.mouse();
        if (ui.mouseReleased(1) && inView) {
            const f32 dx = ui.mouse().x - m_rmbPressPos.x, dy = ui.mouse().y - m_rmbPressPos.y;
            if (dx * dx + dy * dy < 16.0f)
                ui.OpenMenu(Slate::Context::ID("vp.promesh.selectmenu"), ui.mouse(),
                            BuildProMeshSelectMenu(ctx));
        }
    }

    if (gizmo.Dragging() || m_handleDrag >= 0 || (overToolbar && !ui.isMouseDown(1))) return;
    Navigate(ui, body, ctx);
}

}  // namespace Luma::Editor::Panels
