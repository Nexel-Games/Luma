// Copyright (c) 2026 Brickstar Games. All rights reserved.
#include "RigBuilderWindow.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <limits>
#include <string>
#include <unordered_set>
#include <vector>

#include "Luma/Core/Log.h"
#include "Luma/Editor/EditorIcons.h"
#include "Luma/Math/Transform.h"  // DecomposeTRS, EulerYXZDegrees
#include "Luma/Rig/SoftFK.h"
#include "Luma/Slate/Icons.h"
#include "Luma/Slate/ViewportToolbar.h"

namespace Luma {
namespace {

using Slate::Align;
using Slate::Color;
using Slate::Icon;
using Slate::Rect;
namespace Pill = Slate::ViewportToolbar;

constexpr f32 kMenuBarH = 30.0f;   // window menu bar (level-editor menu bar style)
constexpr f32 kToolbarH = 36.0f;   // window toolbar (level-editor toolbar style)
constexpr f32 kHeaderH = 30.0f;    // panel header row (World Outliner style)
constexpr f32 kListRow = 19.0f;    // tree / list row pitch (World Outliner style)
constexpr f32 kRowHeight = 22.0f;  // Details property control height
constexpr f32 kRowStep = 28.0f;    // Details property row pitch
constexpr f32 kSectionH = 26.0f;   // Details section header band
constexpr f32 kRadToDeg = 57.2957795f;

const char* const kMenuTitles[] = {"File", "Edit", "View", "Skeleton", "Rig", "Animation", "Window"};
constexpr int kMenuCount = static_cast<int>(sizeof(kMenuTitles) / sizeof(kMenuTitles[0]));

u64 ID(std::string_view s) { return Slate::Context::ID(s); }

std::string Lower(std::string_view s) {
    std::string out(s);
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

// Disabled menu entry for a Rig Builder feature that is not built yet.
Slate::MenuEntryOptions Pending(std::string_view why) {
    Slate::MenuEntryOptions o;
    o.enabled = false;
    o.tooltip = std::string(why);
    return o;
}

Slate::MenuEntryOptions Checked(bool on, std::string_view shortcut = {}) {
    Slate::MenuEntryOptions o;
    o.checked = on;
    o.shortcut = std::string(shortcut);
    return o;
}

Slate::MenuEntryOptions Shortcut(std::string_view shortcut) {
    Slate::MenuEntryOptions o;
    o.shortcut = std::string(shortcut);
    return o;
}

// Projects a world point into the viewport rect using the same clip convention
// as the level viewport (NDC y = +1 at the bottom, so no vertical flip). Returns
// false when the point is behind the camera.
bool ProjectToViewport(const Math::Mat4& view, const Math::Mat4& proj, const Rect& body,
                       const Math::Vec3& p, f32& outX, f32& outY) {
    const Math::Mat4 vp = proj * view;
    const f32 x = vp.m[0] * p.x + vp.m[4] * p.y + vp.m[8] * p.z + vp.m[12];
    const f32 y = vp.m[1] * p.x + vp.m[5] * p.y + vp.m[9] * p.z + vp.m[13];
    const f32 w = vp.m[3] * p.x + vp.m[7] * p.y + vp.m[11] * p.z + vp.m[15];
    if (w <= 1e-5f) return false;  // at or behind the camera plane
    outX = body.x + (x / w * 0.5f + 0.5f) * body.w;
    outY = body.y + (y / w * 0.5f + 0.5f) * body.h;
    return true;
}

Color LineColor(const Math::Vec3& c) {
    auto ch = [](f32 v) {
        return static_cast<u8>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f);
    };
    return Color::RGBA(ch(c.x), ch(c.y), ch(c.z), 255);
}

// --- Keyframe sampling / editing helpers ---------------------------------------------

Math::Vec3 SampleVecKeys(const std::vector<LumaAnimationVectorKey>& keys, f64 t,
                         const Math::Vec3& fallback) {
    if (keys.empty()) return fallback;
    if (t <= keys.front().timeSeconds) return keys.front().value;
    if (t >= keys.back().timeSeconds) return keys.back().value;
    for (size_t i = 1; i < keys.size(); ++i) {
        if (t <= keys[i].timeSeconds) {
            const LumaAnimationVectorKey& a = keys[i - 1];
            const LumaAnimationVectorKey& b = keys[i];
            const f64 span = b.timeSeconds - a.timeSeconds;
            const f32 u = span > 1e-9 ? static_cast<f32>((t - a.timeSeconds) / span) : 0.0f;
            return a.value + (b.value - a.value) * u;
        }
    }
    return keys.back().value;
}

Math::Quat SampleQuatKeys(const std::vector<LumaAnimationRotationKey>& keys, f64 t,
                          const Math::Quat& fallback) {
    if (keys.empty()) return fallback;
    if (t <= keys.front().timeSeconds) return keys.front().value;
    if (t >= keys.back().timeSeconds) return keys.back().value;
    for (size_t i = 1; i < keys.size(); ++i) {
        if (t <= keys[i].timeSeconds) {
            const LumaAnimationRotationKey& a = keys[i - 1];
            const LumaAnimationRotationKey& b = keys[i];
            const f64 span = b.timeSeconds - a.timeSeconds;
            const f32 u = span > 1e-9 ? static_cast<f32>((t - a.timeSeconds) / span) : 0.0f;
            return Math::Slerp(a.value, b.value, u);
        }
    }
    return keys.back().value;
}

// Insert or replace a key at ~`t` (within `eps`), keeping the list time-sorted.
void UpsertVecKey(std::vector<LumaAnimationVectorKey>& keys, f64 t, const Math::Vec3& v, f64 eps) {
    for (auto& k : keys)
        if (std::abs(k.timeSeconds - t) <= eps) {
            k.value = v;
            return;
        }
    size_t i = 0;
    while (i < keys.size() && keys[i].timeSeconds < t) ++i;
    keys.insert(keys.begin() + static_cast<std::ptrdiff_t>(i), {t, v});
}

void UpsertQuatKey(std::vector<LumaAnimationRotationKey>& keys, f64 t, const Math::Quat& v,
                   f64 eps) {
    for (auto& k : keys)
        if (std::abs(k.timeSeconds - t) <= eps) {
            k.value = v;
            return;
        }
    size_t i = 0;
    while (i < keys.size() && keys[i].timeSeconds < t) ++i;
    keys.insert(keys.begin() + static_cast<std::ptrdiff_t>(i), {t, v});
}

template <class K>
bool RemoveKeysAt(std::vector<K>& keys, f64 t, f64 eps) {
    const size_t before = keys.size();
    std::erase_if(keys, [&](const K& k) { return std::abs(k.timeSeconds - t) <= eps; });
    return keys.size() != before;
}

bool MatApprox(const Math::Mat4& a, const Math::Mat4& b, f32 eps = 1e-4f) {
    for (int i = 0; i < 16; ++i)
        if (std::abs(a.m[i] - b.m[i]) > eps) return false;
    return true;
}

// Details-panel layout, matching the level editor's Inspector: section header
// bands with an accent tick, then labelled property rows on a shared name column
// with Unreal-style grid lines.
struct DetailsLayout {
    Slate::Context& ui;
    Rect body;
    f32 x;
    f32 w;
    f32 y;

    f32 NameColumn() const { return std::clamp(w * 0.36f, 96.0f, 180.0f); }

    void Grid(f32 top, f32 h, f32 divX) {
        const Color line = ui.theme().propertyDivider;
        ui.Panel({body.x, top + h - 1.0f, body.w, 1.0f}, line);
        if (divX > body.x) ui.Panel({divX, top, 1.0f, h - 1.0f}, line);
    }

    void Section(std::string_view title) {
        Slate::Theme& t = ui.theme();
        const Rect band{body.x, y, body.w, kSectionH};
        ui.Panel(band, t.surface2);
        ui.Panel({band.x, band.Bottom() - 1.0f, band.w, 1.0f}, t.separator);
        ui.Panel({body.x, y, 2.0f, kSectionH}, t.accent);
        ui.Heading({x, y, w, kSectionH}, title, t.text);
        y += 32.0f;
    }

    // Draws the row label and returns the value rect.
    Rect Begin(std::string_view label) {
        const f32 nameCol = NameColumn();
        ui.LabelIn({x, y, nameCol - 8.0f, kRowHeight}, label, ui.theme().textDim);
        return {x + nameCol, y, w - nameCol, kRowHeight};
    }
    void End() {
        Grid(y - 3.0f, kRowStep, x + NameColumn() - 6.0f);
        y += kRowStep;
    }

