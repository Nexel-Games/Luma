#include "Luma/LumeXEditor/LumeXEditor.h"

#include <algorithm>
#include <chrono>
#include <cmath>

#include "LumeXEditorInternal.h"
#include "Luma/LumeX/Runtime/LumeXRenderGeometry.h"
#include "Luma/Slate/IconKind.h"

namespace Luma {

using Slate::Color;
using Slate::Rect;
using Slate::Vec2;

namespace {

f32 Clamp01(f32 v) { return std::clamp(v, 0.0f, 1.0f); }

struct Projector {
    Math::Vec3 eye;
    Math::Vec3 right;
    Math::Vec3 up;
    Math::Vec3 forward;
    Vec2 center;
    f32 focal = 500.0f;

    bool Project(const Math::Vec3& p, Vec2& out, f32& depth, f32& scale) const {
        const Math::Vec3 rel = p - eye;
        depth = Math::Dot(rel, forward);
        if (depth <= 0.05f) return false;
        scale = focal / depth;
        out = {center.x + Math::Dot(rel, right) * scale,
               center.y - Math::Dot(rel, up) * scale};
        return true;
    }
};

void DrawLine3D(Slate::Context& ui, const Projector& proj, const Math::Vec3& a,
                const Math::Vec3& b, Color color, f32 thickness = 1.0f) {
    Vec2 pa, pb;
    f32 za = 0.0f, zb = 0.0f, sa = 0.0f, sb = 0.0f;
    if (!proj.Project(a, pa, za, sa) || !proj.Project(b, pb, zb, sb)) return;
    ui.drawList().AddLine(pa, pb, color, thickness);
}

}  // namespace

// ---------------------------------------------------------------------------
// Preview lifetime / simulation
// ---------------------------------------------------------------------------

f32 LumeXEditor::Duration() const {
    f32 duration = 0.0f;
    for (const auto& em : m_asset.emitters) {
        if (!em.enabled) continue;
        const f32 end = em.startDelay + std::max(0.25f, em.duration);
        duration = std::max(duration, end);
        for (const auto& b : em.bursts) {
            duration = std::max(duration, em.startDelay + b.timeSeconds +
                                               b.repeatInterval * static_cast<f32>(b.repeatCount));
        }
    }
    if (duration <= 0.0f) duration = 5.0f;
    return duration;
}

void LumeXEditor::DestroyPreview() {
    if (m_hasPreviewInstance) {
        m_previewService.DestroyInstance(m_previewInstance);
        m_hasPreviewInstance = false;
    }
    m_previewInstance = {};
    m_previewSprites.clear();
}

void LumeXEditor::ResetPreview() {
    DestroyPreview();
    if (m_compileState != CompileState::Compiled || m_compiledAsset.emitters.empty()) return;

    LumeX::SpawnDesc desc;
    desc.systemAsset = m_compiledAsset;
    desc.autoActivate = true;
    desc.enablePooling = false;
    desc.randomSeed = m_asset.randomSeed != 0 ? m_asset.randomSeed : 1337u;
    LumeX::ResolveLumeXVectorFields(desc.systemAsset, desc.resolvedVectorFields);
    m_previewInstance = m_previewService.CreateInstance(desc);
    m_hasPreviewInstance = m_previewInstance.IsValid();
    if (!m_hasPreviewInstance) return;

    const int q = std::clamp(static_cast<int>(std::lround(m_prefs.defaultPreviewQuality)), 0, 3);
    m_previewService.SetQualityLevel(m_previewInstance, static_cast<LumeX::QualityLevel>(q));
    m_time = 0.0f;
    m_stats = m_previewService.GetStatistics(m_previewInstance);
    m_previewSprites.clear();
}

void LumeXEditor::StepSimulation(f32 dt) {
    if (!m_hasPreviewInstance || m_compileState != CompileState::Compiled) return;
    if (dt <= 0.0f) return;

    // The toolbar's Sim Speed is the preview instance's playback rate; the
    // service multiplies in the asset's own Simulation Speed and substeps at
    // the asset's fixed timestep, exactly as a placed actor plays it.
    m_previewService.SetPlaybackRate(m_previewInstance, std::max(0.0f, m_simSpeed));
    const auto start = std::chrono::steady_clock::now();
    m_previewService.Tick(dt);
    const auto end = std::chrono::steady_clock::now();
    const f32 measured = std::chrono::duration<f32, std::milli>(end - start).count();
    m_lastTickMs = measured;
    m_smoothedTickMs = m_smoothedTickMs <= 0.0f ? measured : m_smoothedTickMs * 0.9f + measured * 0.1f;
    m_time = m_previewService.GetSystemAge(m_previewInstance);
}

int LumeXEditor::PreviewSeekSteps(f32 time, f32 fixed) {
    // Timeline time is system age, which advances fixed x Simulation Speed per
    // tick at playback rate 1; a frozen (speed 0) system cannot be scrubbed.
    m_previewService.SetPlaybackRate(m_previewInstance, 1.0f);
    const f32 perTick = fixed * std::max(0.0f, m_asset.playbackRate);
    if (perTick <= 0.0f || time <= 0.0f) return 0;
    return std::clamp(static_cast<int>(std::ceil(time / perTick - 1e-4f)), 0, 2400);
}

void LumeXEditor::SeekTo(f32 time) {
    ResetPreview();
    if (!m_hasPreviewInstance) {
        m_time = std::max(0.0f, time);
        return;
    }
    const f32 fixed = 1.0f / 60.0f;
    const int steps = PreviewSeekSteps(std::max(0.0f, time), fixed);
    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < steps; ++i) m_previewService.Tick(fixed);
    const auto end = std::chrono::steady_clock::now();
    m_lastTickMs = steps > 0
                       ? std::chrono::duration<f32, std::milli>(end - start).count() /
                             static_cast<f32>(steps)
                       : 0.0f;
    m_time = m_previewService.GetSystemAge(m_previewInstance);
}