    void ReadOnly(std::string_view label, std::string_view value) {
        const Rect v = Begin(label);
        ui.LabelIn(v, value, ui.theme().textDisabled);
        End();
    }
    bool Float(std::string_view label, u64 id, f32& value, const Slate::SpinBoxOptions& o) {
        const Rect v = Begin(label);
        const bool changed = ui.SpinBox(id, v, value, o).changed;
        End();
        return changed;
    }
    bool Check(std::string_view label, u64 id, bool& value) {
        const Rect v = Begin(label);
        const bool changed = ui.Checkbox(id, {v.x, y + 2.0f, 18.0f, 18.0f}, "", value);
        End();
        return changed;
    }
    void Note(std::string_view text, Color color) {
        ui.LabelIn({x, y, w, kRowHeight}, text, color);
        y += kRowStep;
    }
};

}  // namespace

RigBuilderWindow::RigBuilderWindow() {
    BuildLayout();
    m_gizmo.SetMode(GizmoMode::Rotate);   // posing is mostly rotation
    m_gizmo.SetSpace(GizmoSpace::Local);  // rotate about the bone's own axes
}

void RigBuilderWindow::BuildLayout() {
    m_dock = std::make_unique<Slate::DockSpace>();
    Slate::DockSpace& d = *m_dock;
    const Editor::EditorImageRegistry& images = Editor::EditorImages();
    d.AddPanel("viewport", "Viewport",
               [this](Slate::Context& ui, const Rect& r) { DrawViewportPanel(ui, r); },
               images.Find("TabViewport"));
    d.AddPanel("skeleton", "Skeleton",
               [this](Slate::Context& ui, const Rect& r) { DrawSkeletonPanel(ui, r); },
               images.Find("TabOutliner"));
    d.AddPanel("mapping", "Bone Mapping",
               [this](Slate::Context& ui, const Rect& r) { DrawBoneMappingPanel(ui, r); });
    d.AddPanel("rig", "Rig", [this](Slate::Context& ui, const Rect& r) { DrawRigPanel(ui, r); });
    d.AddPanel("weights", "Skin Weights", [this](Slate::Context& ui, const Rect& r) {
        DrawPendingPanel(ui, r, "Skin Weights",
                         "Paint and inspect per-bone skin weights.\n"
                         "Arrives with the skin weight editor (W2).");
    });
    d.AddPanel("details", "Details",
               [this](Slate::Context& ui, const Rect& r) { DrawDetailsPanel(ui, r); },
               images.Find("TabDetails"));
    d.AddPanel("console", "Console",
               [this](Slate::Context& ui, const Rect& r) { DrawConsolePanel(ui, r); },
               images.Find("TabOutputLog"));
    d.AddPanel("animation", "Animation",
               [this](Slate::Context& ui, const Rect& r) { DrawAnimationPanel(ui, r); });
    d.AddPanel("timeline", "Timeline",
               [this](Slate::Context& ui, const Rect& r) { DrawTimelinePanel(ui, r); });

    // Level-editor arrangement: tree on the left, Details on the right, logs
    // under the viewport.
    d.DockRoot("viewport");
    d.DockWith("skeleton", "viewport", Slate::DockDir::Left, 0.20f);
    d.DockWith("mapping", "skeleton", Slate::DockDir::Center, 0.5f);
    d.DockWith("rig", "skeleton", Slate::DockDir::Center, 0.5f);
    d.DockWith("weights", "skeleton", Slate::DockDir::Center, 0.5f);
    d.DockWith("details", "viewport", Slate::DockDir::Right, 0.24f);
    d.DockWith("console", "viewport", Slate::DockDir::Down, 0.26f);
    d.DockWith("animation", "console", Slate::DockDir::Center, 0.5f);
    d.DockWith("timeline", "console", Slate::DockDir::Center, 0.5f);
    d.FocusPanel("skeleton");
    d.FocusPanel("timeline");
}

void RigBuilderWindow::Draw(Slate::Context& ui, const Rect& area) {
    if (m_resetLayout) {
        m_resetLayout = false;
        BuildLayout();
    }
    m_character = characterInfo ? characterInfo() : RigBuilderCharacter{};

    // Per-character tree state: a new character starts fully expanded.
    const std::string key = m_character.valid ? m_character.meshPath : std::string{};
    if (key != m_expandedFor || m_jointExpanded.size() != m_character.joints.size()) {
        m_expandedFor = key;
        m_jointExpanded.assign(m_character.joints.size(), 1);
        m_selectedJoint = -1;
        m_skeletonScroll = 0.0f;
    }
    // Bone mapping: when a character opens, load its persisted rig (written at
    // import) if one exists; otherwise auto-map live (the same first step
    // migrate-on-import performs).
    if (key != m_mappedFor) {
        m_mapSlots.clear();
        m_selectedSlot = -1;
        m_mappingScroll = 0.0f;
        m_mappedFor.clear();
        m_rig = Rig::RigBuild{};
        m_rigFor.clear();
        m_selectedControl = -1;
        m_rigScroll = 0.0f;
        m_loadedFromImport = false;
        if (m_character.valid && !m_character.joints.empty()) {
            m_mappedFor = key;
            std::optional<Rig::RigMigration> persisted = loadRig ? loadRig() : std::nullopt;
            if (persisted) {
                // Clamp joint references to this skeleton (a stale .lrig from a
                // different import should not point past the live joints).
                const int n = static_cast<int>(m_character.joints.size());
                for (Rig::BoneMappingSlot& s : persisted->slots)
                    if (s.jointIndex >= n) s.jointIndex = -1;
                m_mapTemplate = persisted->templateType;
                m_mapSlots = std::move(persisted->slots);
                m_rig = std::move(persisted->rig);
                if (m_rig.success) m_rigFor = key;
                m_loadedFromImport = true;
                Log(1, "Loaded the rig for '" + m_character.name + "' from import (" +
                           std::to_string(m_rig.controls.size()) + " controls).");
            } else {
                SetMappingTemplate(m_mapTemplate);  // no persisted rig: map live
            }
        }
        // A new character: stop playback and drop the previous pose.
        m_animPlaying = false;
        m_animTime = 0.0;
        m_animDuration = 0.0;
        m_animPose.clear();
    }

    // Advance playback and evaluate the current frame's pose before any panel
    // draws (both the viewport and the Animation panel read it this frame).
    UpdateAnimation();
    UpdateAuthoring();  // authored-clip playback drives the edit pose when no reference clip plays

    Slate::Theme& t = ui.theme();
    ui.Panel(area, t.windowBg);
    DrawMenuBar(ui, {area.x, area.y, area.w, kMenuBarH});
    DrawToolbar(ui, {area.x, area.y + kMenuBarH, area.w, kToolbarH});
    const f32 top = area.y + kMenuBarH + kToolbarH;
    m_dock->Draw(ui, {area.x, top, area.w, std::max(0.0f, area.Bottom() - top)});
}

void RigBuilderWindow::UpdateAnimation() {
    // Real-time delta between frames (clamped so a stall doesn't jump the clip).
    const f64 now = std::chrono::duration<f64>(
                        std::chrono::steady_clock::now().time_since_epoch())
                        .count();
    const f64 dt = (m_lastTick < 0.0) ? 0.0 : std::clamp(now - m_lastTick, 0.0, 0.1);
    m_lastTick = now;

    const bool haveClip = m_selectedClip >= 0 && m_selectedClip < static_cast<int>(m_clips.size());
    if (!m_character.valid || !haveClip || !evalClip) {
        m_animPose.clear();
        m_animPlaying = false;
        return;
    }
    if (m_animPlaying) {
        m_animTime += dt;
        if (m_animDuration > 0.0) {
            if (m_animLooping) {
                m_animTime = std::fmod(m_animTime, m_animDuration);
            } else if (m_animTime >= m_animDuration) {
                m_animTime = m_animDuration;
                m_animPlaying = false;
            }
        }
    }
    f64 duration = m_animDuration;
    if (!evalClip(m_clips[static_cast<size_t>(m_selectedClip)].path, m_animTime, m_animLooping,
                  m_animPose, duration)) {
        m_animPose.clear();
    }
    m_animDuration = duration;

    // Move the control gizmos onto the animated bones, so the controls ride the
    // animation. When a clip is playing it owns the pose, so clear any manual
    // edits (posing resumes from this frame when playback stops).
    m_posedControls.clear();
    const int jointCount = static_cast<int>(m_character.joints.size());
    if (!m_animPose.empty() && m_rig.success &&
        static_cast<int>(m_animPose.size()) == jointCount && jointCount > 0) {
        m_poseEdit.clear();
        std::vector<Math::Mat4> world;
        ComposeJointWorld(m_animPose, world);
        m_posedControls = ControlsOnPose(world);
    }
}

// --- Posing (move/rotate controls) ---------------------------------------------------

const std::vector<Math::Mat4>& RigBuilderWindow::EffectivePose() const {
    if (!m_animPose.empty()) return m_animPose;  // a playing clip owns the pose
    return m_poseEdit;                           // user edits (empty = bind pose)
}

void RigBuilderWindow::EnsurePoseEdit() {
    const int n = static_cast<int>(m_character.joints.size());
    if (m_poseFor != m_character.name) {
        m_poseEdit.clear();
        m_poseFor = m_character.name;
    }
    if (static_cast<int>(m_poseEdit.size()) != n) {
        m_poseEdit.resize(static_cast<size_t>(std::max(n, 0)));
        for (int i = 0; i < n; ++i)
            m_poseEdit[static_cast<size_t>(i)] = m_character.joints[static_cast<size_t>(i)].localBind;
    }
}

void RigBuilderWindow::ComposeJointWorld(const std::vector<Math::Mat4>& localPose,
                                         std::vector<Math::Mat4>& outWorld) const {
    const int n = static_cast<int>(m_character.joints.size());
    outWorld.assign(static_cast<size_t>(std::max(n, 0)), Math::Mat4::Identity());
    const bool haveLocal = static_cast<int>(localPose.size()) == n;
    for (int i = 0; i < n; ++i) {
        const Math::Mat4& local = haveLocal
                                      ? localPose[static_cast<size_t>(i)]
                                      : m_character.joints[static_cast<size_t>(i)].localBind;
        const int p = m_character.joints[static_cast<size_t>(i)].parentIndex;
        outWorld[static_cast<size_t>(i)] =
            (p >= 0 && p < i) ? outWorld[static_cast<size_t>(p)] * local : local;
    }
}

std::vector<Rig::RigControl> RigBuilderWindow::ControlsOnPose(
    const std::vector<Math::Mat4>& world) const {
    if (!m_rig.success) return {};
    const int n = static_cast<int>(m_character.joints.size());
    std::vector<Rig::RigControl> out = m_rig.controls;
    if (static_cast<int>(world.size()) != n || n == 0) return out;
    for (Rig::RigControl& c : out) {
        if (c.drivenJoint < 0 || c.drivenJoint >= n) continue;  // pole vectors
        const Math::Mat4& m = world[static_cast<size_t>(c.drivenJoint)];
        c.restPosition = {m.m[12], m.m[13], m.m[14]};
        const int p = m_character.joints[static_cast<size_t>(c.drivenJoint)].parentIndex;
        if (p >= 0 && p < n) {
            const Math::Mat4& pm = world[static_cast<size_t>(p)];
            const Math::Vec3 d = c.restPosition - Math::Vec3{pm.m[12], pm.m[13], pm.m[14]};
            const f32 len = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
            if (len > 1e-5f) c.restDirection = {d.x / len, d.y / len, d.z / len};
        }
    }
    return out;
}

int RigBuilderWindow::PickControl(Slate::Context& ui, const Rect& body,
                                  const std::vector<Math::Mat4>& world) const {
    if (!m_haveCamera || !m_rig.success) return -1;
    const Slate::Vec2 mouse = ui.mouse();
    const int n = static_cast<int>(m_character.joints.size());
    int best = -1;
    f32 bestD2 = 16.0f * 16.0f;  // pick radius (px)
    for (int ci = 0; ci < static_cast<int>(m_rig.controls.size()); ++ci) {
        const Rig::RigControl& c = m_rig.controls[static_cast<size_t>(ci)];
        Math::Vec3 wp = c.restPosition;  // pole vectors keep their bind position
        if (c.drivenJoint >= 0 && c.drivenJoint < n && static_cast<int>(world.size()) == n) {
            const Math::Mat4& m = world[static_cast<size_t>(c.drivenJoint)];
            wp = {m.m[12], m.m[13], m.m[14]};
        }
        f32 sx = 0.0f, sy = 0.0f;
        if (!ProjectToViewport(m_camView, m_camProj, body, wp, sx, sy)) continue;
        const f32 dx = sx - mouse.x, dy = sy - mouse.y;
        const f32 d2 = dx * dx + dy * dy;
        if (d2 < bestD2) {
            bestD2 = d2;
            best = ci;
        }
    }
    return best;
}

bool RigBuilderWindow::UpdateGizmo(Slate::Context& ui, const Rect& body,
                                   std::vector<Math::Mat4>& world) {
    if (!m_haveCamera || !m_rig.success || !m_animPose.empty()) return false;
    if (m_selectedControl < 0 || m_selectedControl >= static_cast<int>(m_rig.controls.size()))
        return false;
    const int dj = m_rig.controls[static_cast<size_t>(m_selectedControl)].drivenJoint;
    const int n = static_cast<int>(m_character.joints.size());
    if (dj < 0 || dj >= n || static_cast<int>(world.size()) != n) return false;

    Math::Vec3 pos, scl;
    Math::Quat rot;
    if (!Math::DecomposeTRS(world[static_cast<size_t>(dj)], pos, rot, scl)) return false;
    GizmoTransform cur{pos, Math::EulerYXZDegrees(rot), scl};

    const Slate::Vec2 mouse = ui.mouse();
    const bool inView = body.Contains(mouse) && !ui.inputBlocked();
    GizmoInput in;
    in.view = m_camView;
    in.proj = m_camProj;
    in.viewportX = body.x;
    in.viewportY = body.y;
    in.viewportW = body.w;
    in.viewportH = body.h;
    in.mouseX = mouse.x;
    in.mouseY = mouse.y;
    in.scale = m_camGizmoScale;
    in.leftDown = (inView || m_gizmo.Dragging()) && ui.isMouseDown(0);
    in.leftPressed = inView && ui.mousePressed(0);

    GizmoTransform next;
    if (m_gizmo.Update(cur, in, next)) {
        EnsurePoseEdit();
        const int p = m_character.joints[static_cast<size_t>(dj)].parentIndex;
        const Math::Mat4 parentWorld =
            (p >= 0 && p < n) ? world[static_cast<size_t>(p)] : Math::Mat4::Identity();
        const Math::Mat4 desiredWorld = Math::Translate(next.position) *
                                        Math::RotateY(Math::Radians(next.rotationEuler.y)) *
                                        Math::RotateX(Math::Radians(next.rotationEuler.x)) *
                                        Math::RotateZ(Math::Radians(next.rotationEuler.z)) *
                                        Math::Scale(next.scale);
        if (m_gizmo.Mode() == GizmoMode::Rotate && m_softFK > 0.0f) {
            // Soft FK: bleed the rotation down the parent chain for a natural bend.
            ApplySoftFKRotation(dj, desiredWorld, world);
        } else {
            // world = parentWorld * local  =>  local = parentWorld^-1 * world.
            m_poseEdit[static_cast<size_t>(dj)] = Math::Inverse(parentWorld) * desiredWorld;
        }
        ComposeJointWorld(m_poseEdit, world);  // reflect the edit this frame
    }
    return m_gizmo.Dragging() || m_gizmo.Hovered() != GizmoHandle::None;
}

void RigBuilderWindow::ApplySoftFKRotation(int dj, const Math::Mat4& desiredWorld,
                                           std::vector<Math::Mat4>& world) {
    const int n = static_cast<int>(m_character.joints.size());
    EnsurePoseEdit();
    auto parentOf = [&](int b) { return m_character.joints[static_cast<size_t>(b)].parentIndex; };

    // Affected chain: driven joint, then up to kDepth ancestors (stop at root).
    constexpr int kDepth = 3;
    int chain[kDepth + 1];
    int count = 0;
    chain[count++] = dj;
    for (int d = 0, cur = parentOf(dj); d < kDepth && cur >= 0; ++d, cur = parentOf(cur))
        chain[count++] = cur;

    Math::Mat4 chainWorld[kDepth + 1];
    Math::Mat4 outWorld[kDepth + 1];
    for (int ci = 0; ci < count; ++ci) chainWorld[ci] = world[static_cast<size_t>(chain[ci])];

    // Shared, unit-tested distribution (shortest-arc; shares sum to the full
    // rotation at the driven joint).
    Rig::SoftFKDistribute({chainWorld, static_cast<size_t>(count)}, desiredWorld, m_softFK,
                          {outWorld, static_cast<size_t>(count)});

    // Commit: write each chain bone's local from its edited world. A chain
    // bone's parent is the next chain entry (or an unedited bone / root).
    for (int ci = count - 1; ci >= 0; --ci) {
        const int b = chain[ci];
        const int p = parentOf(b);
        const Math::Mat4 parentW = (ci + 1 < count)  ? outWorld[ci + 1]
                                   : (p >= 0 && p < n) ? world[static_cast<size_t>(p)]
                                                       : Math::Mat4::Identity();
        m_poseEdit[static_cast<size_t>(b)] = Math::Inverse(parentW) * outWorld[ci];
        world[static_cast<size_t>(b)] = outWorld[ci];
    }
}

void RigBuilderWindow::DrawGizmoOverlay(Slate::Context& ui, const Rect& body,
                                        const std::vector<Math::Mat4>& world) const {
    if (!m_haveCamera || !m_rig.success || !m_animPose.empty()) return;
    if (m_selectedControl < 0 || m_selectedControl >= static_cast<int>(m_rig.controls.size()))
        return;
    const int dj = m_rig.controls[static_cast<size_t>(m_selectedControl)].drivenJoint;
    const int n = static_cast<int>(m_character.joints.size());
    if (dj < 0 || dj >= n || static_cast<int>(world.size()) != n) return;
    Math::Vec3 pos, scl;
    Math::Quat rot;
    if (!Math::DecomposeTRS(world[static_cast<size_t>(dj)], pos, rot, scl)) return;
    GizmoTransform t{pos, Math::EulerYXZDegrees(rot), {1.0f, 1.0f, 1.0f}};
    // BuildLines mutates the gizmo's scratch buffer; m_gizmo is mutable-safe to
    // call here because this only reads back the produced geometry.
    const std::vector<LineVertex>& lines =
        const_cast<TransformGizmo&>(m_gizmo).BuildLines(t, m_camGizmoScale, m_camView);
    Slate::DrawList& dl = ui.drawList();
    dl.PushClip(body);
    for (size_t i = 0; i + 1 < lines.size(); i += 2) {
        f32 ax = 0, ay = 0, bx = 0, by = 0;
        if (!ProjectToViewport(m_camView, m_camProj, body, lines[i].position, ax, ay)) continue;
        if (!ProjectToViewport(m_camView, m_camProj, body, lines[i + 1].position, bx, by)) continue;
        dl.AddLine({ax, ay}, {bx, by}, LineColor(lines[i].color), 2.0f);
    }
    dl.PopClip();
}

void RigBuilderWindow::ResetPose() {
    m_poseEdit.clear();
    m_poseFor.clear();
}

// --- Animation authoring (keyframe timeline) -----------------------------------------

void RigBuilderWindow::EvaluateAuthorPose(f64 time, std::vector<Math::Mat4>& outLocal) const {
    const int n = static_cast<int>(m_character.joints.size());
    outLocal.resize(static_cast<size_t>(std::max(n, 0)));
    for (int j = 0; j < n; ++j)
        outLocal[static_cast<size_t>(j)] = m_character.joints[static_cast<size_t>(j)].localBind;
    for (const LumaAnimationTrack& track : m_authorClip.tracks) {
        const int j = static_cast<int>(track.jointIndex);
        if (j < 0 || j >= n) continue;
        Math::Vec3 bt, bs;
        Math::Quat br;
        if (!Math::DecomposeTRS(m_character.joints[static_cast<size_t>(j)].localBind, bt, br, bs)) {
            bt = {};
            br = Math::Quat::Identity();
            bs = {1.0f, 1.0f, 1.0f};
        }
        const Math::Vec3 tr = SampleVecKeys(track.translations, time, bt);
        const Math::Quat ro = SampleQuatKeys(track.rotations, time, br);
        const Math::Vec3 sc = SampleVecKeys(track.scales, time, bs);
        outLocal[static_cast<size_t>(j)] = Math::Translate(tr) * ro.ToMat4() * Math::Scale(sc);
    }
}

void RigBuilderWindow::SeedPoseFromAuthor() {
    if (m_character.joints.empty()) {
        m_poseEdit.clear();
        return;
    }
    EvaluateAuthorPose(m_playhead, m_poseEdit);
    m_poseFor = m_character.name;
}

void RigBuilderWindow::SetKeyAtPlayhead(bool selectedOnly) {
    const int n = static_cast<int>(m_character.joints.size());
    if (n == 0) return;
    EnsurePoseEdit();  // m_poseEdit sized (seeded from bind if it was empty)
    const f64 frame = 1.0 / std::max(m_authorFps, 1);
    const f64 t = std::max(0.0, std::round(m_playhead / frame) * frame);  // snap to a frame
    const f64 eps = frame * 0.49;
    auto trackFor = [&](int j) -> LumaAnimationTrack& {
        for (LumaAnimationTrack& tk : m_authorClip.tracks)
            if (static_cast<int>(tk.jointIndex) == j) return tk;
        LumaAnimationTrack tk;
        tk.jointIndex = static_cast<u32>(j);
        m_authorClip.tracks.push_back(std::move(tk));
        return m_authorClip.tracks.back();
    };
    auto keyJoint = [&](int j) {
        Math::Vec3 tr, sc;
        Math::Quat ro;
        if (!Math::DecomposeTRS(m_poseEdit[static_cast<size_t>(j)], tr, ro, sc)) return;
        LumaAnimationTrack& track = trackFor(j);
        UpsertVecKey(track.translations, t, tr, eps);
        UpsertQuatKey(track.rotations, t, ro, eps);
        UpsertVecKey(track.scales, t, sc, eps);
    };
    if (selectedOnly) {
        if (m_selectedControl >= 0 && m_selectedControl < static_cast<int>(m_rig.controls.size())) {
            const int dj = m_rig.controls[static_cast<size_t>(m_selectedControl)].drivenJoint;
            if (dj >= 0 && dj < n) keyJoint(dj);
        }
    } else {
        for (int j = 0; j < n; ++j) {
            const bool differs =
                !MatApprox(m_poseEdit[static_cast<size_t>(j)],
                           m_character.joints[static_cast<size_t>(j)].localBind);
            if (differs || JointHasKeyAt(j, -1.0)) keyJoint(j);
        }
    }
    m_authorClip.durationSeconds = std::max(m_authorClip.durationSeconds, t);
    m_authorDuration = std::max(m_authorDuration, t + frame);
    m_authorFor = m_character.name;
    if (m_authorClip.name.empty()) m_authorClip.name = m_character.name + "_Anim";
}

void RigBuilderWindow::DeleteKeyAtPlayhead(bool selectedOnly) {
    const int n = static_cast<int>(m_character.joints.size());
    const f64 frame = 1.0 / std::max(m_authorFps, 1);
    const f64 t = std::round(m_playhead / frame) * frame;
    const f64 eps = frame * 0.49;
    int only = -1;
    if (selectedOnly && m_selectedControl >= 0 &&
        m_selectedControl < static_cast<int>(m_rig.controls.size()))
        only = m_rig.controls[static_cast<size_t>(m_selectedControl)].drivenJoint;
    for (LumaAnimationTrack& tk : m_authorClip.tracks) {
        if (only >= 0 && static_cast<int>(tk.jointIndex) != only) continue;
        RemoveKeysAt(tk.translations, t, eps);
        RemoveKeysAt(tk.rotations, t, eps);
        RemoveKeysAt(tk.scales, t, eps);
    }
    std::erase_if(m_authorClip.tracks, [](const LumaAnimationTrack& tk) {
        return tk.translations.empty() && tk.rotations.empty() && tk.scales.empty();
    });
    (void)n;
    SeedPoseFromAuthor();
}

bool RigBuilderWindow::JointHasKeyAt(int joint, f64 time) const {
    const f64 frame = 1.0 / std::max(m_authorFps, 1);
    const f64 eps = frame * 0.49;
    for (const LumaAnimationTrack& tk : m_authorClip.tracks) {
        if (static_cast<int>(tk.jointIndex) != joint) continue;
        if (time < 0.0)  // any key at all
            return !tk.translations.empty() || !tk.rotations.empty() || !tk.scales.empty();
        for (const auto& k : tk.rotations)
            if (std::abs(k.timeSeconds - time) <= eps) return true;
        for (const auto& k : tk.translations)
            if (std::abs(k.timeSeconds - time) <= eps) return true;
    }
    return false;
}

bool RigBuilderWindow::AnyKeyAt(f64 time) const {
    const f64 frame = 1.0 / std::max(m_authorFps, 1);
    const f64 eps = frame * 0.49;
    for (const LumaAnimationTrack& tk : m_authorClip.tracks) {
        for (const auto& k : tk.rotations)
            if (std::abs(k.timeSeconds - time) <= eps) return true;
        for (const auto& k : tk.translations)
            if (std::abs(k.timeSeconds - time) <= eps) return true;
    }
    return false;
}

void RigBuilderWindow::SaveAnimation() {
    if (m_authorClip.tracks.empty()) {
        Log(2, "Nothing to save: pose and keyframe the character first.");
        return;
    }
    if (!saveAnimation) {
        Log(3, "Saving animation is not available.");
        return;
    }
    if (m_authorClip.name.empty()) m_authorClip.name = m_character.name + "_Anim";
    m_authorClip.durationSeconds = std::max(m_authorClip.durationSeconds, m_authorDuration);
    const std::string path = saveAnimation(m_authorClip);
    if (path.empty())
        Log(3, "Could not save the animation clip.");
    else
        Log(1, "Saved animation '" + m_authorClip.name + "' to " + path);
}

void RigBuilderWindow::StepToKey(bool forward) {
    const f64 frame = 1.0 / std::max(m_authorFps, 1);
    const f64 eps = frame * 0.49;
    f64 best = forward ? std::numeric_limits<f64>::max() : -std::numeric_limits<f64>::max();
    bool found = false;
    auto consider = [&](f64 kt) {
        if (forward && kt > m_playhead + eps && kt < best) {
            best = kt;
            found = true;
        } else if (!forward && kt < m_playhead - eps && kt > best) {
            best = kt;
            found = true;
        }
    };
    for (const LumaAnimationTrack& tk : m_authorClip.tracks) {
        for (const auto& k : tk.rotations) consider(k.timeSeconds);
        for (const auto& k : tk.translations) consider(k.timeSeconds);
    }
    if (found) {
        m_playhead = std::clamp(best, 0.0, m_authorDuration);
        m_authorPlaying = false;
        SeedPoseFromAuthor();
    }
}

void RigBuilderWindow::UpdateAuthoring() {
    const f64 now =
        std::chrono::duration<f64>(std::chrono::steady_clock::now().time_since_epoch()).count();
    const f64 dt = (m_lastAuthorTick < 0.0) ? 0.0 : std::clamp(now - m_lastAuthorTick, 0.0, 0.1);
    m_lastAuthorTick = now;
    if (!m_character.valid) {
        m_authorPlaying = false;
        return;
    }
    if (m_authorFor != m_character.name) {  // a different character opened
        m_authorClip = {};
        m_authorFor = m_character.name;
        m_playhead = 0.0;
        m_authorPlaying = false;
    }
    if (!m_animPose.empty()) return;  // a reference clip is playing; it owns the pose
    if (m_authorPlaying) {
        m_playhead += dt;
        const f64 dur = std::max(m_authorDuration, 1e-3);
        if (m_playhead >= dur) {
            if (m_authorLoop)
                m_playhead = std::fmod(m_playhead, dur);
            else {
                m_playhead = dur;
                m_authorPlaying = false;
            }
        }
        SeedPoseFromAuthor();
    }
}

// --- Menu bar / toolbar ------------------------------------------------------------

void RigBuilderWindow::DrawMenuBar(Slate::Context& ui, const Rect& bar) {
    Slate::Theme& t = ui.theme();
    ui.GradientRect(bar, t.surface2, t.surface1);
    ui.Panel({bar.x, bar.Bottom() - 1.0f, bar.w, 1.0f}, t.separator);

    u64 ids[kMenuCount];
    Rect rects[kMenuCount];
    f32 mx = bar.x + 8.0f;
    int openIndex = -1;
    for (int i = 0; i < kMenuCount; ++i) {
        const f32 w = ui.uiFont().Measure(kMenuTitles[i]).x + 22.0f;
        ids[i] = ID(std::string("rigbuilder.menubar.") + kMenuTitles[i]);
        rects[i] = {mx, bar.y + 3.0f, w, 24.0f};
        if (ui.IsMenuOpen(ids[i])) openIndex = i;
        mx += w + 2.0f;
    }
    // While one menu is open, hovering another title switches to it.
    if (openIndex >= 0) {
        for (int i = 0; i < kMenuCount; ++i) {
            if (i != openIndex && rects[i].Contains(ui.rawMouse())) {
                const Rect& r = rects[i];
                ui.OpenMenuBelow(ids[i], {r.x, r.y, r.w, r.h + 2.0f}, BuildMenu(i));
                openIndex = i;
                break;
            }
        }
    }
    for (int i = 0; i < kMenuCount; ++i) {
        const Rect& r = rects[i];
        if (ui.MenuButton(ids[i], r, kMenuTitles[i])) {
            ui.OpenMenuBelow(ids[i], {r.x, r.y, r.w, r.h + 2.0f}, BuildMenu(i));
        }
        if (i == openIndex) {
            ui.drawList().AddRectFilledRounded(r, t.menu.hoverFill, t.radius.sm);
            ui.LabelIn(r, kMenuTitles[i], t.text, Align::Center);
        }
    }
}

std::vector<Slate::MenuEntry> RigBuilderWindow::BuildMenu(int index) {
    Slate::MenuBuilder b;
    const bool have = m_character.valid;
    const bool haveSkeleton = have && !m_character.joints.empty();
    switch (index) {
        case 0:  // File
            b.BeginSection("Character");
            b.AddEntry("Import Character...", Icon::Import, {},
                       Pending("Import with automatic rebuild onto the Luma canonical rig "
                               "arrives with migrate-on-import (W2.2)."));
            b.AddEntry("Save Rig", Icon::Save, {},
                       Pending("Rig assets are saved once the canonical rig lands (W2.2)."));
            b.EndSection();
            break;
        case 1:  // Edit
            b.AddEntry("Undo", Icon::None, {}, Pending("Rig edits are not undoable yet: there are no rig edits yet."));
            b.AddEntry("Redo", Icon::None, {}, Pending("Rig edits are not undoable yet: there are no rig edits yet."));
            break;
        case 2:  // View
            b.BeginSection("Show");
            b.AddEntry("Mesh", Icon::SkeletalMesh, [this] { m_showMesh = !m_showMesh; },
                       Checked(m_showMesh));
            b.AddEntry("Skeleton", Icon::Skeleton, [this] { m_showSkeleton = !m_showSkeleton; },
                       Checked(m_showSkeleton));
            b.AddEntry("Grid", Icon::Grip, [this] { m_showGrid = !m_showGrid; }, Checked(m_showGrid));
            {
                Slate::MenuEntryOptions ctrl;
                ctrl.checked = m_showControls;
                ctrl.enabled = m_rig.success;
                ctrl.tooltip = m_rig.success ? "" : "Build the rig to show its controls.";
                b.AddEntry("Rig Controls", Icon::Cube, [this] { m_showControls = !m_showControls; },
                           ctrl);
            }
            b.EndSection();
            b.BeginSection("Camera");
            b.AddEntry("Frame Character", Icon::Focus, [this] { FrameCharacter(); }, Shortcut("F"));
            b.AddEntry("Reset Camera", Icon::Reset, [this] { ResetCamera(); }, Shortcut("R"));
            b.EndSection();
            break;
        case 3: {  // Skeleton
            Slate::MenuEntryOptions needs;
            needs.enabled = haveSkeleton;
            b.BeginSection("Hierarchy");
            b.AddEntry("Expand All", Icon::ChevronDown, [this] { SetAllExpanded(true); }, needs);
            b.AddEntry("Collapse All", Icon::ChevronRight, [this] { SetAllExpanded(false); }, needs);
            b.EndSection();
            b.BeginSection("Bones");
            const char* why = "Bone editing is not available yet (Rig Builder roadmap, W2).";
            b.AddEntry("Add Bone", Icon::Plus, {}, Pending(why));
            b.AddEntry("Duplicate Bone", Icon::Duplicate, {}, Pending(why));
            b.AddEntry("Mirror Bone", Icon::Refresh, {}, Pending(why));
            b.AddEntry("Delete Bone", Icon::Trash, {}, Pending(why));
            b.EndSection();
            b.BeginSection("Validation");
            Slate::MenuEntryOptions validate;
            validate.enabled = have;
            validate.tooltip = "Check the skeleton's hierarchy and bone names; results go to the Console.";
            b.AddEntry("Validate Skeleton", Icon::Check, [this] { ValidateSkeleton(); }, validate);
            b.EndSection();
            break;
        }
        case 4: {  // Rig
            Slate::MenuEntryOptions needs;
            needs.enabled = haveSkeleton;
            b.BeginSection("Bone Mapping");
            b.AddSubMenu("Template", Icon::None, [this](Slate::MenuBuilder& sub) {
                for (Rig::RigTemplate type : Rig::kRigTemplates) {
                    sub.AddEntry(Rig::RigTemplateName(type), Icon::None,
                                 [this, type] { SetMappingTemplate(type); },
                                 Checked(m_mapTemplate == type));
                }
            });
            Slate::MenuEntryOptions autoMap = needs;
            autoMap.tooltip = "Re-run the auto-mapper over every slot (replaces manual assignments).";
            b.AddEntry("Auto-Map Bones", Icon::Refresh, [this] { AutoMap(true); }, autoMap);
            Slate::MenuEntryOptions fill = needs;
            fill.tooltip = "Map only the empty slots, keeping your assignments.";
            b.AddEntry("Auto-Map Empty Slots", Icon::Refresh, [this] { AutoMap(false); }, fill);
            b.AddEntry("Validate Bone Mapping", Icon::Check, [this] { ValidateMapping(); }, needs);
            b.AddEntry("Clear Bone Mapping", Icon::Trash, [this] {
                for (Rig::BoneMappingSlot& slot : m_mapSlots) slot.jointIndex = -1;
                Log(0, "Bone mapping cleared.");
            }, needs);
            Slate::MenuEntryOptions save = needs;
            save.tooltip = "Write the current mapping to the skeleton's .lrig so your manual "
                           "fixes drive retargeting everywhere.";
            b.AddEntry("Save Bone Mapping", Icon::Save, [this] { SaveMapping(); }, save);
            b.EndSection();
            b.BeginSection("Luma Rig");
            Slate::MenuEntryOptions build = needs;
            build.tooltip = "Generate the Luma control rig from the current bone mapping.";
            b.AddEntry("Build Rig", Icon::Cube, [this] { BuildRig(); }, build);
            Slate::MenuEntryOptions clearRig;
            clearRig.enabled = m_rig.success;
            b.AddEntry("Clear Rig", Icon::Trash, [this] {
                m_rig = Rig::RigBuild{};
                m_rigFor.clear();
                m_selectedControl = -1;
                Log(0, "Control rig cleared.");
            }, clearRig);
            b.EndSection();
            break;
        }
        case 5:  // Animation
            b.AddEntry("Play Preview", Icon::Play, {},
                       Pending("Animation preview arrives once characters migrate to the Luma "
                               "rig (W2.2)."));
            break;
        case 6:  // Window
        default: {
            b.BeginSection("Panels");
            struct P { const char* id; const char* title; };
            const P panels[] = {{"viewport", "Viewport"},    {"skeleton", "Skeleton"},
                                {"mapping", "Bone Mapping"}, {"rig", "Rig"},
                                {"weights", "Skin Weights"}, {"details", "Details"},
                                {"console", "Console"},      {"animation", "Animation"}};
            for (const P& p : panels) {
                const std::string id = p.id;
                b.AddEntry(p.title, Icon::None, [this, id] { m_dock->FocusPanel(id); });
            }
            b.EndSection();
            b.BeginSection("Layout");
            b.AddEntry("Reset Layout", Icon::Reset, [this] { m_resetLayout = true; });
            b.EndSection();
            break;
        }
    }
    return b.Build();
}

void RigBuilderWindow::DrawToolbar(Slate::Context& ui, const Rect& bar) {
    Slate::Theme& t = ui.theme();
    ui.GradientRect(bar, t.surface1, t.surface0);
    ui.Panel({bar.x, bar.Bottom() - 1.0f, bar.w, 1.0f}, t.separator);

    f32 x = bar.x + 10.0f;
    const f32 y = bar.y + 4.0f;
    auto button = [&](std::string_view id, Icon icon, std::string_view label, Color tint,
                      std::string_view tip) {
        const Rect r{x, y, ui.uiFont().Measure(label).x + 40.0f, 28.0f};
        const bool clicked = ui.IconTextButton(ID(id), r, icon, label, tint);
        ui.Tooltip(ID(std::string(id) + ".tip"), r, tip);
        x = r.Right() + 4.0f;
        return clicked;
    };
    if (button("rigbuilder.tb.validate", Icon::Check, "Validate", t.success,
               "Validate Skeleton\nCheck the hierarchy and bone names; results go to the Console.") &&
        m_character.valid) {
        ValidateSkeleton();
    }
    if (button("rigbuilder.tb.automap", Icon::Skeleton, "Auto-Map", t.text,
               "Auto-Map Bones\nMap this skeleton's bones onto the rig template's slots.") &&
        !m_character.joints.empty()) {
        AutoMap(true);
        m_dock->FocusPanel("mapping");
    }
    if (button("rigbuilder.tb.buildrig", Icon::Cube, "Build Rig", t.accent,
               "Build Rig\nGenerate the Luma control rig from the current bone mapping.") &&
        !m_character.joints.empty()) {
        BuildRig();
        m_dock->FocusPanel("rig");
    }
    if (button("rigbuilder.tb.savemap", Icon::Save, "Save Mapping", t.text,
               "Save Bone Mapping\nWrite the current mapping to the skeleton's .lrig so your "
               "manual fixes drive animation retargeting everywhere.") &&
        !m_character.joints.empty()) {
        SaveMapping();
    }
    ui.Panel({x + 4.0f, y + 5.0f, 1.0f, 18.0f}, t.separator);
    x += 12.0f;
    if (button("rigbuilder.tb.frame", Icon::Focus, "Frame", t.text,
               "Frame Character (F)\nFit the character in the viewport.")) {
        FrameCharacter();
    }
    if (button("rigbuilder.tb.reset", Icon::Reset, "Reset Camera", t.text,
               "Reset Camera (R)\nReturn to the default three-quarter view.")) {
        ResetCamera();
    }

    // Character pill (like the level editor's project pill), right-aligned.
    const std::string name = m_character.valid ? m_character.name : std::string("No character");
    const f32 nameW = ui.uiFont().Measure(name).x;
    const f32 pillW = nameW + 36.0f;
    const Rect pill{bar.Right() - pillW - 10.0f, bar.y + 7.0f, pillW, 22.0f};
    ui.PanelRoundedBordered(pill, t.surface1, t.outline, t.radius.pill, t.border.hairline);
    ui.PanelRounded({pill.x + 11.0f, pill.y + 7.0f, 7.0f, 7.0f},
                    m_character.valid ? t.accent : t.textDisabled, 3.5f);
    ui.Heading({pill.x + 24.0f - t.space.lg, pill.y, nameW + t.space.lg * 2.0f, pill.h}, name,
               m_character.valid ? t.text : t.textDim);
}

// --- Panels --------------------------------------------------------------------------

void RigBuilderWindow::DrawViewportPanel(Slate::Context& ui, const Rect& body) {
    Slate::Theme& t = ui.theme();
    m_viewportRect = body;
    if (body.w < 16.0f || body.h < 16.0f) return;
    if (!m_character.valid) {
        ui.Panel(body, t.surface0);
        ui.LabelIn({body.x, body.y + body.h * 0.5f - 11.0f, body.w, 22.0f},
                   "Select a character (skeletal mesh) in the level to edit its rig.", t.textDim,
                   Align::Center);
        return;
    }

    // Toolbar layout first so a press on a pill never starts an orbit.
    const u64 camId = ID("rigbuilder.vp.camera");
    const u64 showId = ID("rigbuilder.vp.show");
    const char* camLabel = "Perspective";
    const Rect camR{body.x + Pill::kInset, body.y + Pill::kInset,
                    Pill::DropPillWidth(ui, camLabel, Pill::kPillIcon), Pill::kPillH};
    const Rect showR{camR.Right() + 4.0f, camR.y, Pill::DropPillWidth(ui, "Show", Pill::kPillIcon),
                     Pill::kPillH};
    const bool canPose = m_rig.success;
    const char* poseLabel = m_gizmo.Mode() == GizmoMode::Rotate ? "Rotate" : "Move";
    const Rect poseR{showR.Right() + 4.0f, camR.y,
                     Pill::DropPillWidth(ui, "Rotate", Pill::kPillIcon), Pill::kPillH};
    const std::string bones = std::to_string(m_character.joints.size()) + " Bones";
    const f32 bonesW = ui.uiFont().Measure(bones).x + 24.0f;
    const Rect bonesR{body.Right() - Pill::kInset - bonesW, camR.y, bonesW, Pill::kPillH};
    const bool overToolbar = camR.Contains(ui.mouse()) || showR.Contains(ui.mouse()) ||
                             (canPose && poseR.Contains(ui.mouse()));

    // Joint world transforms for the pose the viewport shows (bind, an animation
    // frame, or the user's edits). The gizmo, picking and the control overlay all
    // work against these, using the camera from the last render.
    std::vector<Math::Mat4> world;
    ComposeJointWorld(EffectivePose(), world);

    // Transform gizmo on the selected control (move/rotate the bone it drives),
    // then picking: a click near a control selects it. Both take priority over
    // the camera, so dragging a handle or grabbing a control never orbits.
    const bool poseable = m_showControls && m_rig.success && m_animPose.empty();
    bool gizmoBusy = false;
    m_pickedThisPress = false;
    if (poseable) {
        gizmoBusy = UpdateGizmo(ui, body, world);
        if (!gizmoBusy && body.Contains(ui.mouse()) && !overToolbar && !ui.inputBlocked() &&
            ui.mousePressed(0)) {
            const int hit = PickControl(ui, body, world);
            if (hit >= 0) {
                m_selectedControl = hit;
                m_pickedThisPress = true;
            }
        }
    }

    // Camera input: LMB orbit (when not posing), wheel zoom, F frame, R reset,
    // W/E switch the gizmo between Move and Rotate.
    const bool hovered = body.Contains(ui.mouse()) && !ui.inputBlocked();
    if (hovered && !overToolbar && !gizmoBusy && !m_pickedThisPress && ui.mousePressed(0))
        m_orbiting = true;
    if (!ui.isMouseDown(0) || gizmoBusy) m_orbiting = false;
    if (m_orbiting) {
        m_yaw -= ui.mouseDelta().x * 0.01f;
        m_pitch = std::clamp(m_pitch + ui.mouseDelta().y * 0.01f, -1.45f, 1.45f);
        ui.RequestCursor(CursorShape::Hand);
    }
    if (hovered && ui.scrollDelta() != 0.0f) {
        m_zoom = std::clamp(m_zoom * (1.0f - 0.1f * ui.scrollDelta()), 0.2f, 8.0f);
    }
    if (hovered && !ui.textFieldFocused()) {
        if (ui.keyPressed(70)) FrameCharacter();           // F
        if (ui.keyPressed(82)) ResetCamera();              // R
        if (ui.keyPressed(87)) m_gizmo.SetMode(GizmoMode::Translate);  // W
        if (ui.keyPressed(69)) m_gizmo.SetMode(GizmoMode::Rotate);     // E
        if (m_rig.success && ui.keyPressed(83)) SetKeyAtPlayhead(false);  // S: key the whole pose
    }

    // Controls ride the posed bones (bind/anim/edited) so they track the mesh.
    const std::vector<Rig::RigControl> posedControls = ControlsOnPose(world);
    const std::vector<Math::Mat4>& pose = EffectivePose();

    TextureHandle tex = 0;
    if (renderViewport) {
        RigViewportRequest req;
        req.yaw = m_yaw;
        req.pitch = m_pitch;
        req.zoom = m_zoom;
        // Supersample at 2x the panel size and let the GPU downsample it, the
        // same crisp path the Material and Animation Blueprint viewports use;
        // clamped so very large panels stay bounded.
        req.width = std::min(2048u, std::max(1u, static_cast<u32>(body.w * 2.0f)));
        req.height = std::min(2048u, std::max(1u, static_cast<u32>(body.h * 2.0f)));
        req.showMesh = m_showMesh;
        req.showSkeleton = m_showSkeleton;
        req.showGrid = m_showGrid;
        req.showControls = m_showControls && m_rig.success;
        if (req.showControls)
            req.controls = posedControls.empty() ? m_rig.controls : posedControls;
        if (!pose.empty()) req.pose = pose;  // animated/edited frame (else bind pose)
        tex = renderViewport(req);
    }
    // Camera of the frame just rendered, so the gizmo overlay and next frame's
    // picking line up with the image.
    if (viewportCamera) m_haveCamera = viewportCamera(m_camView, m_camProj, m_camGizmoScale);
    if (tex) {
        ui.Image(tex, body);
    } else {
        ui.Panel(body, t.surface0);
    }
    if (poseable) DrawGizmoOverlay(ui, body, world);

    // Brand mark, faint, bottom-right over the viewport, matching the Material,
    // Animation Blueprint, Canvas and other editor windows.
    if (watermarkFont) {
        const std::string_view mark = "LUMA RIG";
        const Slate::Vec2 sz = watermarkFont->Measure(mark);
        ui.drawList().PushClip(body);
        ui.drawList().AddText(*watermarkFont, {body.Right() - sz.x - 28.0f, body.Bottom() - sz.y - 18.0f},
                              mark, Slate::Color::RGBA(255, 255, 255, 30));
        ui.drawList().PopClip();
    }

    // Overlay toolbar (shared with the level viewport).
    if (Pill::DropPill(ui, camId, camR, 0, Icon::Camera, camLabel, ui.IsMenuOpen(camId))) {
        Slate::MenuBuilder b;
        b.AddEntry("Frame Character", Icon::Focus, [this] { FrameCharacter(); }, Shortcut("F"));
        b.AddEntry("Reset Camera", Icon::Reset, [this] { ResetCamera(); }, Shortcut("R"));
        b.AddSeparator();
        b.AddEntry("Zoom In", Icon::Plus, [this] { m_zoom = std::max(0.2f, m_zoom * 0.8f); },
                   Shortcut("Wheel Up"));
        b.AddEntry("Zoom Out", Icon::Minus, [this] { m_zoom = std::min(8.0f, m_zoom * 1.25f); },
                   Shortcut("Wheel Down"));
        ui.OpenMenuBelow(camId, camR, b.Build());
    }
    ui.Tooltip(camId ^ 0x71Full, camR, "Camera\nFrame the character or reset the view.");
    if (Pill::DropPill(ui, showId, showR, 0, Icon::Eye, "Show", ui.IsMenuOpen(showId))) {
        Slate::MenuBuilder b;
        b.BeginSection("Character");
        b.AddEntry("Mesh", Icon::SkeletalMesh, [this] { m_showMesh = !m_showMesh; },
                   Checked(m_showMesh));
        b.AddEntry("Skeleton", Icon::Skeleton, [this] { m_showSkeleton = !m_showSkeleton; },
                   Checked(m_showSkeleton));
        {
            Slate::MenuEntryOptions ctrl;
            ctrl.checked = m_showControls;
            ctrl.enabled = m_rig.success;
            ctrl.tooltip = m_rig.success ? "Draw the built rig's controls over the character."
                                         : "Build the rig (Rig menu) to show its controls.";
            b.AddEntry("Rig Controls", Icon::Cube, [this] { m_showControls = !m_showControls; }, ctrl);
        }
        b.AddEntry("Bone Axes", Icon::None, {},
                   Pending("Per-bone axis display arrives with bone editing (W2)."));
        b.AddEntry("Skin Weights", Icon::None, {},
                   Pending("Weight visualization arrives with the skin weight editor (W2)."));
        b.EndSection();
        b.BeginSection("Scene");
        b.AddEntry("Grid", Icon::Grip, [this] { m_showGrid = !m_showGrid; }, Checked(m_showGrid));
        b.EndSection();
        ui.OpenMenuBelow(showId, showR, b.Build());
    }
    ui.Tooltip(showId ^ 0x71Full, showR, "Show\nToggle the mesh, the bone overlay and the floor grid.");

    // Pose pill: the transform tool (Move / Rotate) for the selected control,
    // plus Reset Pose. Only meaningful once a rig is built.
    if (canPose) {
        const u64 poseId = ID("rigbuilder.vp.pose");
        const Icon poseIcon = m_gizmo.Mode() == GizmoMode::Rotate ? Icon::Refresh : Icon::Plus;
        if (Pill::DropPill(ui, poseId, poseR, 0, poseIcon, poseLabel, ui.IsMenuOpen(poseId))) {
            Slate::MenuBuilder b;
            b.BeginSection("Transform Tool");
            b.AddEntry("Move", Icon::Plus, [this] { m_gizmo.SetMode(GizmoMode::Translate); },
                       Checked(m_gizmo.Mode() == GizmoMode::Translate, "W"));
            b.AddEntry("Rotate", Icon::Refresh, [this] { m_gizmo.SetMode(GizmoMode::Rotate); },
                       Checked(m_gizmo.Mode() == GizmoMode::Rotate, "E"));
            b.EndSection();
            b.BeginSection("Soft FK");
            {
                Slate::MenuEntryOptions soft;
                soft.tooltip = "How much a rotation bleeds into neighbouring bones, so one\n"
                               "control bends the whole region (head turn flows into the neck).";
                b.AddEntry("Off", Icon::None, [this] { m_softFK = 0.0f; },
                           Checked(m_softFK <= 0.0f));
                b.AddEntry("Subtle", Icon::None, [this] { m_softFK = 0.25f; },
                           Checked(m_softFK > 0.0f && m_softFK < 0.4f));
                b.AddEntry("Natural", Icon::None, [this] { m_softFK = 0.5f; },
                           Checked(m_softFK >= 0.4f && m_softFK < 0.65f));
                b.AddEntry("Strong", Icon::None, [this] { m_softFK = 0.8f; },
                           Checked(m_softFK >= 0.65f));
            }
            b.EndSection();
            b.AddSeparator();
            {
                Slate::MenuEntryOptions reset;
                reset.enabled = !m_poseEdit.empty();
                reset.tooltip = "Return every bone to the bind pose.";
                b.AddEntry("Reset Pose", Icon::Reset, [this] { ResetPose(); }, reset);
            }
            ui.OpenMenuBelow(poseId, poseR, b.Build());
        }
        ui.Tooltip(poseId ^ 0x71Full, poseR,
                   "Transform Tool\nSelect a control, then Move (W) or Rotate (E) it to pose "
                   "the character.");
    }

    const f32 leftPillsRight = canPose ? poseR.Right() : showR.Right();
    if (bonesR.x > leftPillsRight + 8.0f) {
        Pill::PillChrome(ui, bonesR, false, false, ID("rigbuilder.vp.bones"));
        ui.LabelIn(bonesR, bones, t.text, Align::Center);
    }

    const Slate::Font& f = ui.uiFont();
    const char* hint = canPose ? "LMB Orbit / Pick    Wheel Zoom    W Move    E Rotate    F Frame"
                               : "LMB Orbit    Wheel Zoom    F Frame    R Reset";
    ui.drawList().AddText(f, {body.x + 12.0f, body.Bottom() - f.LineHeight() - 8.0f}, hint,
                          t.textDim);
}

void RigBuilderWindow::DrawSkeletonPanel(Slate::Context& ui, const Rect& body) {
    Slate::Theme& t = ui.theme();
    const Rect header{body.x, body.y, body.w, kHeaderH};
    ui.SearchBox(ID("rigbuilder.skeleton.search"), {header.x + 6.0f, header.y + 3.0f, header.w - 12.0f,
                                                    kHeaderH - 6.0f},
                 m_boneFilter, "Search bones...");

    const std::vector<RigBuilderJoint>& joints = m_character.joints;
    const f32 listTop = body.y + kHeaderH + 2.0f;
    const Rect list{body.x, listTop, body.w, std::max(0.0f, body.Bottom() - listTop)};
    if (!m_character.valid || joints.empty()) {
        ui.LabelIn({list.x, list.y + 6.0f, list.w, 22.0f},
                   m_character.valid ? "  No skeleton resolved for this character."
                                     : "  No character selected.",
                   t.textDim);
        return;
    }

    const int n = static_cast<int>(joints.size());
    std::vector<std::vector<int>> children(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) {
        const int p = joints[static_cast<size_t>(i)].parentIndex;
        if (p >= 0 && p < n) children[static_cast<size_t>(p)].push_back(i);
    }

    // Visible rows: the expanded tree, or every match when filtering (flat).
    struct Row { int joint; int depth; };
    std::vector<Row> rows;
    rows.reserve(static_cast<size_t>(n));
    const std::string needle = Lower(m_boneFilter);
    if (!needle.empty()) {
        for (int i = 0; i < n; ++i) {
            if (Lower(joints[static_cast<size_t>(i)].name).find(needle) != std::string::npos)
                rows.push_back({i, 0});
        }
    } else {
        std::vector<Row> stack;
        for (int i = n - 1; i >= 0; --i) {
            const int p = joints[static_cast<size_t>(i)].parentIndex;
            if (p < 0 || p >= n) stack.push_back({i, 0});
        }
        while (!stack.empty()) {
            const Row r = stack.back();
            stack.pop_back();
            rows.push_back(r);
            if (!m_jointExpanded[static_cast<size_t>(r.joint)]) continue;
            const auto& kids = children[static_cast<size_t>(r.joint)];
            for (auto it = kids.rbegin(); it != kids.rend(); ++it) stack.push_back({*it, r.depth + 1});
        }
    }
    if (rows.empty()) {
        ui.LabelIn({list.x, list.y + 6.0f, list.w, 22.0f}, "  No matching bones", t.textDim);
        m_skeletonScroll = 0.0f;
        return;
    }

    ui.PushClip(list);
    const size_t first =
        std::min(rows.size(), static_cast<size_t>(std::max(0.0f, m_skeletonScroll) / kListRow));
    f32 y = list.y + static_cast<f32>(first) * kListRow - m_skeletonScroll;
    for (size_t ri = first; ri < rows.size() && y < list.Bottom(); ++ri, y += kListRow) {
        const int j = rows[ri].joint;
        const RigBuilderJoint& joint = joints[static_cast<size_t>(j)];
        const f32 indent = static_cast<f32>(rows[ri].depth) * 14.0f;
        if (ri % 2 == 0) ui.drawList().AddRectFilled({body.x, y, body.w, kListRow}, t.listRowAlt);
        const Rect row{body.x + 4.0f, y, body.w - 8.0f, kListRow};
        const u64 rowId = ID("rigbuilder.bone") ^ (static_cast<u64>(j) * 0x9E3779B97F4A7C15ull);
        const bool rowHovered = row.Contains(ui.mouse()) && list.Contains(ui.mouse());
        if (rowHovered) ui.RequestCursor(CursorShape::Hand);
        if (rowHovered && ui.mousePressed(0)) m_pressedRow = rowId;
        bool clicked = false;
        if (m_pressedRow == rowId && ui.mouseReleased(0)) {
            clicked = rowHovered;
            m_pressedRow = 0;
        }
        const bool hasChildren = !children[static_cast<size_t>(j)].empty();
        const Rect chevron{row.x + indent, row.y, 14.0f, row.h};
        if (needle.empty() && hasChildren && clicked && chevron.Contains(ui.mouse())) {
            m_jointExpanded[static_cast<size_t>(j)] ^= 1;
            clicked = false;
        }
        if (clicked) m_selectedJoint = j;
        const bool selected = j == m_selectedJoint;
        if (selected) {
            ui.drawList().AddRectFilledRounded(row, t.selectionBg, t.radius.sm);
        } else if (rowHovered) {
            ui.drawList().AddRectFilledRounded(row, t.surface2, t.radius.sm);
        }
        if (needle.empty() && hasChildren) {
            Slate::DrawIcon(ui, {chevron.x + 1.0f, chevron.y + 2.0f, 12.0f, 12.0f},
                            m_jointExpanded[static_cast<size_t>(j)] ? Icon::ChevronDown
                                                                    : Icon::ChevronRight,
                            t.textDim);
        }
        const Color ink = selected ? t.selectionText : t.text;
        Slate::DrawIcon(ui, {row.x + indent + 14.0f, row.y + (row.h - 16.0f) * 0.5f, 16.0f, 16.0f},
                        Icon::Skeleton, selected ? t.selectionText : t.textDim);
        const Slate::Font& font = ui.font();
        const f32 textX = row.x + indent + 14.0f + t.space.xs + 16.0f + t.space.sm;
        const f32 textY = row.y + (row.h - font.LineHeight()) * 0.5f;
        ui.Label({textX, textY}, joint.name, ink);
        // Mapped bones carry their rig slot, right-aligned clear of the
        // scrollbar; drawn at an exact position (no label inset) so it never
        // clips, and only when it fits beside the bone name.
        if (const int slot = SlotOfJoint(j); slot >= 0) {
            const std::string& tag = m_mapSlots[static_cast<size_t>(slot)].displayName;
            const f32 tagW = font.Measure(tag).x;
            const f32 tagX = row.Right() - 14.0f - tagW;
            const f32 nameEnd = textX + font.Measure(joint.name).x + 16.0f;
            if (tagX > nameEnd) {
                ui.drawList().AddText(font, {tagX, textY}, tag,
                                      selected ? t.selectionText : t.accent.WithAlpha(220));
            }
        }
    }
    ui.PopClip();
    m_skeletonScroll = ui.VerticalScroll(ID("rigbuilder.skeleton.list"), list,
                                         static_cast<f32>(rows.size()) * kListRow, m_skeletonScroll);
}

void RigBuilderWindow::DrawDetailsPanel(Slate::Context& ui, const Rect& body) {
    Slate::Theme& t = ui.theme();
    ui.PushClip(body);
    const f32 startY = body.y + 8.0f - m_detailsScroll;
    DetailsLayout d{ui, body, body.x + 12.0f, body.w - 24.0f, startY};

    // Name row (like the Inspector's selected-actor row).
    ui.Heading({d.x, d.y, d.w, 24.0f}, m_character.valid ? m_character.name : "No character selected",
               m_character.valid ? t.text : t.textDim);
    d.y += 32.0f;

    if (m_character.valid) {
        d.Section("Character");
        d.ReadOnly("Skeletal Mesh", m_character.meshPath);
        d.ReadOnly("Mesh Parts", std::to_string(m_character.partCount));
        d.ReadOnly("Material Slots", std::to_string(m_character.materialCount));
        d.ReadOnly("Bones", std::to_string(m_character.joints.size()));
        d.ReadOnly("Luma Rig",
                   m_rig.success ? m_rig.name + " (" + std::to_string(m_rig.controls.size()) +
                                       " controls)" + (m_loadedFromImport ? "  \xc2\xb7 imported" : "")
                                 : std::string("(not built)"));

        d.Section("Selected Bone");
        const int n = static_cast<int>(m_character.joints.size());
        if (m_selectedJoint >= 0 && m_selectedJoint < n) {
            const RigBuilderJoint& j = m_character.joints[static_cast<size_t>(m_selectedJoint)];
            int childCount = 0;
            for (const RigBuilderJoint& other : m_character.joints)
                if (other.parentIndex == m_selectedJoint) ++childCount;
            d.ReadOnly("Name", j.name);
            d.ReadOnly("Index", std::to_string(m_selectedJoint));
            d.ReadOnly("Parent", j.parentIndex >= 0 && j.parentIndex < n
                                     ? m_character.joints[static_cast<size_t>(j.parentIndex)].name
                                     : std::string("(root)"));
            d.ReadOnly("Children", std::to_string(childCount));
            const int slot = SlotOfJoint(m_selectedJoint);
            d.ReadOnly("Rig Slot", slot >= 0 ? m_mapSlots[static_cast<size_t>(slot)].displayName
                                             : std::string("(unmapped)"));
            char buf[96];
            std::snprintf(buf, sizeof(buf), "X %.3f   Y %.3f   Z %.3f",
                          static_cast<double>(j.localPosition[0]),
                          static_cast<double>(j.localPosition[1]),
                          static_cast<double>(j.localPosition[2]));
            d.ReadOnly("Bind Location", buf);
        } else {
            d.Note("Select a bone in the Skeleton panel.", t.textDim);
        }
    }

    d.Section("Viewport");
    {
        Slate::SpinBoxOptions deg;
        deg.speed = 0.5;
        deg.suffix = "\xc2\xb0";
        f32 yawDeg = m_yaw * kRadToDeg;
        if (d.Float("Yaw", ID("rigbuilder.details.yaw"), yawDeg, deg)) m_yaw = yawDeg / kRadToDeg;
        Slate::SpinBoxOptions pitchOpt = deg;
        pitchOpt.min = -83.0;
        pitchOpt.max = 83.0;
        f32 pitchDeg = m_pitch * kRadToDeg;
        if (d.Float("Pitch", ID("rigbuilder.details.pitch"), pitchDeg, pitchOpt))
            m_pitch = pitchDeg / kRadToDeg;
        Slate::SpinBoxOptions zoomOpt;
        zoomOpt.min = 0.2;
        zoomOpt.max = 8.0;
        zoomOpt.speed = 0.01;
        d.Float("Zoom", ID("rigbuilder.details.zoom"), m_zoom, zoomOpt);
        d.Check("Show Mesh", ID("rigbuilder.details.mesh"), m_showMesh);
        d.Check("Show Skeleton", ID("rigbuilder.details.skeleton"), m_showSkeleton);
        d.Check("Show Grid", ID("rigbuilder.details.grid"), m_showGrid);
    }
    ui.PopClip();
    const f32 contentH = d.y + m_detailsScroll - body.y + 8.0f;
    m_detailsScroll = ui.VerticalScroll(ID("rigbuilder.details.scroll"), body, contentH, m_detailsScroll);
}

void RigBuilderWindow::DrawConsolePanel(Slate::Context& ui, const Rect& body) {
    Slate::Theme& t = ui.theme();
    const Rect header{body.x, body.y, body.w, kHeaderH};
    const Rect clearR{header.x + 6.0f, header.y + 3.0f, 64.0f, kHeaderH - 6.0f};
    if (ui.Button(ID("rigbuilder.console.clear"), clearR, "Clear")) {
        m_messages.clear();
        m_consoleScroll = 0.0f;
    }
    ui.LabelIn({clearR.Right() + 10.0f, header.y, header.w - clearR.w - 22.0f, kHeaderH},
               std::to_string(m_messages.size()) + (m_messages.size() == 1 ? " message" : " messages"),
               t.textDim);
    ui.Panel({body.x, header.Bottom(), body.w, 1.0f}, t.separator);

    const Rect list{body.x, header.Bottom() + 1.0f, body.w, std::max(0.0f, body.Bottom() - header.Bottom() - 1.0f)};
    if (m_messages.empty()) {
        ui.LabelIn({list.x, list.y + 6.0f, list.w, 22.0f},
                   "  Rig messages (validation, rig builds) appear here.", t.textDim);
        return;
    }
    constexpr f32 kLine = 22.0f;
    ui.PushClip(list);
    f32 y = list.y - m_consoleScroll;
    for (size_t i = 0; i < m_messages.size(); ++i, y += kLine) {
        if (y + kLine < list.y || y > list.Bottom()) continue;
        const Message& m = m_messages[i];
        if (i % 2 == 0) ui.drawList().AddRectFilled({body.x, y, body.w, kLine}, t.listRowAlt);
        const Color tint = m.severity == 3 ? t.error
                           : m.severity == 2 ? t.warning
                           : m.severity == 1 ? t.success
                                             : t.textDim;
        Slate::DrawIcon(ui, {body.x + 8.0f, y + 4.0f, 14.0f, 14.0f},
                        m.severity == 1 ? Icon::Check : Icon::Dot, tint);
        ui.LabelIn({body.x + 28.0f, y, body.w - 36.0f, kLine}, m.text,
                   m.severity >= 2 ? tint : t.text);
    }
    ui.PopClip();
    m_consoleScroll = ui.VerticalScroll(ID("rigbuilder.console.list"), list,
                                        static_cast<f32>(m_messages.size()) * kLine, m_consoleScroll);
}

void RigBuilderWindow::DrawRigPanel(Slate::Context& ui, const Rect& body) {
    Slate::Theme& t = ui.theme();
    if (!m_rig.success || m_rig.controls.empty()) {
        DrawPendingPanel(ui, body, "Luma Rig",
                         m_character.valid
                             ? "Map the required bones, then Build Rig to\n"
                               "generate the Luma control rig."
                             : "Select a character to build its Luma rig.");
        if (m_character.valid && !m_character.joints.empty()) {
            const Rect buildR{body.x + body.w * 0.5f - 60.0f, body.y + body.h * 0.5f + 44.0f, 120.0f, 28.0f};
            if (ui.IconTextButton(ID("rigbuilder.rig.build.empty"), buildR, Icon::Cube, "Build Rig",
                                  t.accent, true)) {
                BuildRig();
            }
        }
        return;
    }

    // Header: rig name + control count + rebuild.
    const Rect header{body.x, body.y, body.w, kHeaderH};
    ui.Panel(header, t.surface1);
    ui.Panel({header.x, header.Bottom() - 1.0f, header.w, 1.0f}, t.separator);
    const Rect buildR{header.Right() - 96.0f, header.y + 3.0f, 90.0f, kHeaderH - 6.0f};
    if (ui.IconTextButton(ID("rigbuilder.rig.rebuild"), buildR, Icon::Refresh, "Rebuild", t.text)) {
        BuildRig();
    }
    ui.Tooltip(ID("rigbuilder.rig.rebuild.tip"), buildR,
               "Rebuild Rig\nRegenerate the control rig from the current bone mapping.");
    ui.LabelIn({header.x + 8.0f, header.y, buildR.x - header.x - 14.0f, kHeaderH},
               m_rig.name + "   \xc2\xb7   " + std::to_string(m_rig.controls.size()) + " controls" +
                   (m_loadedFromImport ? "   \xc2\xb7   imported" : ""),
               t.text);

    constexpr f32 kBand = 24.0f;
    constexpr f32 kRow = 24.0f;
    const Rect list{body.x, header.Bottom() + 1.0f, body.w,
                    std::max(0.0f, body.Bottom() - header.Bottom() - 1.0f)};
    const f32 x = body.x + 10.0f;
    const f32 w = body.w - 20.0f;
    ui.PushClip(list);
    f32 y = list.y - m_rigScroll;
    std::string category;
    for (size_t i = 0; i < m_rig.controls.size(); ++i) {
        const Rig::RigControl& c = m_rig.controls[i];
        if (c.category != category) {
            category = c.category;
            if (y + kBand >= list.y && y <= list.Bottom()) {
                const Rect band{body.x, y, body.w, kBand};
                ui.Panel(band, t.surface2);
                ui.Panel({band.x, band.Bottom() - 1.0f, band.w, 1.0f}, t.separator);
                ui.Panel({band.x, band.y, 2.0f, band.h}, t.accent);
                ui.Heading({x, y, w, kBand}, category.empty() ? "Controls" : category, t.text);
            }
            y += kBand;
        }
        if (y + kRow < list.y || y > list.Bottom()) {
            y += kRow;
            continue;
        }
        const int idx = static_cast<int>(i);
        const Rect row{body.x + 4.0f, y, body.w - 8.0f, kRow};
        const u64 rowId = ID("rigbuilder.ctrl") ^ (static_cast<u64>(i + 1) * 0x9E3779B97F4A7C15ull);
        const bool rowHovered = row.Contains(ui.mouse()) && list.Contains(ui.mouse());
        if (rowHovered && ui.mousePressed(0)) m_pressedRow = rowId;
        if (m_pressedRow == rowId && ui.mouseReleased(0)) {
            if (rowHovered) {
                m_selectedControl = idx;
                if (c.drivenJoint >= 0 && c.drivenJoint < static_cast<int>(m_character.joints.size())) {
                    m_selectedJoint = c.drivenJoint;
                    for (int p = m_character.joints[static_cast<size_t>(c.drivenJoint)].parentIndex;
                         p >= 0 && p < static_cast<int>(m_character.joints.size());
                         p = m_character.joints[static_cast<size_t>(p)].parentIndex) {
                        m_jointExpanded[static_cast<size_t>(p)] = 1;
                    }
                }
            }
            m_pressedRow = 0;
        }
        if (i % 2 == 0) ui.drawList().AddRectFilled({body.x, y, body.w, kRow}, t.listRowAlt);
        if (idx == m_selectedControl) {
            ui.drawList().AddRectFilledRounded(row, t.selectionBg, t.radius.sm);
        } else if (rowHovered) {
            ui.drawList().AddRectFilledRounded(row, t.surface2, t.radius.sm);
        }
        // Control color swatch (the color it draws with in the viewport).
        auto chan = [](f32 v) {
            return static_cast<u8>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f);
        };
        const Color swatch = Color::RGB(chan(c.color.x), chan(c.color.y), chan(c.color.z));
        ui.PanelRounded({x, y + kRow * 0.5f - 5.0f, 10.0f, 10.0f}, swatch, 2.0f);
        const bool sel = idx == m_selectedControl;
        ui.LabelIn({x + 18.0f, y, w * 0.56f, kRow}, c.name, sel ? t.selectionText : t.text);
        const std::string driven =
            c.drivenJoint >= 0 && c.drivenJoint < static_cast<int>(m_character.joints.size())
                ? m_character.joints[static_cast<size_t>(c.drivenJoint)].name
                : std::string("\xe2\x80\x94");  // em dash: pole vectors drive no bone
        ui.LabelIn({x + 18.0f + w * 0.56f, y, w * 0.44f - 18.0f, kRow}, driven, t.textDim,
                   Align::Right);
        y += kRow;
    }
    ui.PopClip();
    m_rigScroll = ui.VerticalScroll(ID("rigbuilder.rig.list"), list, y + m_rigScroll - list.y,
                                    m_rigScroll);
}

void RigBuilderWindow::DrawAnimationPanel(Slate::Context& ui, const Rect& body) {
    Slate::Theme& t = ui.theme();
    if (!m_character.valid) {
        DrawPendingPanel(ui, body, "Animation",
                         "Select a character to play animation on it\nthrough the Luma rig.");
        return;
    }
    if (!m_clipsLoaded && listClips) {
        m_clips = listClips();
        m_clipsLoaded = true;
    }
    const bool haveClip = m_selectedClip >= 0 && m_selectedClip < static_cast<int>(m_clips.size());

    // Clip slot: the engine asset-picker control (thumbnail + dropdown), like
    // the Inspector's Static Mesh / Material slots.
    constexpr f32 kThumb = 48.0f;
    constexpr f32 kLabelW = 54.0f;
    const Rect slot{body.x, body.y, body.w, kThumb + 12.0f};
    ui.Panel(slot, t.surface1);
    ui.Panel({slot.x, slot.Bottom() - 1.0f, slot.w, 1.0f}, t.separator);
    const f32 sx = slot.x + 8.0f;
    ui.LabelIn({sx, slot.y + (kThumb - 18.0f) * 0.5f + 6.0f, kLabelW - 4.0f, 18.0f}, "Clip", t.textDim);
    const std::string clipName = haveClip ? m_clips[static_cast<size_t>(m_selectedClip)].name
                                          : std::string("None");
    const std::string clipPath = haveClip ? m_clips[static_cast<size_t>(m_selectedClip)].path
                                          : std::string{};
    const Rect thumb{sx + kLabelW, slot.y + 6.0f, kThumb, kThumb};
    const bool thumbHover = thumb.Contains(ui.mouse());
    ui.PanelRoundedBordered(thumb, t.surface2, thumbHover ? t.focusRing : t.outline, t.radius.sm,
                            thumbHover ? t.border.thick : t.border.hairline);
    const TextureHandle clipThumb =
        haveClip && assetThumbnail ? assetThumbnail(clipPath) : TextureHandle{0};
    if (clipThumb) ui.Image(clipThumb, thumb.Inset(2.0f, 2.0f));
    else Slate::DrawIcon(ui, thumb.Inset(12.0f, 12.0f), Icon::AnimationClip,
                         haveClip ? t.textDim : t.textDisabled);

    const f32 pcx = thumb.Right() + 6.0f;
    const Rect pick{pcx, slot.y + 6.0f, std::max(slot.Right() - pcx - 8.0f, 60.0f), 24.0f};
    const u64 pickId = ID("rigbuilder.anim.clippick");
    const bool pickHover = pick.Contains(ui.mouse());
    const bool pickOpen = ui.IsMenuOpen(pickId);
    ui.PanelRoundedBordered(pick, pickHover || pickOpen ? t.surface4 : t.surface3,
                            pickOpen ? t.focusRing : t.outline, t.radius.sm, t.border.hairline);
    Slate::DrawIcon(ui, {pick.x + 6.0f, pick.y + 4.0f, 16.0f, 16.0f}, Icon::AnimationClip,
                    haveClip ? t.textDim : t.textDisabled);
    ui.LabelIn({pick.x + 28.0f, pick.y, pick.w - 48.0f, pick.h}, clipName,
               haveClip ? t.text : t.textDim);
    Slate::DrawIcon(ui, {pick.Right() - 20.0f, pick.y + 5.0f, 14.0f, 14.0f}, Icon::ChevronDown,
                    t.textDim);
    if (pickHover && ui.mousePressed(0) && !pickOpen) {
        if (listClips) m_clips = listClips();  // refresh on open
        Slate::MenuBuilder b;
        b.BeginSection("Animation Clips");
        b.AddEntry("None", Icon::Close, [this] {
            m_selectedClip = -1;
            m_animPlaying = false;
            m_animPose.clear();
        });
        for (size_t i = 0; i < m_clips.size(); ++i) {
            const std::string path = m_clips[i].path;
            auto thumbProvider = assetThumbnail;
            const Slate::MenuIcon icon = Slate::MenuIcon::Thumbnail(
                [thumbProvider, path] {
                    return thumbProvider ? thumbProvider(path) : TextureHandle{0};
                },
                Icon::AnimationClip);
            b.AddEntry(m_clips[i].name, icon, [this, i] {
                m_selectedClip = static_cast<int>(i);
                m_animTime = 0.0;
                m_animDuration = 0.0;
                m_animPlaying = true;
            }, {.tooltip = m_clips[i].path});
        }
        b.EndSection();
        Slate::MenuOptions options;
        options.searchable = true;
        options.searchHint = "Search clips";
        options.iconSize = 32.0f;
        options.maxHeight = ui.displayHeight() * 0.45f;
        ui.OpenMenuBelow(pickId, pick, b.Build(), options);
    }
    ui.Tooltip(pickId ^ 0x7177ull, pick,
               haveClip ? clipPath + "\nPlayed on this character through the Luma rig."
                        : "Pick an animation clip to play on this character.");

    // Transport bar: Play/Pause, Stop, loop, refresh, time read-out.
    const Rect bar{body.x, slot.Bottom(), body.w, 34.0f};
    ui.Panel(bar, t.surface1);
    ui.Panel({bar.x, bar.Bottom() - 1.0f, bar.w, 1.0f}, t.separator);
    f32 bx = bar.x + 8.0f;
    const f32 by = bar.y + 4.0f;
    auto tbBtn = [&](std::string_view id, Icon icon, std::string_view label, Color tint, bool on) {
        const Rect r{bx, by, 30.0f + (label.empty() ? 0.0f : ui.uiFont().Measure(label).x + 8.0f), 26.0f};
        const bool clicked = ui.IconTextButton(ID(id), r, icon, label, tint, on);
        bx = r.Right() + 4.0f;
        return clicked;
    };
    if (tbBtn("rigbuilder.anim.play", m_animPlaying ? Icon::Pause : Icon::Play,
              m_animPlaying ? "Pause" : "Play", t.success, m_animPlaying) &&
        haveClip) {
        m_animPlaying = !m_animPlaying;
    }
    if (tbBtn("rigbuilder.anim.stop", Icon::Stop, {}, t.text, false)) {
        m_animPlaying = false;
        m_animTime = 0.0;
    }
    if (tbBtn("rigbuilder.anim.loop", Icon::Refresh, "Loop", m_animLooping ? t.accent : t.textDim,
              m_animLooping)) {
        m_animLooping = !m_animLooping;
    }
    // Time read-out, right-aligned.
    if (haveClip && m_animDuration > 0.0) {
        char buf[48];
        std::snprintf(buf, sizeof(buf), "%.2f / %.2f s", m_animTime, m_animDuration);
        ui.LabelIn({bar.Right() - 128.0f, bar.y, 120.0f, bar.h}, buf, t.textDim, Align::Right);
    }

    // Scrubber.
    const Rect scrub{body.x + 8.0f, bar.Bottom() + 6.0f, body.w - 16.0f, 16.0f};
    if (haveClip && m_animDuration > 0.0) {
        ui.PanelRounded({scrub.x, scrub.y + 6.0f, scrub.w, 4.0f}, t.recessed, 2.0f);
        const f32 frac = static_cast<f32>(std::clamp(m_animTime / m_animDuration, 0.0, 1.0));
        ui.PanelRounded({scrub.x, scrub.y + 6.0f, scrub.w * frac, 4.0f}, t.accent, 2.0f);
        const f32 hx = scrub.x + scrub.w * frac;
        ui.PanelRounded({hx - 4.0f, scrub.y + 2.0f, 8.0f, 12.0f}, t.text, 4.0f);
        if (scrub.Contains(ui.mouse()) && ui.isMouseDown(0)) {
            const f32 f = std::clamp((ui.mouse().x - scrub.x) / scrub.w, 0.0f, 1.0f);
            m_animTime = static_cast<f64>(f) * m_animDuration;
            m_animPlaying = false;  // scrubbing pauses playback
        }
    }

    // Status line under the scrubber.
    const f32 infoY = scrub.Bottom() + 10.0f;
    if (!haveClip) {
        ui.LabelIn({body.x + 8.0f, infoY, body.w - 16.0f, 20.0f},
                   m_clips.empty() ? "No animation clips in the project."
                                   : "Pick a clip above to play it on this character.",
                   t.textDim);
    } else {
        const bool posed = !m_animPose.empty();
        ui.LabelIn({body.x + 8.0f, infoY, body.w - 16.0f, 20.0f},
                   posed ? "Playing through the Luma rig \xe2\x80\x94 retargeted to this character."
                         : "This clip could not be posed on this character.",
                   posed ? t.textDim : t.warning);
    }
}