void LumeXEditor::RebuildPreview(bool seekToCurrentTime) {
    const f32 target = m_time;
    ResetPreview();
    if (seekToCurrentTime && target > 0.0f && m_hasPreviewInstance) {
        const f32 fixed = 1.0f / 60.0f;
        const int steps = PreviewSeekSteps(target, fixed);
        for (int i = 0; i < steps; ++i) m_previewService.Tick(fixed);
        m_time = m_previewService.GetSystemAge(m_previewInstance);
    }
}

void LumeXEditor::UpdateSimulation(Slate::Context& ui) {
    const f32 now = ui.time();
    f32 dt = m_lastUiTime > 0.0f ? now - m_lastUiTime : 1.0f / 60.0f;
    m_lastUiTime = now;
    if (dt <= 0.0f || dt > 0.25f) dt = 1.0f / 60.0f;
    m_frameTime = dt;
    m_lastFrameMs = dt * 1000.0f;

    if (m_compileState == CompileState::Dirty && m_prefs.autoCompile &&
        now - m_lastEditTime > 0.2f) {
        Compile();
    }

    if (m_seekPending) {
        m_seekPending = false;
        SeekTo(m_seekTarget);
    }

    if (m_playing && m_compileState == CompileState::Compiled && m_hasPreviewInstance) {
        StepSimulation(dt);
        const f32 duration = Duration();
        if (m_time >= duration) {
            if (m_loop) {
                SeekTo(0.0f);
            } else {
                m_time = duration;
                m_playing = false;
            }
        }
    }

    if (m_hasPreviewInstance) {
        m_stats = m_previewService.GetStatistics(m_previewInstance);
        m_previewSprites.clear();
        m_previewService.CollectRenderSprites(m_previewInstance, m_previewSprites);
    } else {
        m_stats = {};
        m_previewSprites.clear();
    }

    m_samples.push_back({static_cast<f32>(m_stats.activeParticles), m_smoothedTickMs,
                         static_cast<f32>(m_stats.activeEmitters)});
    if (m_samples.size() > 300) m_samples.erase(m_samples.begin());

    if (m_statusTime > 0.0f) {
        m_statusTime -= dt;
        if (m_statusTime <= 0.0f) m_statusMessage = "Ready";
    }
}

// ---------------------------------------------------------------------------
// Preview panel
// ---------------------------------------------------------------------------