void RigBuilderWindow::DrawTimelinePanel(Slate::Context& ui, const Rect& body) {
    Slate::Theme& t = ui.theme();
    if (!m_character.valid || !m_rig.success) {
        DrawPendingPanel(ui, body, "Timeline",
                         m_character.valid
                             ? "Build the rig (Rig menu), then pose and key\nthe character here."
                             : "Select a character and build its rig\nto author animation.");
        return;
    }
    const f64 dur = std::max(m_authorDuration, 1e-3);
    const f64 frame = 1.0 / std::max(m_authorFps, 1);
    const int curFrame = static_cast<int>(std::lround(m_playhead / frame));
    const int totalFrames = static_cast<int>(std::lround(dur / frame));
    Slate::DrawList& dl = ui.drawList();

    // AAA sequencer palette (derived so it reads in light + dark themes).
    const Color kKeyFill = Color::RGBA(247, 178, 86, 255);    // luma-orange keyframe
    const Color kKeySel = Color::RGBA(255, 214, 140, 255);    // selected-track keyframe
    const Color kKeyEdge = Color::RGBA(22, 17, 11, 230);      // crisp dark outline
    const Color kMaster = Color::RGBA(206, 212, 226, 255);    // summary-row keyframe
    const Color kMasterEdge = Color::RGBA(18, 20, 26, 230);
    const Color kZebra = Color::RGBA(255, 255, 255, 8);       // faint row stripe
    const Color kRange = Color::RGBA(255, 255, 255, 10);      // clip range band
    const Color kPlayBand = Color::RGBA(248, 170, 72, 26);    // playhead column glow
    const Color kMinorTick = Color::RGBA(255, 255, 255, 20);

    // ---- Transport bar (gradient header with a soft drop shadow) --------------------
    const Rect bar{body.x, body.y, body.w, 38.0f};
    dl.AddRectFilledGradient(bar, t.surface2, t.surface1);
    dl.AddRectFilled({bar.x, bar.Bottom() - 1.0f, bar.w, 1.0f}, t.separator);
    f32 bx = bar.x + 8.0f;
    const f32 by = bar.y + 6.0f;
    const f32 bh = 26.0f;
    auto group = [&](f32 pad) { bx += pad; };
    auto sep = [&]() {
        dl.AddRectFilled({bx + 2.0f, by + 2.0f, 1.0f, bh - 4.0f}, t.separator);
        bx += 9.0f;
    };
    auto btn = [&](std::string_view id, Icon icon, std::string label, Color tint, bool on,
                   std::string_view tip, f32 extra = 0.0f) -> bool {
        const f32 w = 28.0f + extra + (label.empty() ? 0.0f : ui.uiFont().Measure(label).x + 8.0f);
        const Rect r{bx, by, w, bh};
        const bool c = ui.IconTextButton(ID(id), r, icon, label, tint, on);
        if (!tip.empty()) ui.Tooltip(ID(std::string(id) + ".t"), r, tip);
        bx = r.Right() + 3.0f;
        return c;
    };
    // Playback cluster.
    if (btn("rb.tl.start", Icon::None, "|<", t.textDim, false, "To Start")) {
        m_playhead = 0.0;
        m_authorPlaying = false;
        SeedPoseFromAuthor();
    }
    if (btn("rb.tl.prev", Icon::None, "<", t.textDim, false, "Previous Key")) StepToKey(false);
    if (btn("rb.tl.play", m_authorPlaying ? Icon::Pause : Icon::Play, "", t.success, m_authorPlaying,
            m_authorPlaying ? "Pause" : "Play", 6.0f))
        m_authorPlaying = !m_authorPlaying;
    if (btn("rb.tl.next", Icon::None, ">", t.textDim, false, "Next Key")) StepToKey(true);
    if (btn("rb.tl.end", Icon::None, ">|", t.textDim, false, "To End")) {
        m_playhead = dur;
        m_authorPlaying = false;
        SeedPoseFromAuthor();
    }
    if (btn("rb.tl.loop", Icon::Refresh, "", m_authorLoop ? t.accent : t.textDim, m_authorLoop,
            "Loop"))
        m_authorLoop = !m_authorLoop;
    sep();
    // Keying cluster.
    if (btn("rb.tl.key", Icon::Plus, "Key", t.accent, false,
            "Set Key (S)\nKeyframe the whole current pose at the playhead."))
        SetKeyAtPlayhead(false);
    if (btn("rb.tl.keysel", Icon::Plus, "Sel", t.text, m_selectedControl >= 0,
            "Key Selected\nKeyframe only the selected control's bone."))
        SetKeyAtPlayhead(true);
    if (btn("rb.tl.del", Icon::Trash, "", t.warning, false,
            "Delete Key\nRemove keys at the playhead."))
        DeleteKeyAtPlayhead(false);
    sep();
    if (btn("rb.tl.save", Icon::Save, "Save", m_authorClip.tracks.empty() ? t.textDisabled : t.success,
            false, "Save Animation\nWrite this clip to the project as a .lanim asset."))
        SaveAnimation();
    sep();
    // Frame-rate + duration cluster.
    if (btn("rb.tl.fps", Icon::None, std::to_string(m_authorFps) + " fps", t.textDim, false,
            "Frame rate (click to cycle 24 / 30 / 60)"))
        m_authorFps = m_authorFps == 24 ? 30 : (m_authorFps == 30 ? 60 : 24);
    if (btn("rb.tl.durm", Icon::Minus, "", t.textDim, false, "Shorten clip"))
        m_authorDuration = std::max(frame * 2.0, m_authorDuration - 0.5);
    {
        char db[24];
        std::snprintf(db, sizeof(db), "%.1fs", m_authorDuration);
        ui.LabelIn({bx, by, 36.0f, bh}, db, t.textDim, Align::Center);
        bx += 38.0f;
    }
    if (btn("rb.tl.durp", Icon::Plus, "", t.textDim, false, "Lengthen clip"))
        m_authorDuration += 0.5;
    group(0.0f);
    // Clip-name chip (like Unreal's sequence name), left of the timecode.
    const f32 tcW = 150.0f;
    {
        const std::string clip =
            m_authorClip.name.empty() ? (m_character.name + "_Anim*") : (m_authorClip.name + "*");
        const f32 cw = std::min(ui.uiFont().Measure(clip).x + 18.0f, 180.0f);
        const Rect cc{bar.Right() - tcW - 8.0f - 8.0f - cw, by, cw, bh};
        dl.AddRectFilledRounded(cc, t.surface3, 5.0f);
        Slate::DrawIcon(ui, {cc.x + 7.0f, cc.y + (bh - 13.0f) * 0.5f, 13.0f, 13.0f},
                        Icon::AnimationClip, t.textDim);
        ui.LabelIn({cc.x + 24.0f, cc.y, cw - 28.0f, bh}, clip, t.text);
    }
    // Timecode read-out: a recessed rounded chip, frame count in the accent.
    {
        const Rect tc{bar.Right() - tcW - 8.0f, by, tcW, bh};
        dl.AddRectFilledRounded(tc, t.recessed, 5.0f);
        dl.AddRectOutlineRounded(tc, t.outline, 1.0f, 5.0f);
        ui.LabelIn({tc.x + 10.0f, tc.y, 44.0f, tc.h}, "FRAME", t.textDisabled);
        char fbuf[20];
        std::snprintf(fbuf, sizeof(fbuf), "%03d / %03d", curFrame, totalFrames);
        ui.LabelIn({tc.x + 50.0f, tc.y, tcW - 58.0f, tc.h}, fbuf, t.accent, Align::Right);
    }

    // ---- Time ruler -----------------------------------------------------------------
    const f32 labelW = 146.0f;
    const Rect ruler{body.x, bar.Bottom(), body.w, 24.0f};
    dl.AddRectFilledGradient(ruler, t.surface2, t.surface1);
    const f32 trackX0 = body.x + labelW;
    const f32 trackW = std::max(body.Right() - 10.0f - trackX0, 10.0f);
    auto timeToX = [&](f64 tt) { return trackX0 + static_cast<f32>(tt / dur) * trackW; };
    auto xToTime = [&](f32 x) {
        return std::clamp(static_cast<f64>(x - trackX0) / trackW, 0.0, 1.0) * dur;
    };
    const f32 rangeH = 14.0f;  // bottom range strip (sequencer minimap)
    const Rect area{body.x, ruler.Bottom(), body.w,
                    std::max(body.Bottom() - rangeH - ruler.Bottom(), 0.0f)};

    // Clip-range band (0..duration) behind the ruler and tracks.
    dl.AddRectFilled({timeToX(0.0), ruler.y, timeToX(dur) - timeToX(0.0), ruler.h + area.h}, kRange);

    // Frame-numbered ruler (Unreal Sequencer style): minor tick per frame, a
    // major tick + padded frame label at a "nice" interval that stays readable.
    dl.PushClip({trackX0 - 1.0f, ruler.y, trackW + 10.0f, ruler.h});
    const f32 pxPerFrame = trackW / static_cast<f32>(std::max(totalFrames, 1));
    int labelStep = 1;
    for (int n : {1, 2, 5, 10, 15, 20, 30, 60, 120, 300, 600}) {
        labelStep = n;
        if (static_cast<f32>(n) * pxPerFrame >= 56.0f) break;
    }
    for (int fr = 0; fr <= totalFrames; ++fr) {
        const f32 x = timeToX(fr * frame);
        if (fr % labelStep == 0) {
            dl.AddRectFilled({x, ruler.y + 6.0f, 1.0f, ruler.h - 6.0f}, t.outline);
            char lb[12];
            std::snprintf(lb, sizeof(lb), "%04d", fr);
            dl.AddText(ui.uiFont(), {x + 4.0f, ruler.y + 4.0f}, lb, t.textDim);
        } else {
            dl.AddRectFilled({x, ruler.Bottom() - 4.0f, 1.0f, 4.0f}, kMinorTick);
        }
    }
    dl.PopClip();
    dl.AddRectFilled({ruler.x, ruler.Bottom() - 1.0f, ruler.w, 1.0f}, t.separator);

    // ---- Track area -----------------------------------------------------------------
    dl.AddRectFilled(area, t.surface0);
    const int selJoint =
        (m_selectedControl >= 0 && m_selectedControl < static_cast<int>(m_rig.controls.size()))
            ? m_rig.controls[static_cast<size_t>(m_selectedControl)].drivenJoint
            : -1;
    auto diamond = [&](f32 cx, f32 cy, f32 r, Color fill, Color edge) {
        const Slate::Vec2 pts[4] = {
            {cx, cy - r}, {cx + r, cy}, {cx, cy + r}, {cx - r, cy}};
        dl.AddConvexPolyFilled(pts, 4, fill);
        for (int i = 0; i < 4; ++i) dl.AddLine(pts[i], pts[(i + 1) % 4], edge, 1.0f);
    };

    dl.PushClip(area);
    // Track-name header column (slightly raised) with a divider.
    dl.AddRectFilled({area.x, area.y, labelW, area.h}, t.surface1);
    const f32 masterH = 24.0f;
    const f32 rowH = 22.0f;
    f32 ry = area.y;
    // Master / summary row.
    dl.AddRectFilled({area.x, ry, area.w, masterH}, kZebra);
    Slate::DrawIcon(ui, {area.x + 8.0f, ry + (masterH - 14.0f) * 0.5f, 14.0f, 14.0f}, Icon::Cube,
                    t.text);
    ui.LabelIn({area.x + 28.0f, ry, labelW - 34.0f, masterH}, "Summary", t.text);
    for (const LumaAnimationTrack& tk : m_authorClip.tracks)
        for (const auto& k : tk.rotations)
            diamond(timeToX(k.timeSeconds), ry + masterH * 0.5f, 4.5f, kMaster, kMasterEdge);
    dl.AddRectFilled({area.x, area.y + masterH, area.w, 1.0f}, t.separator);

    // Per-bone rows: a vertically scrolling list below the pinned Summary row.
    const f32 rowsTop = area.y + masterH + 1.0f;
    const f32 viewH = std::max(area.Bottom() - rowsTop, 0.0f);
    const f32 contentH = static_cast<f32>(m_authorClip.tracks.size()) * rowH;
    const f32 maxScroll = std::max(0.0f, contentH - viewH);
    const Rect rowsRect{area.x, rowsTop, area.w, viewH};
    if (rowsRect.Contains(ui.mouse()) && ui.scrollDelta() != 0.0f)
        m_timelineScroll -= ui.scrollDelta() * rowH;
    m_timelineScroll = std::clamp(m_timelineScroll, 0.0f, maxScroll);

    dl.PushClip(rowsRect);
    ry = rowsTop - m_timelineScroll;
    int rowIdx = 0;
    for (const LumaAnimationTrack& tk : m_authorClip.tracks) {
        if (ry + rowH >= rowsTop && ry <= area.Bottom()) {  // only draw visible rows
            const int j = static_cast<int>(tk.jointIndex);
            const bool sel = j == selJoint;
            const Rect row{area.x, ry, area.w, rowH};
            if (sel)
                dl.AddRectFilled(row, kPlayBand);
            else if (rowIdx % 2 == 1)
                dl.AddRectFilled(row, kZebra);
            if (sel) dl.AddRectFilled({area.x, ry, 3.0f, rowH}, t.accent);  // selection bar
            const std::string name = (j >= 0 && j < static_cast<int>(m_character.joints.size()))
                                         ? m_character.joints[static_cast<size_t>(j)].name
                                         : std::string("joint ") + std::to_string(j);
            Slate::DrawIcon(ui, {area.x + 12.0f, ry + (rowH - 12.0f) * 0.5f, 12.0f, 12.0f},
                            Icon::Skeleton, sel ? t.accent : t.textDim);
            ui.LabelIn({area.x + 30.0f, ry, labelW - 36.0f, rowH}, name, sel ? t.text : t.textDim);
            for (const auto& k : tk.rotations)
                diamond(timeToX(k.timeSeconds), ry + rowH * 0.5f, 4.5f, sel ? kKeySel : kKeyFill,
                        kKeyEdge);
            dl.AddRectFilled({area.x, ry + rowH - 1.0f, area.w, 1.0f}, Color::RGBA(255, 255, 255, 6));
        }
        ry += rowH;
        ++rowIdx;
    }
    dl.PopClip();

    // Scrollbar on the right edge when the list overflows.
    if (maxScroll > 0.0f && viewH > 0.0f) {
        const f32 thumbH = std::max(viewH * viewH / contentH, 18.0f);
        const f32 thumbY = rowsTop + (viewH - thumbH) * (m_timelineScroll / maxScroll);
        dl.AddRectFilledRounded({area.Right() - 5.0f, thumbY, 3.0f, thumbH}, t.outline, 1.5f);
    }

    dl.AddRectFilled({area.x + labelW, area.y, 1.0f, area.h}, t.separator);  // column divider
    if (m_authorClip.tracks.empty()) {
        ui.LabelIn({area.x + labelW + 16.0f, area.y + masterH + 12.0f, area.w - labelW - 32.0f, rowH},
                   "Pose the character, then press S (or Key) to add the first keyframe.",
                   t.textDim);
    }
    dl.PopClip();

    // ---- Playhead -------------------------------------------------------------------
    const f32 px = timeToX(m_playhead);
    dl.AddRectFilled({px - 0.5f, ruler.Bottom(), 1.5f, area.h}, kPlayBand);  // faint column
    dl.AddLine({px, ruler.y + 2.0f}, {px, area.Bottom()}, t.accent, 1.5f);
    // Rounded frame tag with a downward point, sitting in the ruler.
    {
        char tag[8];
        std::snprintf(tag, sizeof(tag), "%d", curFrame);
        const f32 tw = std::max(ui.uiFont().Measure(tag).x + 12.0f, 20.0f);
        const Rect tagR{px - tw * 0.5f, ruler.y + 1.0f, tw, ruler.h - 4.0f};
        dl.AddRectFilledRounded(tagR, t.accent, 3.0f);
        const Slate::Vec2 tip[3] = {{px - 4.0f, tagR.Bottom()},
                                    {px + 4.0f, tagR.Bottom()},
                                    {px, tagR.Bottom() + 4.0f}};
        dl.AddConvexPolyFilled(tip, 3, t.accent);
        ui.LabelIn(tagR, tag, t.surface0, Align::Center);
    }

    // ---- Bottom range strip (sequencer minimap) -------------------------------------
    const Rect rangeBar{body.x, area.Bottom(), body.w, rangeH};
    dl.AddRectFilledGradient(rangeBar, t.surface1, t.surface2);
    dl.AddRectFilled({rangeBar.x, rangeBar.y, rangeBar.w, 1.0f}, t.separator);
    const Rect win{trackX0, rangeBar.y + 3.0f, trackW, rangeH - 6.0f};
    dl.AddRectFilledRounded(win, t.surface4, 3.0f);
    dl.AddRectOutlineRounded(win, t.outline, 1.0f, 3.0f);
    const f32 mpx = trackX0 + static_cast<f32>(m_playhead / dur) * trackW;
    dl.AddRectFilled({mpx - 1.0f, rangeBar.y + 2.0f, 2.0f, rangeH - 4.0f}, t.accent);

    // Scrub by dragging in the ruler / track area (past the label column).
    const Rect scrubArea{trackX0, ruler.y, trackW + 10.0f, area.Bottom() - ruler.y};
    if (scrubArea.Contains(ui.mouse()) && ui.isMouseDown(0) && !ui.inputBlocked()) {
        const f64 tt = std::round(xToTime(ui.mouse().x) / frame) * frame;
        m_playhead = std::clamp(tt, 0.0, dur);
        m_authorPlaying = false;
        SeedPoseFromAuthor();
    }
}

void RigBuilderWindow::DrawPendingPanel(Slate::Context& ui, const Rect& body,
                                        std::string_view title, std::string_view description) {
    Slate::Theme& t = ui.theme();
    const f32 cy = body.y + body.h * 0.5f;
    Slate::DrawIcon(ui, {body.x + body.w * 0.5f - 18.0f, cy - 58.0f, 36.0f, 36.0f}, Icon::Skeleton,
                    t.textDisabled);
    ui.Heading({body.x, cy - 14.0f, body.w, 22.0f}, title, t.text, Align::Center);
    f32 y = cy + 10.0f;
    size_t start = 0;
    while (start <= description.size()) {
        const size_t end = description.find('\n', start);
        const std::string_view line =
            description.substr(start, end == std::string_view::npos ? std::string_view::npos : end - start);
        ui.LabelIn({body.x + 8.0f, y, body.w - 16.0f, 20.0f}, line, t.textDim, Align::Center);
        y += 20.0f;
        if (end == std::string_view::npos) break;
        start = end + 1;
    }
}

void RigBuilderWindow::DrawBoneMappingPanel(Slate::Context& ui, const Rect& body) {
    Slate::Theme& t = ui.theme();
    const std::vector<RigBuilderJoint>& joints = m_character.joints;
    if (!m_character.valid || joints.empty() || m_mapSlots.empty()) {
        DrawPendingPanel(ui, body, "Bone Mapping",
                         m_character.valid ? "No skeleton resolved for this character."
                                           : "Select a character to map its bones\n"
                                             "onto a Luma rig template.");
        return;
    }
    const int jointCount = static_cast<int>(joints.size());

    // Header: template picker + Auto-Map / Validate (icon-only when narrow).
    const Rect header{body.x, body.y, body.w, kHeaderH};
    std::vector<std::string> templates;
    int current = 0;
    for (int i = 0; i < static_cast<int>(std::size(Rig::kRigTemplates)); ++i) {
        templates.emplace_back(Rig::RigTemplateName(Rig::kRigTemplates[i]));
        if (Rig::kRigTemplates[i] == m_mapTemplate) current = i;
    }
    const f32 autoW = ui.uiFont().Measure("Auto-Map").x + 40.0f;
    const f32 validW = ui.uiFont().Measure("Validate").x + 40.0f;
    const bool compact = body.w < 120.0f + autoW + validW + 24.0f;
    const f32 btnAutoW = compact ? 30.0f : autoW;
    const f32 btnValidW = compact ? 30.0f : validW;
    const f32 comboW = std::max(80.0f, header.w - 12.0f - btnAutoW - btnValidW - 8.0f);
    const Rect comboR{header.x + 6.0f, header.y + 3.0f, comboW, kHeaderH - 6.0f};
    const int picked = ui.Combo(ID("rigbuilder.mapping.template"), comboR, templates, current);
    if (picked != current && picked >= 0 && picked < static_cast<int>(templates.size())) {
        SetMappingTemplate(Rig::kRigTemplates[picked]);
    }
    ui.Tooltip(ID("rigbuilder.mapping.template.tip"), comboR,
               "Rig Template\nThe Luma rig whose semantic slots this skeleton maps onto.");
    const Rect autoR{comboR.Right() + 4.0f, comboR.y, btnAutoW, comboR.h};
    if (ui.IconTextButton(ID("rigbuilder.mapping.auto"), autoR, Icon::Refresh,
                          compact ? std::string_view{} : std::string_view{"Auto-Map"}, t.text)) {
        AutoMap(true);
    }
    ui.Tooltip(ID("rigbuilder.mapping.auto.tip"), autoR,
               "Auto-Map Bones\nMatch bones to slots by name, known prefixes (mixamorig, Bip01, "
               "DEF-...), left/right side and hierarchy. Replaces manual assignments.");
    const Rect validR{autoR.Right() + 4.0f, comboR.y, btnValidW, comboR.h};
    if (ui.IconTextButton(ID("rigbuilder.mapping.validate"), validR, Icon::Check,
                          compact ? std::string_view{} : std::string_view{"Validate"}, t.success)) {
        ValidateMapping();
    }
    ui.Tooltip(ID("rigbuilder.mapping.validate.tip"), validR,
               "Validate Bone Mapping\nReport missing required slots, bones mapped twice and "
               "hierarchy mismatches to the Console.");

    // Summary: required coverage as a bar.
    int required = 0, requiredMapped = 0, mapped = 0;
    for (const Rig::BoneMappingSlot& s : m_mapSlots) {
        const bool on = s.jointIndex >= 0 && s.jointIndex < jointCount;
        mapped += on ? 1 : 0;
        required += s.required ? 1 : 0;
        requiredMapped += (s.required && on) ? 1 : 0;
    }
    const Rect summary{body.x + 6.0f, header.Bottom() + 2.0f, body.w - 12.0f, 18.0f};
    const std::string summaryText = "Required " + std::to_string(requiredMapped) + "/" +
                                    std::to_string(required) + "   \xc2\xb7   Mapped " +
                                    std::to_string(mapped) + "/" + std::to_string(m_mapSlots.size());
    ui.ProgressBar(summary, required ? static_cast<f32>(requiredMapped) / static_cast<f32>(required) : 1.0f,
                   summaryText);
    const f32 listTop = summary.Bottom() + 6.0f;
    ui.Panel({body.x, listTop - 1.0f, body.w, 1.0f}, t.separator);

    // Slot list, grouped by category bands.
    constexpr f32 kBand = 24.0f;
    constexpr f32 kSlotRow = 26.0f;
    const Rect list{body.x, listTop, body.w, std::max(0.0f, body.Bottom() - listTop)};
    const f32 x = body.x + 10.0f;
    const f32 w = body.w - 20.0f;
    const f32 nameCol = std::clamp(w * 0.42f, 104.0f, 170.0f);
    ui.PushClip(list);
    f32 y = list.y - m_mappingScroll;
    std::string category;
    int openMenuSlot = -1;
    Rect openMenuAnchor{};
    for (size_t i = 0; i < m_mapSlots.size(); ++i) {
        const Rig::BoneMappingSlot& slot = m_mapSlots[i];
        if (slot.category != category) {
            category = slot.category;
            if (y + kBand >= list.y && y <= list.Bottom()) {
                const Rect band{body.x, y, body.w, kBand};
                ui.Panel(band, t.surface2);
                ui.Panel({band.x, band.Bottom() - 1.0f, band.w, 1.0f}, t.separator);
                ui.Panel({band.x, band.y, 2.0f, band.h}, t.accent);
                ui.Heading({x, y, w, kBand}, category, t.text);
            }
            y += kBand;
        }
        if (y + kSlotRow < list.y || y > list.Bottom()) {
            y += kSlotRow;
            continue;
        }
        const int slotIndex = static_cast<int>(i);
        const bool assigned = slot.jointIndex >= 0 && slot.jointIndex < jointCount;
        const Rect row{body.x + 4.0f, y, body.w - 8.0f, kSlotRow};
        const Rect value{x + nameCol, y + 2.0f, w - nameCol, kSlotRow - 4.0f};
        const u64 rowId = ID("rigbuilder.slot") ^ (static_cast<u64>(i + 1) * 0x9E3779B97F4A7C15ull);
        const bool rowHovered = row.Contains(ui.mouse()) && list.Contains(ui.mouse());
        const bool overValue = value.Contains(ui.mouse());
        if (rowHovered && !overValue && ui.mousePressed(0)) m_pressedRow = rowId;
        if (m_pressedRow == rowId && ui.mouseReleased(0)) {
            if (rowHovered && !overValue) {
                m_selectedSlot = slotIndex;
                if (assigned) {
                    // Select its bone and reveal it in the Skeleton tree.
                    m_selectedJoint = slot.jointIndex;
                    for (int p = joints[static_cast<size_t>(slot.jointIndex)].parentIndex;
                         p >= 0 && p < jointCount; p = joints[static_cast<size_t>(p)].parentIndex) {
                        m_jointExpanded[static_cast<size_t>(p)] = 1;
                    }
                }
            }
            m_pressedRow = 0;
        }
        if (rowHovered && ui.mousePressed(1)) {
            m_selectedSlot = slotIndex;
            Slate::MenuBuilder b;
            Slate::MenuEntryOptions assignSel;
            assignSel.enabled = m_selectedJoint >= 0 && m_selectedJoint < jointCount;
            const std::string selName =
                assignSel.enabled ? joints[static_cast<size_t>(m_selectedJoint)].name : std::string{};
            const int sel = m_selectedJoint;
            b.AddEntry(assignSel.enabled ? "Assign Selected Bone (" + selName + ")" : "Assign Selected Bone",
                       Icon::UseSelected, [this, slotIndex, sel] { AssignSlot(slotIndex, sel); }, assignSel);
            Slate::MenuEntryOptions clear;
            clear.enabled = assigned;
            b.AddEntry("Clear Assignment", Icon::Close, [this, slotIndex] { AssignSlot(slotIndex, -1); },
                       clear);
            ui.OpenMenu(rowId ^ 0xC0FFEEull, ui.mouse(), b.Build());
        }

        if (i % 2 == 0) ui.drawList().AddRectFilled({body.x, y, body.w, kSlotRow}, t.listRowAlt);
        const bool selected = slotIndex == m_selectedSlot;
        if (selected) {
            ui.drawList().AddRectFilledRounded(row, t.selectionBg, t.radius.sm);
        } else if (rowHovered && !overValue) {
            ui.drawList().AddRectFilledRounded(row, t.surface2, t.radius.sm);
        }
        // Status: mapped / required but missing / optional and empty.
        const Color status = assigned ? t.success : (slot.required ? t.error : t.textDisabled);
        ui.PanelRounded({x, y + kSlotRow * 0.5f - 4.0f, 8.0f, 8.0f}, status, 4.0f);
        ui.LabelIn({x + 16.0f, y, nameCol - 22.0f, kSlotRow}, slot.displayName,
                   selected ? t.selectionText : (slot.required || assigned ? t.text : t.textDim));
        ui.Tooltip(rowId ^ 0x71Full, {x, y, nameCol, kSlotRow},
                   slot.displayName + (slot.required ? "\nRequired slot." : "\nOptional slot.") +
                       (slot.parentKey.empty() ? std::string{}
                                               : " Expected under the '" + slot.parentKey + "' slot's bone."));

        // Bone picker: a field opening a searchable list of the skeleton's bones.
        const bool open = ui.IsMenuOpen(rowId);
        ui.PanelRoundedBordered(value, overValue ? t.surface3 : t.surface1,
                                open ? t.focusRing : t.outline, t.radius.sm, t.border.hairline);
        ui.PushClip({value.x, value.y, value.w - 22.0f, value.h});
        ui.LabelIn({value.x + 8.0f, value.y, value.w - 30.0f, value.h},
                   assigned ? joints[static_cast<size_t>(slot.jointIndex)].name : std::string("(None)"),
                   assigned ? t.text : t.textDisabled);
        ui.PopClip();
        Slate::DrawIcon(ui, {value.Right() - 19.0f, value.y + (value.h - 14.0f) * 0.5f, 14.0f, 14.0f},
                        Icon::ChevronDown, overValue ? t.text : t.textDim);
        if (Pill::Clicked(ui, rowId, value)) {
            openMenuSlot = slotIndex;
            openMenuAnchor = value;
        }
        y += kSlotRow;
    }
    ui.PopClip();
    const f32 contentH = y + m_mappingScroll - list.y;
    m_mappingScroll = ui.VerticalScroll(ID("rigbuilder.mapping.list"), list, contentH, m_mappingScroll);

    if (openMenuSlot >= 0) {
        const u64 owner = ID("rigbuilder.slot") ^
                          (static_cast<u64>(openMenuSlot + 1) * 0x9E3779B97F4A7C15ull);
        const int assignedJoint = m_mapSlots[static_cast<size_t>(openMenuSlot)].jointIndex;
        Slate::MenuBuilder b;
        b.AddEntry("(None)", Icon::Close, [this, openMenuSlot] { AssignSlot(openMenuSlot, -1); },
                   Checked(assignedJoint < 0));
        b.AddSeparator();
        for (int j = 0; j < jointCount; ++j) {
            b.AddEntry(joints[static_cast<size_t>(j)].name, Icon::Skeleton,
                       [this, openMenuSlot, j] { AssignSlot(openMenuSlot, j); },
                       Checked(assignedJoint == j));
        }
        Slate::MenuOptions mo;
        mo.searchable = true;
        mo.searchHint = "Search bones";
        ui.OpenMenuBelow(owner, openMenuAnchor, b.Build(), mo);
    }
}