void LumeXEditor::DrawPreview(Slate::Context& ui, const Rect& rect) {
    const Slate::Theme& t = ui.theme();
    ui.Panel(rect, t.recessed);

    constexpr f32 kHeader = 28.0f;
    const Rect header{rect.x, rect.y, rect.w, kHeader};
    ui.Panel(header, t.surface2);
    ui.Panel({rect.x, header.Bottom() - 1.0f, rect.w, 1.0f}, t.separator);
    ui.Heading({header.x + 10.0f, header.y, 120.0f, header.h}, "Preview",
               t.text, Slate::Align::Left);

    f32 bx = header.Right() - 6.0f;
    auto toggleButton = [&](const char* id, const char* label, bool& value) {
        const f32 w = ui.uiFont().Measure(label).x + 18.0f;
        bx -= w + 4.0f;
        const Rect r{bx, header.y + 4.0f, w, header.h - 8.0f};
        if (ui.Button(Slate::Context::ID(id), r, label)) {
            value = !value;
            m_statusMessage = std::string(label) + (value ? " on" : " off");
            m_statusTime = 3.0f;
        }
        if (value) ui.drawList().AddRectOutline(r, t.accent, 1.0f);
    };
    toggleButton("lumex.preview.grid", "Floor", m_prefs.showGrid);
    toggleButton("lumex.preview.bounds", "Bounds", m_prefs.showBounds);
    toggleButton("lumex.preview.stats", "Stats", m_prefs.showStatsOverlay);
    toggleButton("lumex.preview.wire", "Wire", m_prefs.wireframePreview);
    {
        bx -= 54.0f;
        const Rect r{bx, header.y + 4.0f, 50.0f, header.h - 8.0f};
        if (ui.Button(Slate::Context::ID("lumex.preview.resetview"), r, "Reset")) {
            m_camera = CameraState{};
            m_statusMessage = "Preview camera reset";
            m_statusTime = 3.0f;
        }
    }

    const Rect area{rect.x, header.Bottom(), rect.w, rect.h - kHeader};
    ui.PushClip(area);

    // Camera.
    m_camera.pitch = std::clamp(m_camera.pitch, 0.04f, 1.35f);
    m_camera.distance = std::clamp(m_camera.distance, 0.8f, 80.0f);
    m_camera.target.y = std::max(0.0f, m_camera.target.y);
    const f32 cp = std::cos(m_camera.pitch);
    const Math::Vec3 offset{std::cos(m_camera.yaw) * cp, std::sin(m_camera.pitch),
                            std::sin(m_camera.yaw) * cp};
    Projector proj;
    proj.eye = m_camera.target + offset * m_camera.distance;
    proj.forward = Math::Normalize(m_camera.target - proj.eye);
    Math::Vec3 worldUp{0.0f, 1.0f, 0.0f};
    proj.right = Math::Normalize(Math::Cross(proj.forward, worldUp));
    if (Math::Dot(proj.right, proj.right) < 1e-5f) proj.right = {1, 0, 0};
    proj.up = Math::Cross(proj.right, proj.forward);
    proj.center = {area.x + area.w * 0.5f, area.y + area.h * 0.5f};
    proj.focal = area.h / (2.0f * std::tan(0.95f * 0.5f));

    // The host supplies a real GPU-rendered 3D + volumetric preview scene. Keep a
    // neutral fallback for standalone editor tests that do not create a renderer.
    bool renderedGpuScene = false;
    if (m_services.renderPreviewScene) {
        if (const TextureHandle gpuTex = m_services.renderPreviewScene(
                m_previewSprites,
                std::max(1u, static_cast<u32>(area.w * 2.0f)),
                std::max(1u, static_cast<u32>(area.h * 2.0f)),
                proj.eye, m_camera.target, m_prefs.showGrid)) {
            ui.Image(gpuTex, area);
            renderedGpuScene = true;
        }
    }
    if (!renderedGpuScene) {
        if (m_prefs.showGrid && m_services.renderPreviewFloor) {
            if (const TextureHandle floor = m_services.renderPreviewFloor(
                    std::max(1u, static_cast<u32>(area.w * 2.0f)),
                    std::max(1u, static_cast<u32>(area.h * 2.0f)), proj.eye, m_camera.target))
                ui.Image(floor, area);
            else
                ui.drawList().AddRectFilledGradient(area, Color::RGB(26, 26, 28), Color::RGB(12, 12, 13));
        } else {
            ui.drawList().AddRectFilledGradient(area, Color::RGB(26, 26, 28), Color::RGB(12, 12, 13));
        }
    }
    if (!renderedGpuScene) {
        // Fallback 2D projection when no GPU renderer is attached (headless tests).
        struct P {
            Vec2 p;
            f32 z = 0.0f;
            f32 radius = 1.0f;
            Math::Vec4 color{};
            f32 rotation = 0.0f;
        };
        std::vector<P> points;
        points.reserve(m_previewSprites.size());
        for (const auto& sp : m_previewSprites) {
            if (sp.renderer == LumeX::RendererKind::Ribbon ||
                sp.renderer == LumeX::RendererKind::Trail ||
                sp.renderer == LumeX::RendererKind::Beam) continue;
            Vec2 screen;
            f32 depth = 0.0f, scale = 0.0f;
            if (!proj.Project(sp.position, screen, depth, scale)) continue;
            if (!area.Contains(screen)) {
                if (screen.x < area.x - 80.0f || screen.x > area.Right() + 80.0f ||
                    screen.y < area.y - 80.0f || screen.y > area.Bottom() + 80.0f)
                    continue;
            }
            const f32 radius = std::max(0.8f, sp.size.x * scale * 0.5f);
            points.push_back({screen, depth, radius, sp.color, sp.rotation});
        }
        std::sort(points.begin(), points.end(),
                  [](const P& a, const P& b) { return a.z > b.z; });
        for (const auto& p : points) {
            Color c = ToSlateColor(p.color);
            if (c.a < 4) continue;
            if (m_prefs.wireframePreview) {
                ui.drawList().AddCircleFilled(p.p, p.radius, Color::RGBA(c.r, c.g, c.b, 40), 12);
                ui.drawList().AddLine({p.p.x - p.radius, p.p.y}, {p.p.x + p.radius, p.p.y},
                                      c.WithAlpha(std::max<u8>(c.a, 120)), 1.0f);
            } else {
                if (p.radius > 3.0f)
                    ui.drawList().AddCircleFilled(p.p, p.radius, Color::RGBA(c.r, c.g, c.b, c.a / 4),
                                                  20);
                ui.drawList().AddCircleFilled(p.p, std::max(0.8f, p.radius * 0.62f), c, 18);
            }
        }
        std::vector<LumeX::RenderParticleSegment> segments;
        LumeX::BuildRenderSegments(m_previewSprites, segments);
        for (const auto& segment : segments) {
            Vec2 screen;
            f32 depth = 0.0f, scale = 0.0f;
            if (!proj.Project(segment.end, screen, depth, scale)) continue;
            DrawLine3D(ui, proj, segment.start, segment.end, ToSlateColor(segment.color),
                       std::clamp(segment.width * scale, 1.0f, 24.0f));
        }
    }

    // Selected emitter shape bounds.
    if (m_prefs.showBounds) {
        if (const auto* em = SelectedEmitter()) {
            Math::Vec3 ext = em->shapeExtents;
            if (em->shape == LumeX::EmitterShape::Sphere || em->shape == LumeX::EmitterShape::Circle ||
                em->shape == LumeX::EmitterShape::Disc || em->shape == LumeX::EmitterShape::Ring ||
                em->shape == LumeX::EmitterShape::Hemisphere) {
                ext = {em->shapeRadius, em->shapeRadius, em->shapeRadius};
            } else if (em->shape == LumeX::EmitterShape::Cone) {
                ext = {em->shapeRadius, em->shapeExtents.y, em->shapeRadius};
            }
            ext = {std::max(0.05f, ext.x), std::max(0.05f, ext.y), std::max(0.05f, ext.z)};
            const Color bc = Color::RGBA(255, 170, 40, 150);
            Math::Vec3 c[8] = {
                {-ext.x, 0, -ext.z}, {ext.x, 0, -ext.z}, {ext.x, 0, ext.z}, {-ext.x, 0, ext.z},
                {-ext.x, ext.y * 2.0f, -ext.z}, {ext.x, ext.y * 2.0f, -ext.z},
                {ext.x, ext.y * 2.0f, ext.z}, {-ext.x, ext.y * 2.0f, ext.z}};
            for (int i = 0; i < 4; ++i) {
                DrawLine3D(ui, proj, c[i], c[(i + 1) % 4], bc, 1.0f);
                DrawLine3D(ui, proj, c[i + 4], c[((i + 1) % 4) + 4], bc, 1.0f);
                DrawLine3D(ui, proj, c[i], c[i + 4], bc, 1.0f);
            }
        }
    }

    // Stats overlay (real numbers from the running service).
    if (m_prefs.showStatsOverlay) {
        const Rect box{area.x + 10.0f, area.y + 10.0f, 188.0f, 96.0f};
        ui.PanelRounded(box, Color::RGBA(0, 0, 0, 150), 4.0f);
        ui.drawList().AddRectOutlineRounded(box, t.panelBorder, 1.0f, 4.0f);
        f32 ly = box.y + 6.0f;
        auto line = [&](std::string_view label, std::string_view value) {
            ui.LabelIn({box.x + 10.0f, ly, 100.0f, 16.0f}, label, t.textDim);
            ui.LabelIn({box.x + 96.0f, ly, 84.0f, 16.0f}, value, t.text, Slate::Align::Right);
            ly += 17.0f;
        };
        line("Particles", std::to_string(m_stats.activeParticles) + " / " +
                             std::to_string(m_stats.allocatedParticleCapacity));
        line("Emitters", std::to_string(m_stats.activeEmitters));
        line("CPU", FormatFloat(m_smoothedTickMs, 3) + " ms");
        line("Memory", FormatFloat(static_cast<f32>(m_stats.cpuMemoryBytes) / 1048576.0f, 2) + " MB");
        line("Time", FormatFloat(m_time, 2) + " / " + FormatFloat(Duration(), 2) + " s");
    }

    ui.PopClip();

    // Camera input.
    const bool hover = area.Contains(ui.mouse());
    if (hover && !ui.inputBlocked()) {
        if (ui.isMouseDown(1)) {
            if (!m_previewOrbiting) {
                m_previewOrbiting = true;
                ui.RequestCursor(CursorShape::Hand);
            }
            const Vec2 d = ui.mouseDelta();
            m_camera.yaw -= d.x * 0.008f;
            m_camera.pitch = std::clamp(m_camera.pitch - d.y * 0.008f, 0.04f, 1.35f);
        } else {
            m_previewOrbiting = false;
        }
        if (ui.isMouseDown(2)) {
            const Vec2 d = ui.mouseDelta();
            const Math::Vec3 right = proj.right;
            const Math::Vec3 up = proj.up;
            m_camera.target = m_camera.target - right * (d.x * m_camera.distance * 0.0018f) +
                              up * (d.y * m_camera.distance * 0.0018f);
            m_camera.target.y = std::max(0.0f, m_camera.target.y);
            m_previewPanning = true;
        } else {
            m_previewPanning = false;
        }
        const f32 scroll = ui.scrollDelta();
        if (scroll != 0.0f) {
            m_camera.distance = std::clamp(m_camera.distance * std::exp(-scroll * 0.12f), 0.8f, 80.0f);
        }
    }

    // Playback readout along the bottom.
    const Rect footer{area.x, area.Bottom() - 24.0f, area.w, 24.0f};
    ui.Panel(footer, Color::RGBA(0, 0, 0, 120));
    ui.LabelIn({footer.x + 10.0f, footer.y, footer.w - 20.0f, footer.h},
               m_playing ? "Playing  " : "Paused  ", m_playing ? t.accent : t.textDim);
    ui.LabelIn({footer.x, footer.y, footer.w - 10.0f, footer.h},
               FormatFloat(m_simSpeed, 2) + "x   " + FormatTime(m_time) + " / " +
                   FormatTime(Duration()) + "   RMB orbit · MMB pan · Wheel zoom",
               t.textDim, Slate::Align::Right);
}