// --- Actions -------------------------------------------------------------------------

void RigBuilderWindow::ResetCamera() {
    m_yaw = 0.6f;
    m_pitch = 0.2f;
    m_zoom = 1.0f;
}

void RigBuilderWindow::FrameCharacter() { m_zoom = 1.0f; }

void RigBuilderWindow::SetAllExpanded(bool expanded) {
    std::fill(m_jointExpanded.begin(), m_jointExpanded.end(), expanded ? 1 : 0);
}

void RigBuilderWindow::ValidateSkeleton() {
    if (!m_character.valid) return;
    const std::vector<RigBuilderJoint>& joints = m_character.joints;
    const int n = static_cast<int>(joints.size());
    Log(0, "Validating '" + m_character.name + "' (" + std::to_string(n) + " bones)...");
    if (n == 0) {
        Log(3, "No skeleton resolved for this character.");
        LUMA_USER_ERROR("Rig Builder", "'{}': no skeleton resolved", m_character.name);
        m_dock->FocusPanel("console");
        return;
    }
    int errors = 0;
    int warnings = 0;
    int roots = 0;
    std::unordered_set<std::string> names;
    for (int i = 0; i < n; ++i) {
        const RigBuilderJoint& j = joints[static_cast<size_t>(i)];
        if (j.name.empty()) {
            Log(3, "Bone " + std::to_string(i) + " has no name.");
            ++errors;
        } else if (!names.insert(j.name).second) {
            Log(3, "Duplicate bone name '" + j.name + "'.");
            ++errors;
        }
        if (j.parentIndex < 0) {
            ++roots;
        } else if (j.parentIndex >= n) {
            Log(3, "Bone '" + j.name + "' has an out-of-range parent.");
            ++errors;
        } else if (j.parentIndex >= i) {
            Log(3, "Bone '" + j.name + "' comes before its parent (skeletons are stored parent-first).");
            ++errors;
        }
    }
    if (roots > 1) {
        Log(2, std::to_string(roots) + " root bones: a character rig should have a single root.");
        ++warnings;
    }
    if (errors == 0) {
        Log(warnings ? 2 : 1, "Skeleton valid: " + std::to_string(n) + " bones, " +
                                  std::to_string(warnings) + (warnings == 1 ? " warning." : " warnings."));
        LUMA_USER_INFO("Rig Builder", "'{}' skeleton valid ({} bones, {} warnings)", m_character.name, n,
                       warnings);
    } else {
        Log(3, "Skeleton invalid: " + std::to_string(errors) + (errors == 1 ? " error, " : " errors, ") +
                   std::to_string(warnings) + (warnings == 1 ? " warning." : " warnings."));
        LUMA_USER_ERROR("Rig Builder", "'{}' skeleton invalid ({} errors)", m_character.name, errors);
    }
    m_dock->FocusPanel("console");
}

std::vector<Rig::RigJointInput> RigBuilderWindow::MappingJoints() const {
    std::vector<Rig::RigJointInput> out;
    out.reserve(m_character.joints.size());
    for (const RigBuilderJoint& j : m_character.joints) {
        Rig::RigJointInput in;
        in.name = j.name;
        in.parentIndex = j.parentIndex;
        in.localBind = j.localBind;
        out.push_back(std::move(in));
    }
    return out;
}

void RigBuilderWindow::SetMappingTemplate(Rig::RigTemplate type) {
    m_mapTemplate = type;
    m_mapSlots = Rig::MakeTemplateSlots(type);
    m_selectedSlot = -1;
    m_mappingScroll = 0.0f;
    if (!m_character.joints.empty()) AutoMap(true);
}

void RigBuilderWindow::AutoMap(bool overwrite) {
    if (m_character.joints.empty()) return;
    m_loadedFromImport = false;  // a fresh live map, no longer the imported one
    if (m_mapSlots.empty()) m_mapSlots = Rig::MakeTemplateSlots(m_mapTemplate);
    const int mapped = Rig::AutoMapBones(MappingJoints(), m_mapTemplate, m_mapSlots, overwrite);
    int required = 0, requiredMapped = 0;
    for (const Rig::BoneMappingSlot& s : m_mapSlots) {
        required += s.required ? 1 : 0;
        requiredMapped += (s.required && s.jointIndex >= 0) ? 1 : 0;
    }
    Log(requiredMapped == required ? 1 : 2,
        std::string("Auto-mapped ") + std::to_string(mapped) + " slot(s) onto the " +
            Rig::RigTemplateName(m_mapTemplate) + " template (" + std::to_string(requiredMapped) + "/" +
            std::to_string(required) + " required).");
}