// ---------------------------------------------------------------------------
// Timeline
// ---------------------------------------------------------------------------

void LumeXEditor::DrawTimeline(Slate::Context& ui, const Rect& rect) {
    const Slate::Theme& t = ui.theme();
    ui.Panel(rect, t.surface1);

    constexpr f32 kHeader = 26.0f;
    constexpr f32 kLabelW = 138.0f;
    const Rect header{rect.x, rect.y, rect.w, kHeader};
    ui.Panel(header, t.surface2);
    ui.Panel({rect.x, header.Bottom() - 1.0f, rect.w, 1.0f}, t.separator);
    ui.Heading({header.x + 10.0f, header.y, 100.0f, header.h}, "Timeline", t.text);

    f32 bx = header.Right() - 6.0f;
    {
        const Rect loopBox{bx - 74.0f, header.y + 4.0f, 70.0f, header.h - 8.0f};
        if (ui.Button(Slate::Context::ID("lumex.timeline.loop"), loopBox, m_loop ? "Loop: On" : "Loop: Off"))
            m_loop = !m_loop;
        if (m_loop) ui.drawList().AddRectOutline(loopBox, t.accent, 1.0f);
        bx -= 82.0f;
    }
    {
        const Rect stepBox{bx - 54.0f, header.y + 4.0f, 50.0f, header.h - 8.0f};
        if (ui.Button(Slate::Context::ID("lumex.timeline.step"), stepBox, "Step")) {
            SeekTo(std::min(Duration(), m_time + 1.0f / 60.0f));
            m_playing = false;
        }
        bx -= 58.0f;
    }
    {
        const Rect playBox{bx - 62.0f, header.y + 4.0f, 58.0f, header.h - 8.0f};
        if (ui.Button(Slate::Context::ID("lumex.timeline.play"), playBox, m_playing ? "Pause" : "Play")) {
            if (m_compileState == CompileState::Failed) {
                m_statusMessage = "Fix compile errors before playing";
                m_statusTime = 3.0f;
            } else {
                if (m_compileState != CompileState::Compiled) Compile();
                if (m_compileState == CompileState::Compiled) {
                    if (!m_hasPreviewInstance) ResetPreview();
                    m_playing = !m_playing;
                }
            }
        }
    }
    {
        const Rect resetBox{bx - 54.0f, header.y + 4.0f, 50.0f, header.h - 8.0f};
        if (ui.Button(Slate::Context::ID("lumex.timeline.reset"), resetBox, "Reset")) {
            m_playing = false;
            SeekTo(0.0f);
        }
        bx -= 58.0f;
    }

    const Rect content{rect.x, header.Bottom(), rect.w, rect.h - kHeader};
    const f32 rulerH = 24.0f;
    const Rect ruler{content.x + kLabelW, content.y, content.w - kLabelW - 12.0f, rulerH};
    ui.Panel({content.x, content.y, content.w, rulerH}, t.surface2);
    ui.LabelIn({content.x + 8.0f, content.y, kLabelW - 12.0f, rulerH}, "Emitters", t.textDim);

    const f32 duration = std::max(0.01f, Duration());
    auto timeToX = [&](f32 time) { return ruler.x + (time / duration) * ruler.w; };
    auto xToTime = [&](f32 x) { return Clamp01((x - ruler.x) / std::max(1.0f, ruler.w)) * duration; };

    // Ruler ticks.
    f32 tickStep = 1.0f;
    if (duration > 30.0f) tickStep = 5.0f;
    else if (duration < 3.0f) tickStep = 0.25f;
    for (f32 s = 0.0f; s <= duration + 0.001f; s += tickStep) {
        const f32 x = timeToX(s);
        ui.drawList().AddLine({x, ruler.y + ruler.h - 8.0f}, {x, ruler.Bottom()},
                              t.panelBorder, 1.0f);
        ui.LabelIn({x - 22.0f, ruler.y + 1.0f, 44.0f, 14.0f}, FormatFloat(s, 2), t.textDisabled,
                   Slate::Align::Center);
    }

    const f32 rowH = 28.0f;
    const Rect tracks{content.x, content.y + rulerH, content.w, content.h - rulerH};
    const f32 contentH = static_cast<f32>(m_asset.emitters.size()) * rowH + 4.0f;
    m_hierarchyScroll = ui.VerticalScroll(Slate::Context::ID("lumex.timeline.scroll"), tracks,
                                          contentH, m_hierarchyScroll);
    const f32 scroll = m_hierarchyScroll;

    for (usize i = 0; i < m_asset.emitters.size(); ++i) {
        const auto& em = m_asset.emitters[i];
        const f32 y = tracks.y + static_cast<f32>(i) * rowH - scroll;
        if (y + rowH < tracks.y || y > tracks.Bottom()) continue;
        const Rect row{tracks.x, y, tracks.w, rowH};
        const bool selected = m_selection.emitter == static_cast<int>(i);
        if (selected) ui.Panel(row, t.accentMuted);
        else if (i % 2 == 1) ui.Panel(row, t.listRowAlt);
        ui.drawList().AddLine({row.x, row.Bottom() - 1.0f}, {row.Right(), row.Bottom() - 1.0f},
                              t.propertyDivider, 1.0f);

        const Rect nameRect{row.x + 8.0f, row.y, kLabelW - 12.0f, rowH};
        if (ui.Selectable(Slate::Context::ID("lumex.timeline.em." + std::to_string(i)), nameRect,
                          em.name, selected)) {
            SelectEmitter(static_cast<int>(i));
        }
        if (!em.enabled) ui.drawList().AddLine({nameRect.x, nameRect.y + rowH * 0.5f},
                                               {nameRect.Right(), nameRect.y + rowH * 0.5f},
                                               t.textDisabled, 1.0f);

        const f32 startX = timeToX(std::clamp(em.startDelay, 0.0f, duration));
        const f32 endX = timeToX(std::clamp(em.startDelay + em.duration, 0.0f, duration));
        const Rect bar{startX, row.y + 7.0f, std::max(2.0f, endX - startX), rowH - 14.0f};
        const Math::Vec4 c = em.colorGradient.IsEmpty() ? em.colorStart
                                                        : em.colorGradient.Evaluate(0.0f);
        ui.drawList().AddRectFilledRounded(bar, ToSlateColor(c).WithAlpha(190), 3.0f);
        if (!em.looping)
            ui.drawList().AddRectOutlineRounded(bar, Color::RGBA(255, 255, 255, 120), 1.0f, 3.0f);
        if (!em.bursts.empty()) {
            for (const auto& b : em.bursts) {
                const f32 bx2 = timeToX(std::clamp(em.startDelay + b.timeSeconds, 0.0f, duration));
                const Vec2 p{bx2, row.y + rowH * 0.5f};
                const Vec2 tri[3] = {{p.x, p.y - 6.0f}, {p.x + 6.0f, p.y}, {p.x, p.y + 6.0f}};
                ui.drawList().AddConvexPolyFilled(tri, 3, t.text);
            }
        }
    }

    // Playhead.
    const f32 px = timeToX(std::clamp(m_time, 0.0f, duration));
    ui.drawList().AddLine({px, content.y}, {px, content.Bottom()}, t.accent, 2.0f);
    const Vec2 tri[3] = {{px - 6.0f, content.y}, {px + 6.0f, content.y}, {px, content.y + 8.0f}};
    ui.drawList().AddConvexPolyFilled(tri, 3, t.accent);

    // Scrubbing.
    const Rect scrubArea{ruler.x, content.y, ruler.w, content.h};
    if (scrubArea.Contains(ui.mouse()) && !ui.inputBlocked()) {
        if (ui.mousePressed(0)) {
            m_timelineDragging = true;
            m_playing = false;
        }
        if (ui.isMouseDown(0) && m_timelineDragging) {
            f32 target = xToTime(ui.mouse().x);
            if (m_prefs.snapTimelineToFrames)
                target = std::round(target * 60.0f) / 60.0f;
            m_seekPending = true;
            m_seekTarget = std::clamp(target, 0.0f, duration);
            m_statusMessage = "Seek " + FormatFloat(m_seekTarget, 2) + "s";
            m_statusTime = 3.0f;
        }
        if (ui.mouseReleased(0)) m_timelineDragging = false;
    } else if (!ui.isMouseDown(0)) {
        m_timelineDragging = false;
    }

    // Footer: time / duration.
    const Rect footer{content.x, content.Bottom() - 22.0f, content.w, 22.0f};
    ui.Panel(footer, t.surface2);
    ui.LabelIn({footer.x + 10.0f, footer.y, footer.w - 20.0f, footer.h},
               "Current " + FormatFloat(m_time, 3) + "s   |   Duration " +
                   FormatFloat(duration, 2) + "s   |   " +
                   std::to_string(m_asset.emitters.size()) + " emitters",
               t.textDim);
}