void RigBuilderWindow::ValidateMapping() {
    if (m_character.joints.empty() || m_mapSlots.empty()) return;
    const Rig::BoneMappingValidation v =
        Rig::ValidateBoneMapping(MappingJoints(), m_mapTemplate, m_mapSlots);
    Log(0, std::string("Validating bone mapping (") + Rig::RigTemplateName(m_mapTemplate) + ")...");
    int errors = 0, warnings = 0;
    for (const Rig::BoneMappingIssue& issue : v.issues) {
        const bool error = issue.severity == Rig::BoneMappingIssue::Severity::Error;
        const bool warning = issue.severity == Rig::BoneMappingIssue::Severity::Warning;
        errors += error ? 1 : 0;
        warnings += warning ? 1 : 0;
        Log(error ? 3 : (warning ? 2 : 0),
            issue.message + (issue.resolution.empty() ? std::string{} : "  " + issue.resolution));
    }
    if (v.valid) {
        Log(warnings ? 2 : 1, "Bone mapping valid, " + std::to_string(warnings) +
                                  (warnings == 1 ? " warning." : " warnings."));
        LUMA_USER_INFO("Rig Builder", "'{}' bone mapping valid ({} warnings)", m_character.name, warnings);
    } else {
        Log(3, "Bone mapping invalid: " + std::to_string(errors) + (errors == 1 ? " error." : " errors."));
        LUMA_USER_ERROR("Rig Builder", "'{}' bone mapping invalid ({} errors)", m_character.name, errors);
    }
    m_dock->FocusPanel("console");
}

void RigBuilderWindow::BuildRig() {
    if (m_character.joints.empty()) return;
    if (m_mapSlots.empty()) {
        AutoMap(true);  // a rig needs a mapping; map first if the user never did
    }
    // A rig needs a valid mapping; report the blocking issues instead of a
    // silent empty rig.
    const std::vector<Rig::RigJointInput> joints = MappingJoints();
    const Rig::BoneMappingValidation v = Rig::ValidateBoneMapping(joints, m_mapTemplate, m_mapSlots);
    if (!v.valid) {
        Log(3, "Cannot build rig: the bone mapping is invalid.");
        for (const Rig::BoneMappingIssue& issue : v.issues) {
            if (issue.severity == Rig::BoneMappingIssue::Severity::Error)
                Log(3, issue.message + (issue.resolution.empty() ? std::string{} : "  " + issue.resolution));
        }
        LUMA_USER_ERROR("Rig Builder", "'{}': bone mapping invalid, rig not built", m_character.name);
        m_dock->FocusPanel("console");
        return;
    }
    m_rig = Rig::BuildControlRig(joints, m_mapTemplate, m_mapSlots);
    m_selectedControl = -1;
    m_rigScroll = 0.0f;
    m_loadedFromImport = false;  // a freshly rebuilt rig, not the imported one
    if (!m_rig.success) {
        m_rigFor.clear();
        Log(3, "Rig generation failed.");
        return;
    }
    m_rigFor = m_character.meshPath;
    Log(1, "Built '" + m_rig.name + "' with " + std::to_string(m_rig.controls.size()) +
               " controls from " + std::to_string(m_character.joints.size()) + " bones.");
    LUMA_USER_INFO("Rig Builder", "Built '{}' ({} controls) for '{}'", m_rig.name,
                   m_rig.controls.size(), m_character.name);
}

void RigBuilderWindow::AssignSlot(int slot, int joint) {
    if (slot < 0 || slot >= static_cast<int>(m_mapSlots.size())) return;
    m_loadedFromImport = false;  // the mapping diverges from the imported one
    if (joint >= static_cast<int>(m_character.joints.size())) return;
    // One bone plays one role: taking it clears any other slot that had it.
    if (joint >= 0) {
        for (Rig::BoneMappingSlot& s : m_mapSlots)
            if (s.jointIndex == joint) s.jointIndex = -1;
    }
    m_mapSlots[static_cast<size_t>(slot)].jointIndex = joint;
}

void RigBuilderWindow::SaveMapping() {
    if (!saveRig) {
        Log(3, "Saving the bone mapping is not available here.");
        return;
    }
    if (m_character.joints.empty() || m_mapSlots.empty()) {
        Log(2, "No bone mapping to save.");
        return;
    }
    const std::vector<Rig::RigJointInput> joints = MappingJoints();
    Rig::RigMigration m;
    m.templateType = m_mapTemplate;
    m.slots = m_mapSlots;
    m.validation = Rig::ValidateBoneMapping(joints, m_mapTemplate, m_mapSlots);
    // Keep the saved control rig in step with the mapping when it is valid.
    if (m.validation.valid) {
        m_rig = Rig::BuildControlRig(joints, m_mapTemplate, m_mapSlots);
        m_rigFor = m_rig.success ? m_character.meshPath : std::string{};
        m_selectedControl = -1;
    }
    m.rig = m_rig;
    for (const Rig::BoneMappingSlot& s : m_mapSlots) {
        if (!s.required) continue;
        ++m.requiredSlots;
        if (s.jointIndex >= 0) ++m.requiredMapped;
    }
    if (saveRig(m)) {
        m_loadedFromImport = true;  // the edited mapping is now the persisted one
        Log(1, "Saved the bone mapping for '" + m_character.name + "' (" +
                   std::to_string(m.requiredMapped) + "/" + std::to_string(m.requiredSlots) +
                   " required slots).");
        LUMA_USER_INFO("Rig Builder", "Saved bone mapping for '{}' ({}/{} required)", m_character.name,
                       m.requiredMapped, m.requiredSlots);
    } else {
        Log(3, "Could not save the bone mapping to the skeleton's .lrig sidecar.");
        LUMA_USER_ERROR("Rig Builder", "Could not save the bone mapping for '{}'", m_character.name);
    }
}

int RigBuilderWindow::SlotOfJoint(int joint) const {
    if (joint < 0) return -1;
    for (size_t i = 0; i < m_mapSlots.size(); ++i)
        if (m_mapSlots[i].jointIndex == joint) return static_cast<int>(i);
    return -1;
}

void RigBuilderWindow::Log(int severity, std::string text) {
    m_messages.push_back({severity, std::move(text)});
    m_consoleScroll = 1e9f;  // keep the newest line in view (clamped by VerticalScroll)
}

}  // namespace Luma