// ---------------------------------------------------------------------------
// Curve editor
// ---------------------------------------------------------------------------

LumeX::LumeXCurve* LumeXEditor::ScalarCurveFor(LumeX::LumeXEmitterAsset& em, CurveMode mode) {
    switch (mode) {
        case CurveMode::Size: return &em.sizeCurve;
        case CurveMode::Alpha: return &em.alphaCurve;
        case CurveMode::Density: return &em.densityCurve;
        case CurveMode::Emission: return &em.emissionCurve;
        case CurveMode::Temperature: return &em.temperatureCurve;
        case CurveMode::Color: break;
    }
    return nullptr;
}

void LumeXEditor::DrawCurveEditor(Slate::Context& ui, const Rect& rect) {
    const Slate::Theme& t = ui.theme();
    ui.Panel(rect, t.surface1);

    constexpr f32 kHeader = 28.0f;
    const Rect header{rect.x, rect.y, rect.w, kHeader};
    ui.Panel(header, t.surface2);
    ui.Panel({rect.x, header.Bottom() - 1.0f, rect.w, 1.0f}, t.separator);
    ui.Heading({header.x + 10.0f, header.y, 100.0f, header.h}, "Curve Editor", t.text);

    const std::vector<std::string> modes{"Size over Life",    "Alpha over Life",
                                         "Color over Life",   "Density over Life",
                                         "Emission over Life", "Temperature over Life"};
    int mode = static_cast<int>(m_curveMode);
    const int newMode = ui.Combo(Slate::Context::ID("lumex.curve.mode"),
                                 {header.x + 118.0f, header.y + 4.0f, 150.0f, header.h - 8.0f},
                                 modes, mode);
    if (newMode != mode) m_curveMode = static_cast<CurveMode>(newMode);

    auto* em = SelectedEmitter();
    const Rect content{rect.x, header.Bottom(), rect.w, rect.h - kHeader};
    if (!em) {
        ui.LabelIn(content.Inset(16.0f, 16.0f), "Select an emitter to edit its lifetime curves.",
                   t.textDim);
        return;
    }

    // Enable/disable the active curve.
    {
        f32 bx = header.Right() - 6.0f;
        LumeX::LumeXCurve* curve = ScalarCurveFor(*em, m_curveMode);
        if (curve) {
            const bool enabled = !curve->IsEmpty();
            const Rect r{bx - 68.0f, header.y + 4.0f, 64.0f, header.h - 8.0f};
            if (ui.Button(Slate::Context::ID("lumex.curve.enable"), r,
                          enabled ? "Disable" : "Enable")) {
                PushUndo("toggle curve");
                if (enabled) curve->keys.clear();
                else *curve = LumeX::LumeXCurve::Linear(1.0f, 1.0f);
                MarkDirty();
            }
            if (enabled) ui.drawList().AddRectOutline(r, t.accent, 1.0f);
        } else {
            const bool enabled = !em->colorGradient.IsEmpty();
            const Rect r{bx - 68.0f, header.y + 4.0f, 64.0f, header.h - 8.0f};
            if (ui.Button(Slate::Context::ID("lumex.curve.enablecolor"), r,
                          enabled ? "Disable" : "Enable")) {
                PushUndo("toggle gradient");
                if (enabled) em->colorGradient.stops.clear();
                else em->colorGradient = LumeX::LumeXGradient::TwoColor(em->colorStart, em->colorEnd);
                MarkDirty();
            }
            if (enabled) ui.drawList().AddRectOutline(r, t.accent, 1.0f);
        }
    }

    if (m_curveMode == CurveMode::Color) {
        const Rect bar{content.x + 16.0f, content.y + 18.0f, content.w - 32.0f, 30.0f};
        ui.PanelRounded(bar, Color::RGB(10, 10, 10), 3.0f);
        if (!em->colorGradient.IsEmpty()) {
            const auto& stops = em->colorGradient.stops;
            for (usize i = 1; i < stops.size(); ++i) {
                const f32 x0 = bar.x + stops[i - 1].time * bar.w;
                const f32 x1 = bar.x + stops[i].time * bar.w;
                const Rect seg{x0, bar.y, std::max(1.0f, x1 - x0), bar.h};
                ui.drawList().AddRectFilledGradientH(seg, ToSlateColor(stops[i - 1].color),
                                                     ToSlateColor(stops[i].color));
            }
        }
        ui.drawList().AddRectOutlineRounded(bar, t.panelBorder, 1.0f, 3.0f);

        if (!em->colorGradient.IsEmpty()) {
            const auto& stops = em->colorGradient.stops;
            for (usize i = 0; i < stops.size(); ++i) {
                const f32 x = bar.x + stops[i].time * bar.w;
                const Vec2 tri[3] = {{x - 5.0f, bar.Bottom() + 2.0f},
                                     {x + 5.0f, bar.Bottom() + 2.0f},
                                     {x, bar.Bottom() + 10.0f}};
                ui.drawList().AddConvexPolyFilled(tri, 3,
                                                  static_cast<int>(i) == m_curveSelectedStop
                                                      ? t.accent
                                                      : t.text);
            }
            const Rect hit{bar.x, bar.y - 6.0f, bar.w, bar.h + 20.0f};
            if (hit.Contains(ui.mouse()) && !ui.inputBlocked()) {
                if (ui.mouseDoubleClicked(0)) {
                    PushUndo("add stop");
                    const f32 time = Clamp01((ui.mouse().x - bar.x) / bar.w);
                    Math::Vec4 color = em->colorGradient.Evaluate(time);
                    em->colorGradient.stops.push_back({time, color});
                    em->colorGradient.SortStops();
                    m_curveSelectedStop = 0;
                    MarkDirty();
                } else if (ui.mousePressed(0)) {
                    // Pick the nearest stop.
                    int best = -1;
                    f32 bestDist = 10.0f;
                    for (usize i = 0; i < stops.size(); ++i) {
                        const f32 d = std::fabs(ui.mouse().x - (bar.x + stops[i].time * bar.w));
                        if (d < bestDist) { bestDist = d; best = static_cast<int>(i); }
                    }
                    m_curveSelectedStop = best;
                    m_curveDraggingStop = best >= 0;
                    if (best >= 0) PushUndo("move stop");
                }
                if (ui.isMouseDown(0) && m_curveDraggingStop && m_curveSelectedStop >= 0) {
                    auto& stop = em->colorGradient.stops[static_cast<usize>(m_curveSelectedStop)];
                    stop.time = Clamp01((ui.mouse().x - bar.x) / bar.w);
                    const auto& list = em->colorGradient.stops;
                    if (m_curveSelectedStop == 0 || m_curveSelectedStop == static_cast<int>(list.size()) - 1) {
                        em->colorStart = list.front().color;
                        em->colorEnd = list.back().color;
                    }
                    MarkDirty();
                }
                if (ui.mouseReleased(0)) m_curveDraggingStop = false;
                if (ui.mousePressed(1) && m_curveSelectedStop >= 0 && stops.size() > 2) {
                    PushUndo("remove stop");
                    em->colorGradient.stops.erase(em->colorGradient.stops.begin() + m_curveSelectedStop);
                    m_curveSelectedStop = -1;
                    MarkDirty();
                }
            }
        } else {
            ui.LabelIn(bar, "Color gradient disabled. Enable it to author multi-stop colors.",
                       t.textDim, Slate::Align::Center);
        }

        // Selected stop color editor.
        if (!em->colorGradient.IsEmpty()) {
            const int stopIndex = std::clamp(m_curveSelectedStop, 0,
                                             static_cast<int>(em->colorGradient.stops.size()) - 1);
            auto& stop = em->colorGradient.stops[static_cast<usize>(stopIndex)];
            f32 rowY = bar.Bottom() + 22.0f;
            const Rect row{content.x + 16.0f, rowY, content.w - 32.0f, 24.0f};
            ui.LabelIn({row.x, row.y, 90.0f, row.h},
                       "Stop " + std::to_string(stopIndex), t.textDim);
            f32 rgba[4] = {stop.color.x, stop.color.y, stop.color.z, stop.color.w};
            const Rect fields{row.x + 86.0f, row.y, row.w - 86.0f, row.h};
            const auto result = ui.VectorField(Slate::Context::ID("lumex.curve.stopcolor"), fields,
                                               rgba, 4, {.min = 0.0, .max = 1.0, .speed = 0.005f});
            if (result.dragStarted) PushUndo("color stop");
            if (result.changed) {
                stop.color = {rgba[0], rgba[1], rgba[2], rgba[3]};
                if (stopIndex == 0) em->colorStart = stop.color;
                if (stopIndex == static_cast<int>(em->colorGradient.stops.size()) - 1)
                    em->colorEnd = stop.color;
                MarkDirty();
            }
        }
        return;
    }

    LumeX::LumeXCurve* curve = ScalarCurveFor(*em, m_curveMode);
    if (!curve || curve->IsEmpty()) {
        ui.LabelIn(content.Inset(16.0f, 16.0f),
                   "Curve disabled. Enable it to author keyframes.", t.textDim);
        return;
    }

    const Rect graph{content.x + 16.0f, content.y + 14.0f, content.w - 32.0f,
                     content.h - 48.0f};
    ui.PanelRounded(graph, Color::RGB(14, 14, 15), 3.0f);
    ui.drawList().AddRectOutlineRounded(graph, t.panelBorder, 1.0f, 3.0f);

    f32 valueMax = 2.0f;
    for (const auto& k : curve->keys) valueMax = std::max(valueMax, k.value * 1.2f);
    valueMax = std::max(1.0f, valueMax);
    // The range fits the keys, but must not follow a key while it is being
    // dragged: the key would raise the range, which raises the key, every
    // frame (runaway values). Freeze it for the drag; it refits on release.
    if (m_curveDragging && m_curveDragValueMax > 0.0f) valueMax = m_curveDragValueMax;
    auto toScreen = [&](const LumeX::LumeXCurveKey& k) {
        return Vec2{graph.x + k.time * graph.w,
                    graph.Bottom() - (k.value / valueMax) * graph.h};
    };

    // Grid.
    for (int i = 0; i <= 4; ++i) {
        const f32 x = graph.x + graph.w * (static_cast<f32>(i) / 4.0f);
        const f32 y = graph.y + graph.h * (static_cast<f32>(i) / 4.0f);
        ui.drawList().AddLine({x, graph.y}, {x, graph.Bottom()}, Color::RGBA(60, 60, 64, 90), 1.0f);
        ui.drawList().AddLine({graph.x, y}, {graph.Right(), y}, Color::RGBA(60, 60, 64, 90), 1.0f);
    }

    // Curve polyline.
    Vec2 prev{};
    bool hasPrev = false;
    for (int i = 0; i <= 96; ++i) {
        const f32 tt = static_cast<f32>(i) / 96.0f;
        const f32 vv = curve->Evaluate(tt);
        const Vec2 p{graph.x + tt * graph.w, graph.Bottom() - (vv / valueMax) * graph.h};
        if (hasPrev) ui.drawList().AddLine(prev, p, t.accent, 2.0f);
        prev = p;
        hasPrev = true;
    }

    // Keys.
    for (usize i = 0; i < curve->keys.size(); ++i) {
        const Vec2 p = toScreen(curve->keys[i]);
        const bool selectedKey = static_cast<int>(i) == m_curveSelectedKey;
        ui.drawList().AddCircleFilled(p, selectedKey ? 6.0f : 4.5f,
                                      selectedKey ? t.accentHover : t.accent, 16);
        ui.drawList().AddCircleFilled(p, 2.0f, Color::RGB(12, 12, 12), 12);
    }

    if (graph.Contains(ui.mouse()) && !ui.inputBlocked()) {
        if (ui.mouseDoubleClicked(0)) {
            PushUndo("add key");
            LumeX::LumeXCurveKey k;
            k.time = Clamp01((ui.mouse().x - graph.x) / graph.w);
            k.value = Clamp01((graph.Bottom() - ui.mouse().y) / graph.h) * valueMax;
            curve->keys.push_back(k);
            curve->SortKeys();
            m_curveSelectedKey = 0;
            for (usize i = 0; i < curve->keys.size(); ++i)
                if (std::fabs(curve->keys[i].time - k.time) < 1e-4f) m_curveSelectedKey = static_cast<int>(i);
            MarkDirty();
        } else if (ui.mousePressed(0)) {
            int best = -1;
            f32 bestDist = 12.0f;
            for (usize i = 0; i < curve->keys.size(); ++i) {
                const Vec2 p = toScreen(curve->keys[i]);
                const f32 d = std::sqrt((p.x - ui.mouse().x) * (p.x - ui.mouse().x) +
                                        (p.y - ui.mouse().y) * (p.y - ui.mouse().y));
                if (d < bestDist) { bestDist = d; best = static_cast<int>(i); }
            }
            m_curveSelectedKey = best;
            m_curveDragging = best >= 0;
            m_curveDragValueMax = valueMax;
            if (best >= 0) PushUndo("move key");
        }
        if (ui.isMouseDown(0) && m_curveDragging && m_curveSelectedKey >= 0 &&
            m_curveSelectedKey < static_cast<int>(curve->keys.size())) {
            auto& k = curve->keys[static_cast<usize>(m_curveSelectedKey)];
            k.time = Clamp01((ui.mouse().x - graph.x) / graph.w);
            k.value = std::clamp((graph.Bottom() - ui.mouse().y) / graph.h * valueMax, 0.0f, valueMax);
            if (m_prefs.snapTimelineToFrames) k.time = std::round(k.time * 60.0f) / 60.0f;
            MarkDirty();
        }
        if (ui.mouseReleased(0)) m_curveDragging = false;
        if (ui.mousePressed(1) && m_curveSelectedKey >= 0 && curve->keys.size() > 2) {
            PushUndo("remove key");
            curve->keys.erase(curve->keys.begin() + m_curveSelectedKey);
            m_curveSelectedKey = -1;
            MarkDirty();
        }
    }
    // A drag released outside the graph still ends.
    if (!ui.isMouseDown(0)) m_curveDragging = false;

    ui.LabelIn({content.x + 16.0f, graph.Bottom() + 6.0f, content.w - 32.0f, 20.0f},
               "Double-click to add a key · drag to edit · right-click to remove · "
               "value range 0–" + FormatFloat(valueMax, 1),
               t.textDim);
}

}  // namespace Luma
