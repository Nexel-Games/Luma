#include "Luma/LumeXEditor/LumeXEditor.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <set>
#include <sstream>
#include <variant>

#include "LumeXEditorInternal.h"
#include "Luma/LumeX/Assets/LumeXParameterBindings.h"
#include "Luma/LumeX/Settings/LumeXProjectSettings.h"
#include "Luma/Slate/Icons.h"

namespace Luma {

using Slate::Color;
using Slate::Rect;
using Slate::Vec2;

namespace {

constexpr f32 kRowH = 22.0f;

std::string Lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

bool MatchesFilter(std::string_view text, std::string_view filter) {
    if (filter.empty()) return true;
    return Lower(std::string(text)).find(Lower(std::string(filter))) != std::string::npos;
}

std::string Truncate(std::string_view text, usize maxChars) {
    if (text.size() <= maxChars) return std::string(text);
    if (maxChars <= 1) return std::string(text.substr(0, maxChars));
    return std::string(text.substr(0, maxChars - 3)) + "...";
}

std::string ParameterTypeName(const LumeX::ParameterValue& value) {
    if (std::holds_alternative<f32>(value)) return "float";
    if (std::holds_alternative<i32>(value)) return "int";
    if (std::holds_alternative<bool>(value)) return "bool";
    if (std::holds_alternative<Math::Vec2>(value)) return "vec2";
    if (std::holds_alternative<Math::Vec3>(value)) return "vec3";
    if (std::holds_alternative<Math::Vec4>(value)) return "vec4";
    if (std::holds_alternative<std::string>(value)) return "string";
    return "float";
}

bool IsStandardParameter(std::string_view name) {
    return name == "SpawnRateScale" || name == "LifetimeScale" || name == "GravityScale" ||
           name == "DragScale" || name == "SizeScale" || name == "Wind" || name == "ColorTint";
}

// Draws the editor for one runtime parameter value. Returns true when the user
// changed it this frame; `rect` is the control area.
bool DrawParameterValue(Slate::Context& ui, u64 id, LumeX::ParameterValue& value, const Rect& rect) {
    bool changed = false;
    if (auto* fv = std::get_if<f32>(&value)) {
        Slate::SpinBoxOptions opts;
        opts.speed = 0.01;
        opts.enableWheel = true;
        changed = ui.SpinBox(id, rect, *fv, opts).changed;
    } else if (auto* iv = std::get_if<i32>(&value)) {
        Slate::SpinBoxOptions opts;
        opts.delta = 1.0;
        opts.minFractionalDigits = 0;
        opts.maxFractionalDigits = 0;
        opts.enableWheel = true;
        changed = ui.SpinBoxInt(id, rect, *iv, opts).changed;
    } else if (auto* bv = std::get_if<bool>(&value)) {
        changed = ui.Toggle(id, {rect.x, rect.y, 38.0f, rect.h}, *bv);
    } else if (auto* v2 = std::get_if<Math::Vec2>(&value)) {
        f32 values[2] = {v2->x, v2->y};
        changed = ui.VectorField(id, rect, values, 2, {.speed = 0.01, .enableWheel = true}).changed;
        if (changed) *v2 = {values[0], values[1]};
    } else if (auto* v3 = std::get_if<Math::Vec3>(&value)) {
        f32 values[3] = {v3->x, v3->y, v3->z};
        changed = ui.VectorField(id, rect, values, 3, {.speed = 0.01, .enableWheel = true}).changed;
        if (changed) *v3 = {values[0], values[1], values[2]};
    } else if (auto* v4 = std::get_if<Math::Vec4>(&value)) {
        f32 values[4] = {v4->x, v4->y, v4->z, v4->w};
        changed = ui.VectorField(id, rect, values, 4, {.speed = 0.005, .enableWheel = true}).changed;
        if (changed) *v4 = {values[0], values[1], values[2], values[3]};
    } else if (auto* sv = std::get_if<std::string>(&value)) {
        changed = ui.TextField(id, rect, *sv);
    }
    return changed;
}

}  // namespace

// ---------------------------------------------------------------------------
// Toolbar
// ---------------------------------------------------------------------------

void LumeXEditor::DrawToolbar(Slate::Context& ui, const Rect& rect) {
    const Slate::Theme& t = ui.theme();
    ui.Panel(rect, t.surface2);
    ui.Panel({rect.x, rect.Bottom() - 1.0f, rect.w, 1.0f}, t.separator);

    const f32 h = 24.0f;
    const f32 y = rect.y + (rect.h - h) * 0.5f;
    f32 x = rect.x + 8.0f;

    auto button = [&](std::string_view id, std::string_view label, bool active = false,
                      f32 extra = 0.0f) {
        const f32 w = ui.uiFont().Measure(label).x + 18.0f + extra;
        const Rect r{x, y, w, h};
        const bool clicked = ui.Button(Slate::Context::ID(std::string("lumex.tb.") + std::string(id)), r, label);
        if (active) ui.drawList().AddRectOutline(r, t.accent, 1.0f);
        x += w + 4.0f;
        return clicked;
    };
    auto sep = [&] {
        x += 4.0f;
        ui.drawList().AddLine({x, y + 3.0f}, {x, y + h - 3.0f}, t.panelBorder, 1.0f);
        x += 8.0f;
    };

    if (button("save", "Save", false, m_dirty ? 4.0f : 0.0f)) SaveFile();
    if (m_dirty) {
        // The Save button carries the unsaved marker (an accent underline).
        ui.drawList().AddLine({x - 8.0f - ui.uiFont().Measure("Save").x - 10.0f, rect.Bottom() - 2.0f},
                              {x - 8.0f, rect.Bottom() - 2.0f}, t.accent, 2.0f);
    }
    if (button("compile", "Compile")) Compile();

    sep();

    const bool canPlay = m_compileState != CompileState::Failed;
    if (button("play", m_playing ? "Pause" : "Play", m_playing)) {
        if (!canPlay) {
            m_statusMessage = "Fix compile errors before playing";
            m_statusTime = 3.0f;
        } else {
            PlayPause();
        }
    }
    if (button("stop", "Stop")) StopAndReset();
    if (button("step", "Step")) {
        if (m_compileState == CompileState::Failed) {
            m_statusMessage = "Fix compile errors before stepping";
            m_statusTime = 3.0f;
        } else {
            if (m_compileState != CompileState::Compiled) Compile();
            m_playing = false;
            SeekTo(std::min(Duration(), m_time + 1.0f / 60.0f));
        }
    }
    if (button("loop", "Loop", m_loop)) {
        m_loop = !m_loop;
        m_statusMessage = std::string("Loop ") + (m_loop ? "on" : "off");
        m_statusTime = 3.0f;
    }

    sep();

    ui.LabelIn({x, y, 64.0f, h}, "Sim Speed", t.textDim);
    x += 64.0f;
    {
        const Rect r{x, y, 70.0f, h};
        const std::vector<std::string> speeds{"0.1x", "0.25x", "0.5x", "1.0x", "2.0x", "4.0x", "8.0x"};
        int index = 3;
        const f32 known[7] = {0.1f, 0.25f, 0.5f, 1.0f, 2.0f, 4.0f, 8.0f};
        int best = 0;
        for (int i = 0; i < 7; ++i) {
            if (std::fabs(m_simSpeed - known[i]) < std::fabs(m_simSpeed - known[best])) best = i;
        }
        index = best;
        const int picked = ui.Combo(Slate::Context::ID("lumex.tb.speed"), r, speeds, index);
        if (picked != index) m_simSpeed = known[picked];
        x += 74.0f;
    }

    sep();

    if (button("undo", "Undo")) Undo();
    if (button("redo", "Redo")) Redo();
    if (button("resetlayout", "Reset Layout")) ResetLayout();

    // Right side: compile state + diagnostics toggle.
    std::string state;
    Color stateColor = t.textDim;
    switch (m_compileState) {
        case CompileState::Never: state = "Not compiled"; break;
        case CompileState::Dirty: state = "Needs compile"; stateColor = t.warning; break;
        case CompileState::Compiling: state = "Compiling…"; stateColor = t.accent; break;
        case CompileState::Compiled: state = "Compiled"; stateColor = t.success; break;
        case CompileState::Failed: state = "Compile failed"; stateColor = t.error; break;
    }
    const f32 stateW = 260.0f;
    const f32 rightX = rect.Right() - stateW - 10.0f;
    ui.LabelIn({rightX, rect.y, stateW, rect.h}, state, stateColor, Slate::Align::Right);
    if (HasCompileErrors()) {
        const int errors = static_cast<int>(std::count_if(
            m_diagnostics.begin(), m_diagnostics.end(), [](const Diagnostic& d) {
                return d.severity == Diagnostic::Severity::Error;
            }));
        ui.LabelIn({rightX - 92.0f, rect.y, 86.0f, rect.h},
                   std::to_string(errors) + (errors == 1 ? " error" : " errors"), t.error,
                   Slate::Align::Right);
    }
}

// ---------------------------------------------------------------------------
// Status bar
// ---------------------------------------------------------------------------

void LumeXEditor::DrawStatusBar(Slate::Context& ui, const Rect& rect) {
    const Slate::Theme& t = ui.theme();
    ui.Panel(rect, t.surface2);
    ui.Panel({rect.x, rect.y, rect.w, 1.0f}, t.separator);

    std::string selection = "System";
    if (const auto* em = SelectedEmitter()) {
        selection = em->name;
        if (const auto* module = SelectedModule()) {
            if (const ModuleDef* def = FindModuleDef(module->type)) selection += " › " + def->label;
            else selection += " › " + module->type;
        }
    }
    std::string left = m_statusTime > 0.0f ? m_statusMessage : "Ready";
    left += "   |   " + selection;
    if (m_dirty) left += "   |   Unsaved changes";
    ui.LabelIn({rect.x + 10.0f, rect.y, rect.w * 0.55f, rect.h}, left, t.textDim);

    const std::string right =
        std::to_string(m_stats.activeParticles) + " particles   " +
        std::to_string(m_stats.activeEmitters) + "/" + std::to_string(m_asset.emitters.size()) +
        " emitters   " + FormatFloat(m_smoothedTickMs, 2) + " ms   " + FormatFloat(m_time, 2) +
        " / " + FormatFloat(Duration(), 2) + " s";
    ui.LabelIn({rect.x, rect.y, rect.w - 10.0f, rect.h}, right, t.textDim, Slate::Align::Right);
}

// ---------------------------------------------------------------------------
// Hierarchy / System Overview
// ---------------------------------------------------------------------------

void LumeXEditor::DrawHierarchy(Slate::Context& ui, const Rect& rect) {
    const Slate::Theme& t = ui.theme();
    ui.Panel(rect, t.recessed);

    constexpr f32 kHeader = 28.0f;
    const Rect header{rect.x, rect.y, rect.w, kHeader};
    ui.Panel(header, t.surface2);
    ui.Panel({rect.x, header.Bottom() - 1.0f, rect.w, 1.0f}, t.separator);
    ui.Heading({header.x + 8.0f, header.y, 110.0f, header.h}, "System", t.text);

    f32 bx = header.Right() - 4.0f;
    auto smallButton = [&](std::string_view id, std::string_view label, f32 width) {
        bx -= width + 3.0f;
        const Rect r{bx, header.y + 4.0f, width, header.h - 8.0f};
        return ui.Button(Slate::Context::ID(std::string("lumex.hier.") + std::string(id)), r, label);
    };
    if (smallButton("delete", "Del", 36.0f)) {
        if (m_selection.emitter >= 0) DeleteEmitter(m_selection.emitter);
        else m_statusMessage = "Select an emitter to delete";
    }
    if (smallButton("dup", "Dup", 36.0f)) {
        if (m_selection.emitter >= 0) DuplicateEmitter(m_selection.emitter);
        else m_statusMessage = "Select an emitter to duplicate";
    }
    if (smallButton("add", "+", 26.0f)) AddEmitter();

    const Rect body{rect.x, header.Bottom(), rect.w, rect.h - kHeader};
    ui.SearchBox(Slate::Context::ID("lumex.hier.search"),
                 {body.x + 4.0f, body.y + 4.0f, body.w - 8.0f, 22.0f}, m_hierarchySearch, "Search emitters");

    const f32 listY = body.y + 30.0f;
    const Rect list{body.x, listY, body.w, body.Bottom() - listY};
    const f32 contentH = 54.0f + static_cast<f32>(m_asset.emitters.size()) * 34.0f + 10.0f;
    m_hierarchyScroll = ui.VerticalScroll(Slate::Context::ID("lumex.hier.scroll"), list, contentH,
                                          m_hierarchyScroll);
    ui.PushClip(list);
    f32 y = list.y - m_hierarchyScroll;

    // System row.
    {
        const Rect row{list.x + 4.0f, y, list.w - 8.0f, 46.0f};
        const bool selected = m_selection.kind == SelectionKind::System;
        if (selected) ui.PanelRounded(row, t.accentMuted, 3.0f);
        if (ui.Selectable(Slate::Context::ID("lumex.hier.system"),
                          {row.x + 6.0f, row.y + 2.0f, row.w - 12.0f, 22.0f},
                          m_asset.name.empty() ? "LumeX System" : m_asset.name, selected)) {
            SelectSystem();
        }
        ui.LabelIn({row.x + 10.0f, row.y + 22.0f, row.w - 16.0f, 18.0f},
                   std::to_string(m_asset.emitters.size()) + " emitters · seed " +
                       std::to_string(m_asset.randomSeed) +
                       (m_asset.deterministic ? " · deterministic" : ""),
                   t.textDim);
        y += 52.0f;
    }

    for (usize i = 0; i < m_asset.emitters.size(); ++i) {
        auto& em = m_asset.emitters[i];
        if (!MatchesFilter(em.name, m_hierarchySearch)) continue;
        const Rect row{list.x + 4.0f, y, list.w - 8.0f, 32.0f};
        const bool selected = m_selection.kind == SelectionKind::Emitter &&
                              m_selection.emitter == static_cast<int>(i);
        if (selected) ui.Panel(row, t.accentMuted);
        else if (i % 2 == 1) ui.Panel(row, t.listRowAlt);

        Rect check{row.x + 4.0f, row.y + 8.0f, 16.0f, 16.0f};
        bool enabled = em.enabled;
        if (ui.Checkbox(Slate::Context::ID("lumex.hier.enabled." + std::to_string(i)), check, "", enabled)) {
            PushUndo("emitter enabled");
            em.enabled = enabled;
            MarkDirty();
            Compile();
        }

        const Color swatchColor = ToSlateColor(em.colorGradient.IsEmpty()
                                                   ? em.colorStart
                                                   : em.colorGradient.Evaluate(0.0f));
        ui.drawList().AddRectFilledRounded({row.x + 24.0f, row.y + 11.0f, 10.0f, 10.0f},
                                           swatchColor.WithAlpha(230), 2.0f);

        if (ui.Selectable(Slate::Context::ID("lumex.hier.em." + std::to_string(i)),
                          {row.x + 40.0f, row.y + 3.0f, row.w - 118.0f, 26.0f}, em.name, selected)) {
            SelectEmitter(static_cast<int>(i));
        }
        const u32 particles = m_hasPreviewInstance
                                  ? m_previewService.GetEmitterParticleCount(m_previewInstance,
                                                                             static_cast<u32>(i))
                                  : 0;
        ui.LabelIn({row.Right() - 74.0f, row.y, 68.0f, row.h},
                   std::to_string(particles), t.textDim, Slate::Align::Right);
        y += 34.0f;
    }

    ui.PopClip();
}

// ---------------------------------------------------------------------------
// Graph
// ---------------------------------------------------------------------------

void LumeXEditor::DrawGraph(Slate::Context& ui, const Rect& rect) {
    const Slate::Theme& t = ui.theme();
    ui.Panel(rect, t.recessed);
    constexpr f32 kHeader = 26.0f;
    const Rect header{rect.x, rect.y, rect.w, kHeader};
    ui.Panel(header, t.surface2);
    ui.Heading({header.x + 8.0f, header.y, 80.0f, header.h}, "Graph", t.text);
    if (!m_asset.emitters.empty()) {
        std::vector<std::string> names;
        for (const auto& em : m_asset.emitters) names.push_back(em.name);
        const int current = std::max(0, m_selection.emitter);
        const Rect combo{header.Right() - 188.0f, header.y + 3.0f, 180.0f, header.h - 6.0f};
        const int picked = ui.Combo(Slate::Context::ID("lumex.graph.emitter"), combo, names, current);
        if (picked != current) { SelectEmitter(picked); m_graphController->ClearSelection(); }
    }
    const Rect body{rect.x, header.Bottom(), rect.w, rect.h - kHeader};
    if (!SelectedEmitter()) {
        ui.LabelIn(body, "Select an emitter to author its module graph.", t.textDim);
        return;
    }
    EnsureGraph(m_selection.emitter);
    m_graphWidget->Draw(ui, body);
}

// ---------------------------------------------------------------------------
// Module Stack
// ---------------------------------------------------------------------------

void LumeXEditor::DrawModuleStack(Slate::Context& ui, const Rect& rect) {
    const Slate::Theme& t = ui.theme();
    ui.Panel(rect, t.surface1);

    constexpr f32 kHeader = 28.0f;
    const Rect header{rect.x, rect.y, rect.w, kHeader};
    ui.Panel(header, t.surface2);
    ui.Panel({rect.x, header.Bottom() - 1.0f, rect.w, 1.0f}, t.separator);
    ui.Heading({header.x + 8.0f, header.y, 130.0f, header.h}, "Module Stack", t.text);

    auto* em = SelectedEmitter();
    if (!em) {
        ui.LabelIn({rect.x, header.Bottom(), rect.w, rect.h - kHeader},
                   "Select an emitter to view its module stack.", t.textDim, Slate::Align::Center);
        return;
    }

    // Add-module combo + button on the header.
    {
        std::vector<std::string> labels;
        for (const auto& def : ModuleCatalog()) labels.push_back(def.label);
        const f32 comboW = std::min(210.0f, rect.w * 0.46f);
        const Rect combo{header.Right() - comboW - 52.0f, header.y + 3.0f, comboW, header.h - 6.0f};
        m_moduleAddType = ui.Combo(Slate::Context::ID("lumex.modules.addtype"), combo, labels,
                                   std::clamp(m_moduleAddType, 0,
                                              static_cast<int>(labels.size()) - 1));
        const Rect add{combo.Right() + 4.0f, header.y + 3.0f, 44.0f, header.h - 6.0f};
        if (ui.Button(Slate::Context::ID("lumex.modules.add"), add, "Add")) {
            const auto& catalog = ModuleCatalog();
            if (m_moduleAddType >= 0 && m_moduleAddType < static_cast<int>(catalog.size()))
                AddModule(m_selection.emitter, catalog[static_cast<usize>(m_moduleAddType)].id);
        }
    }

    // Reorder / remove the selection.
    {
        const bool hasSelection = m_selection.module >= 0;
        const Rect remove{header.x + 104.0f, header.y + 3.0f, 30.0f, header.h - 6.0f};
        const Rect down{remove.Right() + 3.0f, header.y + 3.0f, 26.0f, header.h - 6.0f};
        const Rect up{down.Right() + 3.0f, header.y + 3.0f, 26.0f, header.h - 6.0f};
        if (ui.Button(Slate::Context::ID("lumex.modules.up"), up, "▲") && hasSelection)
            MoveModule(m_selection.emitter, m_selection.module, -1);
        if (ui.Button(Slate::Context::ID("lumex.modules.down"), down, "▼") && hasSelection)
            MoveModule(m_selection.emitter, m_selection.module, 1);
        if (ui.Button(Slate::Context::ID("lumex.modules.remove"), remove, "X") && hasSelection)
            RemoveModule(m_selection.emitter, m_selection.module);
    }

    const Rect body{rect.x, header.Bottom(), rect.w, rect.h - kHeader};
    const f32 contentH = static_cast<f32>(em->modules.size()) * 34.0f + 8.0f;
    m_hierarchyScroll = ui.VerticalScroll(Slate::Context::ID("lumex.modules.scroll"), body, contentH,
                                          std::min(m_hierarchyScroll, std::max(0.0f, contentH - body.h)));
    ui.PushClip(body);
    f32 y = body.y - m_hierarchyScroll + 4.0f;
    for (usize i = 0; i < em->modules.size(); ++i) {
        auto& module = em->modules[i];
        const ModuleDef* def = FindModuleDef(module.type);
        const Rect row{body.x + 4.0f, y, body.w - 8.0f, 30.0f};
        const bool selected = m_selection.module == static_cast<int>(i);
        if (selected) ui.Panel(row, t.accentMuted);
        else if (i % 2 == 1) ui.Panel(row, t.listRowAlt);

        bool enabled = module.enabled;
        if (ui.Checkbox(Slate::Context::ID("lumex.modules.enabled." + std::to_string(i)),
                        {row.x + 4.0f, row.y + 7.0f, 16.0f, 16.0f}, "", enabled)) {
            PushUndo("module enabled");
            module.enabled = enabled;
            MarkDirty();
            Compile();
        }
        std::string label = def ? def->label : module.type;
        if (def) label += "   " + def->category;
        if (ui.Selectable(Slate::Context::ID("lumex.modules.row." + std::to_string(i)),
                          {row.x + 26.0f, row.y + 2.0f, row.w - 32.0f, 26.0f}, label, selected)) {
            SelectModule(m_selection.emitter, static_cast<int>(i));
        }
        if (!module.enabled) {
            ui.drawList().AddLine({row.x + 28.0f, row.y + 15.0f}, {row.Right() - 6.0f, row.y + 15.0f},
                                  t.textDisabled, 1.0f);
        }
        y += 34.0f;
    }
    ui.PopClip();

    if (em->modules.empty()) {
        ui.LabelIn({body.x, body.y, body.w, 40.0f}, "No modules. Add one from the header.",
                   t.textDim, Slate::Align::Center);
    }
}

// ---------------------------------------------------------------------------
// Asset Browser
// ---------------------------------------------------------------------------

void LumeXEditor::DrawAssetBrowser(Slate::Context& ui, const Rect& rect) {
    const Slate::Theme& t = ui.theme();
    ui.Panel(rect, t.recessed);

    constexpr f32 kHeader = 28.0f;
    const Rect header{rect.x, rect.y, rect.w, kHeader};
    ui.Panel(header, t.surface2);
    ui.Panel({rect.x, header.Bottom() - 1.0f, rect.w, 1.0f}, t.separator);
    ui.Heading({header.x + 8.0f, header.y, 120.0f, header.h}, "Asset Browser", t.text);

    const Rect body{rect.x, header.Bottom(), rect.w, rect.h - kHeader};
    ui.SearchBox(Slate::Context::ID("lumex.assets.search"),
                 {body.x + 4.0f, body.y + 4.0f, body.w - 8.0f, 22.0f}, m_assetSearch, "Search LumeX assets");

    // Rescan the content root periodically (files may be created outside).
    const f32 now = ui.time();
    if (now - m_assetScanTime > 2.0f || m_assetFiles.empty()) {
        m_assetScanTime = now;
        m_assetFiles.clear();
        const std::filesystem::path root = m_services.contentRoot;
        if (!root.empty()) {
            std::error_code ec;
            for (auto it = std::filesystem::recursive_directory_iterator(
                     root, std::filesystem::directory_options::skip_permission_denied, ec);
                 !ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
                if (it.depth() > 8) {
                    it.disable_recursion_pending();
                    continue;
                }
                if (!it->is_regular_file(ec)) continue;
                const std::string ext = it->path().extension().string();
                if (ext == ".lumex" || ext == ".lmuex") m_assetFiles.push_back(it->path());
            }
            std::sort(m_assetFiles.begin(), m_assetFiles.end());
        }
    }

    const f32 listY = body.y + 30.0f;
    const Rect list{body.x, listY, body.w, body.Bottom() - listY};
    std::vector<const std::filesystem::path*> visible;
    for (const auto& file : m_assetFiles) {
        if (MatchesFilter(file.filename().string(), m_assetSearch)) visible.push_back(&file);
    }
    const f32 contentH = static_cast<f32>(visible.size()) * 30.0f + 8.0f;
    m_assetScroll = ui.VerticalScroll(Slate::Context::ID("lumex.assets.scroll"), list, contentH,
                                      m_assetScroll);
    ui.PushClip(list);
    f32 y = list.y - m_assetScroll + 4.0f;
    std::error_code equivalentError;
    for (const auto* file : visible) {
        const Rect row{list.x + 4.0f, y, list.w - 8.0f, 28.0f};
        const bool current =
            !m_assetPath.empty() && std::filesystem::equivalent(*file, m_assetPath, equivalentError);
        if (current) ui.Panel(row, t.accentMuted);
        const Rect hit{row.x + 4.0f, row.y + 2.0f, row.w - 8.0f, 24.0f};
        if (ui.Selectable(Slate::Context::ID("lumex.assets." + file->generic_string()), hit,
                          file->stem().string(), current)) {
            if (ui.mouseDoubleClicked(0) && m_services.openAsset) m_services.openAsset(*file);
        }
        std::error_code ec;
        const auto rel = std::filesystem::relative(file->parent_path(), m_services.contentRoot, ec);
        ui.LabelIn({row.x + 10.0f, row.y + 13.0f, row.w - 20.0f, 14.0f},
                   ec ? file->parent_path().string() : rel.generic_string(), t.textDim);
        y += 30.0f;
    }
    ui.PopClip();

    if (visible.empty()) {
        ui.LabelIn({list.x, list.y, list.w, 40.0f},
                   m_assetFiles.empty() ? "No .lumex assets found in this project."
                                        : "No assets match the search.",
                   t.textDim, Slate::Align::Center);
    }
    ui.LabelIn({list.x + 4.0f, list.Bottom() - 18.0f, list.w - 8.0f, 16.0f},
               std::to_string(visible.size()) + " LumeX assets · double-click to open",
               t.textDisabled);
}

// ---------------------------------------------------------------------------
// Parameters
// ---------------------------------------------------------------------------

void LumeXEditor::DrawParameters(Slate::Context& ui, const Rect& rect) {
    const Slate::Theme& t = ui.theme();
    ui.Panel(rect, t.surface1);

    constexpr f32 kHeader = 28.0f;
    const Rect header{rect.x, rect.y, rect.w, kHeader};
    ui.Panel(header, t.surface2);
    ui.Panel({rect.x, header.Bottom() - 1.0f, rect.w, 1.0f}, t.separator);
    ui.Heading({header.x + 8.0f, header.y, 120.0f, header.h}, "Parameters", t.text);

    EnsureStandardParameters();

    const Rect body{rect.x, header.Bottom(), rect.w, rect.h - kHeader};
    ui.SearchBox(Slate::Context::ID("lumex.params.search"),
                 {body.x + 4.0f, body.y + 4.0f, body.w - 8.0f, 22.0f}, m_parameterSearch,
                 "Search parameters");

    // Add row.
    const Rect addRow{body.x + 6.0f, body.y + 32.0f, body.w - 12.0f, 24.0f};
    {
        const f32 nameW = std::max(70.0f, addRow.w * 0.36f);
        ui.TextField(Slate::Context::ID("lumex.params.newname"),
                     {addRow.x, addRow.y, nameW, addRow.h}, m_newParameterName, "New parameter");
        const std::vector<std::string> types{"float", "int", "bool", "vec2", "vec3", "vec4",
                                             "string"};
        const Rect typeRect{addRow.x + nameW + 4.0f, addRow.y, 76.0f, addRow.h};
        m_newParameterType = ui.Combo(Slate::Context::ID("lumex.params.newtype"), typeRect, types,
                                      std::clamp(m_newParameterType, 0,
                                                 static_cast<int>(types.size()) - 1));
        const Rect add{typeRect.Right() + 4.0f, addRow.y, 46.0f, addRow.h};
        if (ui.Button(Slate::Context::ID("lumex.params.add"), add, "Add")) {
            const std::string name = m_newParameterName;
            if (name.empty()) {
                m_statusMessage = "Parameter name is required";
                m_statusTime = 3.0f;
            } else if (m_asset.userParameters.contains(name)) {
                m_statusMessage = "'" + name + "' already exists";
                m_statusTime = 3.0f;
            } else {
                PushUndo("add parameter");
                switch (m_newParameterType) {
                    case 1: m_asset.userParameters[name] = i32{0}; break;
                    case 2: m_asset.userParameters[name] = false; break;
                    case 3: m_asset.userParameters[name] = Math::Vec2{0.0f, 0.0f}; break;
                    case 4: m_asset.userParameters[name] = Math::Vec3{0.0f, 0.0f, 0.0f}; break;
                    case 5: m_asset.userParameters[name] = Math::Vec4{1.0f, 1.0f, 1.0f, 1.0f}; break;
                    case 6: m_asset.userParameters[name] = std::string{}; break;
                    default: m_asset.userParameters[name] = 1.0f; break;  // neutral for Multiply links
                }
                // Expose it on the component Details panel (User Parameters).
                LumeX::LumeXUserParameterInfo info;
                info.name = name;
                info.displayName = name;
                info.uiMin = 0.0f;
                info.uiMax = m_newParameterType == 0 ? 4.0f : 1.0f;
                m_asset.userParameterInfo.push_back(std::move(info));
                m_newParameterName.clear();
                m_dirty = true;
                m_statusMessage = "Added parameter '" + name + "'";
                m_statusTime = 3.0f;
            }
        }
        const Rect reset{add.Right() + 4.0f, addRow.y, 58.0f, addRow.h};
        if (ui.Button(Slate::Context::ID("lumex.params.reset"), reset, "Defaults")) {
            PushUndo("reset parameters");
            m_asset.userParameters["SpawnRateScale"] = 1.0f;
            m_asset.userParameters["LifetimeScale"] = 1.0f;
            m_asset.userParameters["GravityScale"] = 1.0f;
            m_asset.userParameters["DragScale"] = 1.0f;
            m_asset.userParameters["SizeScale"] = 1.0f;
            m_asset.userParameters["Wind"] = Math::Vec3{0.0f, 0.0f, 0.0f};
            m_asset.userParameters["ColorTint"] = Math::Vec4{1.0f, 1.0f, 1.0f, 1.0f};
            m_dirty = true;
            for (const auto& [name, value] : m_asset.userParameters) {
                if (m_hasPreviewInstance) m_previewService.SetParameter(m_previewInstance, name, value);
            }
            m_statusMessage = "Parameter defaults restored";
            m_statusTime = 3.0f;
        }
    }

    const f32 listY = addRow.Bottom() + 6.0f;
    const Rect list{body.x, listY, body.w, body.Bottom() - listY};

    std::vector<std::string> names;
    for (const auto& [name, value] : m_asset.userParameters) {
        (void)value;
        if (MatchesFilter(name, m_parameterSearch)) names.push_back(name);
    }
    std::sort(names.begin(), names.end(), [](const std::string& a, const std::string& b) {
        const bool sa = IsStandardParameter(a), sb = IsStandardParameter(b);
        if (sa != sb) return sa;
        return a < b;
    });

    const f32 contentH = static_cast<f32>(names.size()) * 30.0f + 6.0f;
    m_parametersScroll = ui.VerticalScroll(Slate::Context::ID("lumex.params.scroll"), list, contentH,
                                           m_parametersScroll);
    ui.PushClip(list);
    f32 y = list.y - m_parametersScroll + 3.0f;
    std::string removeName;
    for (const auto& name : names) {
        auto it = m_asset.userParameters.find(name);
        if (it == m_asset.userParameters.end()) continue;
        auto& value = it->second;
        const Rect row{list.x + 4.0f, y, list.w - 8.0f, 28.0f};
        if (IsStandardParameter(name)) ui.Panel(row, t.listRowAlt);
        const bool standard = IsStandardParameter(name);
        ui.LabelIn({row.x + 6.0f, row.y, 104.0f, row.h}, Truncate(name, 16),
                   standard ? t.text : t.textDim);
        if (standard) {
            ui.drawList().AddRectFilledRounded({row.x + 2.0f, row.y + 8.0f, 3.0f, 12.0f},
                                               t.accentMuted, 1.0f);
        }
        const f32 typeW = 46.0f;
        const f32 removeW = 20.0f;
        const f32 linkW = standard ? 0.0f : 40.0f;
        const f32 fieldX = row.x + 116.0f;
        const f32 fieldW = std::max(50.0f, row.Right() - fieldX - typeW - removeW - linkW - 12.0f);
        ui.LabelIn({row.Right() - typeW - removeW - 6.0f, row.y, typeW, row.h},
                   ParameterTypeName(value), t.textDisabled, Slate::Align::Right);
        const bool changed = DrawParameterValue(
            ui, Slate::Context::ID("lumex.params.value." + name), value,
            {fieldX, row.y + 2.0f, fieldW, row.h - 4.0f});
        if (changed) {
            PushUndo();
            m_dirty = true;
            if (m_hasPreviewInstance)
                m_previewService.SetParameter(m_previewInstance, name, value);
            m_statusMessage = name + " = " + ParameterTypeName(value);
            m_statusTime = 3.0f;
        }
        if (!standard) {
            // Niagara "Link Inputs": bind this user parameter to emitter
            // properties. Each entry toggles one link; linked ones are checked.
            const Rect link{row.Right() - removeW - typeW - linkW - 8.0f, row.y + 5.0f, linkW, 18.0f};
            usize linkCount = 0;
            std::string linkList;
            for (const auto& b : m_asset.parameterBindings) {
                if (b.parameter != name) continue;
                ++linkCount;
                linkList += (b.emitterId.empty() ? std::string("All") : b.emitterId) + "." + b.property + "\n";
            }
            const u64 linkId = Slate::Context::ID("lumex.params.link." + name);
            const std::string linkLabel = linkCount ? "Link " + std::to_string(linkCount) : "Link";
            if (ui.Button(linkId, link, linkLabel) && !ui.IsMenuOpen(linkId)) {
                Slate::MenuBuilder menu;
                auto addSection = [&](const std::string& emitterId, const std::string& title) {
                    menu.BeginSection(title);
                    for (const auto& prop : LumeX::LumeXBindableProperties()) {
                        const std::string property(prop.name);
                        const bool linked = std::any_of(
                            m_asset.parameterBindings.begin(), m_asset.parameterBindings.end(),
                            [&](const LumeX::LumeXParameterBinding& b) {
                                return b.parameter == name && b.emitterId == emitterId && b.property == property;
                            });
                        Slate::MenuEntryOptions opt;
                        opt.checked = linked;
                        opt.tooltip = std::string(prop.category) + ": " + std::string(prop.displayName);
                        menu.AddEntry(std::string(prop.displayName), Slate::Icon::Dot,
                                      [this, name, emitterId, property] {
                                          ToggleParameterBinding(name, emitterId, property);
                                      },
                                      opt);
                    }
                    menu.EndSection();
                };
                addSection({}, "All Emitters");
                for (const auto& em : m_asset.emitters) addSection(em.id, em.name);
                Slate::MenuOptions options;
                options.searchable = true;
                options.searchHint = "Search properties";
                options.maxHeight = ui.displayHeight() * 0.5f;
                ui.OpenMenuBelow(linkId, link, menu.Build(), options);
            }
            ui.Tooltip(linkId ^ 0x11ull, link,
                       linkCount ? "Linked to:\n" + linkList
                                 : std::string("Link this parameter to emitter properties"));
            const Rect remove{row.Right() - removeW - 4.0f, row.y + 5.0f, removeW - 2.0f, 18.0f};
            if (ui.Button(Slate::Context::ID("lumex.params.remove." + name), remove, "x"))
                removeName = name;
        }
        y += 30.0f;
    }
    ui.PopClip();

    if (!removeName.empty()) {
        PushUndo("remove parameter");
        m_asset.userParameters.erase(removeName);
        std::erase_if(m_asset.parameterBindings,
                      [&](const LumeX::LumeXParameterBinding& b) { return b.parameter == removeName; });
        std::erase_if(m_asset.userParameterInfo,
                      [&](const LumeX::LumeXUserParameterInfo& i) { return i.name == removeName; });
        m_dirty = true;
        m_statusMessage = "Removed parameter '" + removeName + "'";
        m_statusTime = 3.0f;
    }
}

// ---------------------------------------------------------------------------
// Performance
// ---------------------------------------------------------------------------

void LumeXEditor::DrawPerformance(Slate::Context& ui, const Rect& rect) {
    const Slate::Theme& t = ui.theme();
    ui.Panel(rect, t.surface1);

    constexpr f32 kHeader = 28.0f;
    const Rect header{rect.x, rect.y, rect.w, kHeader};
    ui.Panel(header, t.surface2);
    ui.Panel({rect.x, header.Bottom() - 1.0f, rect.w, 1.0f}, t.separator);
    ui.Heading({header.x + 8.0f, header.y, 120.0f, header.h}, "Performance", t.text);

    // Preview quality: a real service setting, not a display-only value.
    {
        const std::vector<std::string> labels{"Low", "Medium", "High", "Ultra"};
        int quality = std::clamp(static_cast<int>(std::lround(m_prefs.defaultPreviewQuality)), 0, 3);
        const Rect combo{header.Right() - 104.0f, header.y + 3.0f, 96.0f, header.h - 6.0f};
        const int picked = ui.Combo(Slate::Context::ID("lumex.perf.quality"), combo, labels, quality);
        if (picked != quality) {
            m_prefs.defaultPreviewQuality = static_cast<f32>(picked);
            if (m_hasPreviewInstance)
                m_previewService.SetQualityLevel(m_previewInstance,
                                                 static_cast<LumeX::QualityLevel>(picked));
            m_statusMessage = "Preview quality: " + labels[static_cast<usize>(picked)];
            m_statusTime = 3.0f;
        }
    }

    const Rect body{rect.x, header.Bottom(), rect.w, rect.h - kHeader};
    const f32 graphH = std::clamp(body.h * 0.44f, 56.0f, 120.0f);
    const Rect stats{body.x + 8.0f, body.y + 6.0f, body.w - 16.0f, body.h - graphH - 18.0f};
    const Rect graphArea{body.x + 8.0f, stats.Bottom() + 4.0f, body.w - 16.0f, graphH};

    auto metric = [&](f32& y, std::string_view label, std::string value, Color color) {
        ui.LabelIn({stats.x, y, stats.w * 0.52f, 18.0f}, label, t.textDim);
        ui.LabelIn({stats.x + stats.w * 0.5f, y, stats.w * 0.5f, 18.0f}, value, color,
                   Slate::Align::Right);
        y += 18.0f;
    };
    f32 y = stats.y;
    metric(y, "Active particles",
           std::to_string(m_stats.activeParticles) + " / " +
               std::to_string(m_stats.allocatedParticleCapacity),
           t.text);
    metric(y, "Active emitters",
           std::to_string(m_stats.activeEmitters) + " / " + std::to_string(m_asset.emitters.size()),
           t.text);
    metric(y, "CPU simulation", FormatFloat(m_smoothedTickMs, 3) + " ms", t.accent);
    metric(y, "Frame", FormatFloat(m_lastFrameMs, 2) + " ms", t.textDim);
    metric(y, "CPU memory",
           FormatFloat(static_cast<f32>(m_stats.cpuMemoryBytes) / 1048576.0f, 2) + " MB", t.text);
    metric(y, "GPU memory",
           FormatFloat(static_cast<f32>(m_stats.gpuMemoryBytes) / 1048576.0f, 2) + " MB",
           t.textDisabled);
    metric(y, "Dropped spawns", std::to_string(m_stats.droppedSpawns),
           m_stats.droppedSpawns > 0 ? t.warning : t.textDim);
    metric(y, "Dropped events", std::to_string(m_stats.droppedEvents),
           m_stats.droppedEvents > 0 ? t.warning : t.textDim);

    // Real sample graph: active particles (accent) and CPU tick ms (green).
    ui.PanelRounded(graphArea, Color::RGB(14, 14, 15), 3.0f);
    ui.drawList().AddRectOutlineRounded(graphArea, t.panelBorder, 1.0f, 3.0f);
    for (int i = 0; i <= 3; ++i) {
        const f32 gy = graphArea.y + graphArea.h * (static_cast<f32>(i) / 3.0f);
        ui.drawList().AddLine({graphArea.x, gy}, {graphArea.Right(), gy},
                              Color::RGBA(60, 60, 64, 70), 1.0f);
    }
    if (m_samples.size() > 1) {
        f32 maxParticles = 1.0f;
        f32 maxTick = 0.001f;
        for (const auto& s : m_samples) {
            maxParticles = std::max(maxParticles, s.particles);
            maxTick = std::max(maxTick, s.tickMs);
        }
        Vec2 prevP{}, prevT{};
        bool hasPrev = false;
        for (usize i = 0; i < m_samples.size(); ++i) {
            const f32 fx = static_cast<f32>(i) / static_cast<f32>(m_samples.size() - 1);
            const Vec2 p{graphArea.x + fx * graphArea.w,
                         graphArea.Bottom() - (m_samples[i].particles / maxParticles) * graphArea.h *
                                                0.9f};
            const Vec2 tick{graphArea.x + fx * graphArea.w,
                            graphArea.Bottom() - (m_samples[i].tickMs / maxTick) * graphArea.h * 0.9f};
            if (hasPrev) {
                ui.drawList().AddLine(prevP, p, t.accent, 1.5f);
                ui.drawList().AddLine(prevT, tick, t.success, 1.0f);
            }
            prevP = p;
            prevT = tick;
            hasPrev = true;
        }
        ui.LabelIn({graphArea.x + 6.0f, graphArea.y + 2.0f, graphArea.w - 12.0f, 16.0f},
                   "particles (orange) · CPU ms (green) · " +
                       std::to_string(m_samples.size()) + " samples",
                   t.textDisabled);
    } else {
        ui.LabelIn(graphArea, "Play the effect to collect performance samples.", t.textDim,
                   Slate::Align::Center);
    }
}

// ---------------------------------------------------------------------------
// Details
// ---------------------------------------------------------------------------

void LumeXEditor::DrawModuleParamRows(Slate::Context& ui, const Rect& rect,
                                      LumeXModuleBinding& binding, const ModuleDef& def,
                                      f32& y, f32 rowHeight, f32 labelWidth) {
    const Slate::Theme& t = ui.theme();
    for (const auto& param : def.params) {
        const Rect row{rect.x + 6.0f, y, rect.w - 12.0f, rowHeight};
        if (row.Bottom() > rect.y - rowHeight && row.y < rect.Bottom() + rowHeight) {
            ui.LabelIn({row.x, row.y, labelWidth, row.h}, param.label, t.textDim);
            const Rect field{row.x + labelWidth, row.y + 1.0f,
                             std::max(30.0f, row.w - labelWidth - 2.0f), row.h - 2.0f};
            f32 value = ModuleValue(binding, param.key, param.def);
            bool changed = false;
            if (param.key == "shape") {
                std::vector<std::string> items;
                for (int i = 0; i <= 11; ++i) items.push_back(EmitterShapeName(static_cast<LumeX::EmitterShape>(i)));
                const int index = std::clamp(static_cast<int>(value), 0, 11);
                const int picked = ui.Combo(Slate::Context::ID(std::string("lumex.mod.") + def.id + "." +
                                                               param.key),
                                            field, items, index);
                if (picked != index) {
                    value = static_cast<f32>(picked);
                    changed = true;
                }
            } else if (param.key == "kind") {
                std::vector<std::string> items;
                for (int i = 0; i <= 8; ++i) items.push_back(RendererKindName(static_cast<LumeX::RendererKind>(i)));
                const int index = std::clamp(static_cast<int>(value), 0, 8);
                const int picked = ui.Combo(Slate::Context::ID(std::string("lumex.mod.") + def.id + "." +
                                                               param.key),
                                            field, items, index);
                if (picked != index) {
                    value = static_cast<f32>(picked);
                    changed = true;
                }
            } else if (param.integer && param.min == 0.0f && param.max == 1.0f) {
                bool flag = value > 0.5f;
                if (ui.Checkbox(Slate::Context::ID(std::string("lumex.mod.") + def.id + "." + param.key),
                                {field.x, field.y, 16.0f, field.h}, "", flag)) {
                    value = flag ? 1.0f : 0.0f;
                    changed = true;
                }
            } else if (param.integer) {
                i32 intValue = static_cast<i32>(std::lround(value));
                Slate::SpinBoxOptions opts;
                opts.min = static_cast<f64>(param.min);
                opts.max = static_cast<f64>(param.max);
                opts.delta = 1.0;
                opts.minFractionalDigits = 0;
                opts.maxFractionalDigits = 0;
                opts.enableWheel = true;
                if (ui.SpinBoxInt(Slate::Context::ID(std::string("lumex.mod.") + def.id + "." +
                                                     param.key),
                                  field, intValue, opts)
                        .changed) {
                    value = static_cast<f32>(intValue);
                    changed = true;
                }
            } else {
                Slate::SpinBoxOptions opts;
                opts.min = static_cast<f64>(param.min);
                opts.max = static_cast<f64>(param.max);
                opts.speed = 0.01;
                opts.enableWheel = true;
                if (ui.SpinBox(Slate::Context::ID(std::string("lumex.mod.") + def.id + "." + param.key),
                               field, value, opts)
                        .changed) {
                    changed = true;
                }
            }
            if (changed) {
                PushUndo();
                SetModuleValue(binding, param.key, value);
                MarkDirty();
            }
        }
        y += rowHeight;
    }
}

void LumeXEditor::DrawDetails(Slate::Context& ui, const Rect& rect) {
    const u64 revision = m_editRevision;
    const SelectionKind kind = m_selection.kind;
    const int emitter = m_selection.emitter;
    DrawDetailsPanel(ui, rect);
    // Module selection shows the same emitter fields, so sync for both.
    if (m_editRevision != revision && (kind == SelectionKind::Emitter || kind == SelectionKind::Module))
        SyncModulesFromEmitter(emitter);
}

void LumeXEditor::DrawDetailsPanel(Slate::Context& ui, const Rect& rect) {
    const Slate::Theme& t = ui.theme();
    ui.Panel(rect, t.surface1);

    constexpr f32 kHeader = 28.0f;
    const Rect header{rect.x, rect.y, rect.w, kHeader};
    ui.Panel(header, t.surface2);
    ui.Panel({rect.x, header.Bottom() - 1.0f, rect.w, 1.0f}, t.separator);
    ui.Heading({header.x + 8.0f, header.y, 120.0f, header.h}, "Details", t.text);

    const Rect body{rect.x, header.Bottom(), rect.w, rect.h - kHeader};

    m_detailsScroll = ui.VerticalScroll(Slate::Context::ID("lumex.details.scroll"), body,
                                        m_detailsContentHeight, m_detailsScroll);
    ui.PushClip(body);

    const f32 labelWidth = std::min(124.0f, body.w * 0.44f);
    f32 y = body.y + 6.0f - m_detailsScroll;
    const f32 startY = y;
    auto rowRect = [&](std::string_view label) {
        const Rect row{body.x + 4.0f, y, body.w - 8.0f, kRowH + 4.0f};
        ui.LabelIn({row.x + 4.0f, row.y, labelWidth, row.h}, label, t.textDim);
        y += kRowH + 6.0f;
        return Rect{row.x + labelWidth + 4.0f, row.y + 1.0f,
                    std::max(30.0f, row.w - labelWidth - 10.0f), kRowH};
    };
    auto section = [&](std::string_view label) {
        y += 6.0f;
        ui.LabelIn({body.x + 8.0f, y, body.w - 16.0f, 18.0f}, label, t.accent);
        ui.drawList().AddLine({body.x + 8.0f, y + 18.0f}, {body.Right() - 8.0f, y + 18.0f},
                              t.propertyDivider, 1.0f);
        y += 24.0f;
    };
    auto pushUndoFor = [&](bool changed, std::string_view reason) {
        if (changed) {
            PushUndo(reason);
            MarkDirty();
        }
    };
    // Asset slot (engine asset picker: thumbnail + searchable dropdown + drop
    // target). `kind` selects the asset list, drag type and wording.
    enum class SlotKind { Material, Texture };
    auto assetPicker = [&](SlotKind kind, std::string_view label, std::string_view id,
                           const std::string& path, std::string_view noneTooltip,
                           const std::function<void(const std::string&)>& assign) {
        const bool isMaterial = kind == SlotKind::Material;
        constexpr f32 thumbSize = 44.0f;
        const Rect row{body.x + 4.0f, y, body.w - 8.0f, thumbSize};
        const f32 valueX = row.x + labelWidth + 4.0f;
        ui.LabelIn({row.x + 4.0f, row.y, labelWidth, row.h}, label, t.textDim);

        const Rect thumb{valueX, row.y, thumbSize, thumbSize};
        const bool thumbHover = thumb.Contains(ui.mouse());
        ui.PanelRoundedBordered(thumb, t.surface2, thumbHover ? t.focusRing : t.outline,
                                t.radius.sm, thumbHover ? t.border.thick : t.border.hairline);
        if (!path.empty() && m_services.assetThumbnail) {
            if (const TextureHandle texture = m_services.assetThumbnail(path))
                ui.Image(texture, thumb.Inset(2.0f, 2.0f), Slate::Color::RGB(255, 255, 255));
        }

        const f32 pickerX = thumb.Right() + 6.0f;
        const Rect pick{pickerX, row.y + (thumbSize - kRowH) * 0.5f,
                        std::max(60.0f, row.Right() - pickerX), kRowH};
        const u64 pickId = Slate::Context::ID(std::string(id) + ".pick");
        const bool pickHover = pick.Contains(ui.mouse());
        const bool pickOpen = ui.IsMenuOpen(pickId);
        ui.PanelRoundedBordered(pick, pickHover || pickOpen ? t.surface4 : t.surface3,
                                pickOpen ? t.focusRing : t.outline, t.radius.sm,
                                t.border.hairline);
        std::string name = path;
        if (const usize slash = name.find_last_of('/'); slash != std::string::npos)
            name.erase(0, slash + 1);
        ui.LabelIn({pick.x + 8.0f, pick.y, pick.w - 28.0f, pick.h},
                   path.empty() ? "None" : name, path.empty() ? t.textDim : t.text);
        Slate::DrawIcon(ui, {pick.Right() - 20.0f, pick.y + 4.0f, 14.0f, 14.0f},
                        Slate::Icon::ChevronDown, t.textDim);
        if (pickHover && ui.mousePressed(0) && !pickOpen) {
            Slate::MenuBuilder menu;
            menu.BeginSection("Current");
            menu.AddEntry("None", Slate::Icon::Reset, [assign] { assign({}); },
                          {.tooltip = std::string(noneTooltip)});
            menu.EndSection();
            menu.BeginSection(isMaterial ? "Materials" : "Textures");
            const auto& lister = isMaterial ? m_services.listMaterials : m_services.listTextures;
            if (lister) {
                const auto thumbnail = m_services.assetThumbnail;
                for (const std::string& candidate : lister()) {
                    if (candidate.empty()) continue;
                    std::string candidateName = candidate;
                    if (const usize slash = candidateName.find_last_of('/');
                        slash != std::string::npos)
                        candidateName.erase(0, slash + 1);
                    menu.AddEntry(
                        candidateName,
                        Slate::MenuIcon::Thumbnail(
                            [thumbnail, candidate] {
                                return thumbnail ? thumbnail(candidate) : TextureHandle{0};
                            },
                            isMaterial ? Slate::Icon::Sphere : Slate::Icon::Image),
                        [assign, candidate] { assign(candidate); }, {.tooltip = candidate});
                }
            }
            menu.EndSection();
            Slate::MenuOptions options;
            options.searchable = true;
            options.searchHint = isMaterial ? "Search materials" : "Search textures";
            options.iconSize = 32.0f;
            options.maxHeight = ui.displayHeight() * 0.45f;
            ui.OpenMenuBelow(pickId, pick, menu.Build(), options);
        }
        ui.Tooltip(pickId ^ 0x7177ull, pick, path.empty() ? std::string(noneTooltip) : path);

        if (const Slate::DragPayload* drop =
                ui.AcceptDrop(row, isMaterial ? "asset/material" : "asset/texture")) {
            if (!drop->data.empty() && drop->data != path) assign(drop->data);
        }
        y += thumbSize + 6.0f;
    };
    auto materialPicker = [&](std::string_view id, const std::string& path,
                              const std::function<void(const std::string&)>& assign) {
        assetPicker(SlotKind::Material, "Material", id, path, "Use the default particle material.", assign);
    };

    if (m_selection.kind == SelectionKind::System) {
        ui.Heading({body.x + 8.0f, y, body.w - 16.0f, 24.0f},
                   m_asset.name.empty() ? "LumeX System" : m_asset.name, t.text);
        y += 28.0f;

        bool nameChanged = false;
        {
            Rect r = rowRect("Name");
            nameChanged = ui.TextField(Slate::Context::ID("lumex.details.system.name"), r,
                                       m_asset.name);
        }
        pushUndoFor(nameChanged, "system name");

        bool enabled = m_asset.deterministic;
        {
            Rect r = rowRect("Deterministic");
            if (ui.Checkbox(Slate::Context::ID("lumex.details.system.det"), {r.x, r.y, 16.0f, r.h},
                            "", enabled)) {
                PushUndo("deterministic");
                m_asset.deterministic = enabled;
                MarkDirty();
            }
        }
        {
            Rect r = rowRect("Random Seed");
            i32 seed = static_cast<i32>(m_asset.randomSeed);
            Slate::SpinBoxOptions opts;
            opts.min = 0.0;
            opts.max = 2147483647.0;
            opts.delta = 1.0;
            opts.minFractionalDigits = 0;
            opts.maxFractionalDigits = 0;
            if (ui.SpinBoxInt(Slate::Context::ID("lumex.details.system.seed"), r, seed, opts).changed) {
                PushUndo("random seed");
                m_asset.randomSeed = static_cast<u32>(std::max(0, seed));
                MarkDirty();
            }
        }
        {
            Rect r = rowRect("Warmup (s)");
            if (ui.SpinBox(Slate::Context::ID("lumex.details.system.warmup"), r, m_asset.warmupTime,
                           {.min = 0.0, .max = 60.0, .speed = 0.01})
                    .changed) {
                PushUndo("warmup");
                MarkDirty();
            }
        }
        {
            Rect r = rowRect("Simulation Speed");
            if (ui.SpinBox(Slate::Context::ID("lumex.details.system.speed"), r, m_asset.playbackRate,
                           {.min = 0.0, .max = 10.0, .speed = 0.01, .enableWheel = true})
                    .changed) {
                PushUndo("simulation speed");
                m_asset.playbackRate = std::clamp(m_asset.playbackRate, 0.0f, 10.0f);
                MarkDirty();
            }
            ui.Tooltip(Slate::Context::ID("lumex.details.system.speed.tip"), r,
                       "How fast the effect itself simulates (saved with the asset): "
                       "2 = twice as fast, 0.5 = slow motion, 0 = frozen. "
                       "Multiplies each actor's Playback Speed.");
        }
        {
            Rect r = rowRect("Fixed Timestep");
            f32 hz = m_asset.fixedTimestep > 0.0f ? 1.0f / m_asset.fixedTimestep : 60.0f;
            if (ui.SpinBox(Slate::Context::ID("lumex.details.system.hz"), r, hz,
                           {.min = 1.0, .max = 480.0, .delta = 1.0, .minFractionalDigits = 0})
                    .changed) {
                PushUndo("timestep");
                m_asset.fixedTimestep = 1.0f / std::max(1.0f, hz);
                MarkDirty();
            }
        }
        {
            Rect r = rowRect("Max Substeps");
            i32 steps = static_cast<i32>(m_asset.maxSubsteps);
            if (ui.SpinBoxInt(Slate::Context::ID("lumex.details.system.substeps"), r, steps,
                              {.min = 1.0, .max = 32.0, .delta = 1.0, .minFractionalDigits = 0,
                               .maxFractionalDigits = 0})
                    .changed) {
                PushUndo("substeps");
                m_asset.maxSubsteps = static_cast<u32>(std::max(1, steps));
                MarkDirty();
            }
        }

        section("Compilation");
        {
            const int errors = static_cast<int>(std::count_if(
                m_diagnostics.begin(), m_diagnostics.end(), [](const Diagnostic& d) {
                    return d.severity == Diagnostic::Severity::Error;
                }));
            const int warnings = static_cast<int>(std::count_if(
                m_diagnostics.begin(), m_diagnostics.end(), [](const Diagnostic& d) {
                    return d.severity == Diagnostic::Severity::Warning;
                }));
            f32 dy = y;
            ui.LabelIn({body.x + 8.0f, dy, body.w - 16.0f, 18.0f},
                       std::to_string(errors) + " errors · " + std::to_string(warnings) +
                           " warnings",
                       errors > 0 ? t.error : (warnings > 0 ? t.warning : t.success));
            dy += 20.0f;
            for (const auto& d : m_diagnostics) {
                const Color color = d.severity == Diagnostic::Severity::Error
                                        ? t.error
                                        : (d.severity == Diagnostic::Severity::Warning ? t.warning
                                                                                       : t.textDim);
                ui.LabelIn({body.x + 12.0f, dy, body.w - 24.0f, 18.0f}, "• " + d.message, color);
                dy += 18.0f;
            }
            if (m_diagnostics.empty())
                ui.LabelIn({body.x + 12.0f, dy, body.w - 24.0f, 18.0f}, "No diagnostics.", t.textDim);
            y = dy;
        }
    } else if (auto* em = SelectedEmitter()) {
        ui.Heading({body.x + 8.0f, y, body.w - 16.0f, 24.0f}, em->name, t.text);
        y += 28.0f;

        if (m_selection.kind == SelectionKind::Module && m_selection.module >= 0 &&
            m_selection.module < static_cast<int>(em->modules.size())) {
            auto& target = m_asset.emitters[static_cast<usize>(m_selection.emitter)];
            auto& mod = target.modules[static_cast<usize>(m_selection.module)];
            if (mod.type == "Material" || mod.type == "Renderer") {
                section("Selected Module (" + mod.type + ")");
                materialPicker(
                    "lumex.details.top.material", target.materialPath,
                    [this, emitter = m_selection.emitter](const std::string& path) {
                        auto& materialPath =
                            m_asset.emitters[static_cast<usize>(emitter)].materialPath;
                        if (materialPath == path) return;
                        PushUndo("material");
                        materialPath = path;
                        MarkDirty();
                    });
            }
        }

        {
            Rect r = rowRect("Name");
            std::string name = em->name;
            if (ui.TextField(Slate::Context::ID("lumex.details.em.name"), r, name)) {
                PushUndo("emitter name");
                m_asset.emitters[static_cast<usize>(m_selection.emitter)].name = name;
                MarkDirty();
            }
        }
        {
            Rect r = rowRect("Enabled");
            bool enabled = em->enabled;
            if (ui.Checkbox(Slate::Context::ID("lumex.details.em.enabled"), {r.x, r.y, 16.0f, r.h},
                            "", enabled)) {
                PushUndo("emitter enabled");
                m_asset.emitters[static_cast<usize>(m_selection.emitter)].enabled = enabled;
                MarkDirty();
            }
        }

        section("Simulation");
        {
            Rect r = rowRect("Target");
            std::vector<std::string> items{"Auto", "CPU", "GPU"};
            int index = std::clamp(static_cast<int>(em->simTarget), 0, 2);
            const int picked = ui.Combo(Slate::Context::ID("lumex.details.em.target"), r, items, index);
            if (picked != index) {
                PushUndo("sim target");
                m_asset.emitters[static_cast<usize>(m_selection.emitter)].simTarget =
                    static_cast<LumeX::SimulationTarget>(picked);
                MarkDirty();
            }
        }
        {
            Rect r = rowRect("Space");
            std::vector<std::string> items{"Local", "World", "Custom"};
            int index = std::clamp(static_cast<int>(em->simSpace), 0, 2);
            const int picked = ui.Combo(Slate::Context::ID("lumex.details.em.space"), r, items, index);
            if (picked != index) {
                PushUndo("sim space");
                m_asset.emitters[static_cast<usize>(m_selection.emitter)].simSpace =
                    static_cast<LumeX::SimulationSpace>(picked);
                MarkDirty();
            }
        }
        section("Emission");
        {
            Rect r = rowRect("Duration (s)");
            if (ui.SpinBox(Slate::Context::ID("lumex.details.em.duration"), r, em->duration,
                           {.min = 0.01, .max = 600.0, .speed = 0.01})
                    .changed) {
                PushUndo("duration");
                MarkDirty();
            }
        }
        {
            Rect r = rowRect("Looping");
            bool looping = em->looping;
            if (ui.Checkbox(Slate::Context::ID("lumex.details.em.looping"), {r.x, r.y, 16.0f, r.h},
                            "", looping)) {
                PushUndo("looping");
                m_asset.emitters[static_cast<usize>(m_selection.emitter)].looping = looping;
                MarkDirty();
            }
        }
        {
            Rect r = rowRect("Start Delay (s)");
            if (ui.SpinBox(Slate::Context::ID("lumex.details.em.delay"), r, em->startDelay,
                           {.min = 0.0, .max = 600.0, .speed = 0.01})
                    .changed) {
                PushUndo("start delay");
                MarkDirty();
            }
        }
        {
            Rect r = rowRect("Spawn Rate");
            if (ui.SpinBox(Slate::Context::ID("lumex.details.em.rate"), r, em->spawnRate,
                           {.min = 0.0, .max = 100000.0, .speed = 0.2})
                    .changed) {
                PushUndo("spawn rate");
                MarkDirty();
            }
        }
        {
            Rect r = rowRect("Max Particles");
            i32 maxParticles = static_cast<i32>(em->maxParticles);
            if (ui.SpinBoxInt(Slate::Context::ID("lumex.details.em.max"), r, maxParticles,
                              {.min = 1.0, .max = 1048576.0, .delta = 64.0, .minFractionalDigits = 0,
                               .maxFractionalDigits = 0})
                    .changed) {
                PushUndo("max particles");
                m_asset.emitters[static_cast<usize>(m_selection.emitter)].maxParticles =
                    static_cast<u32>(std::max(1, maxParticles));
                MarkDirty();
            }
        }

        section("Shape");
        {
            Rect r = rowRect("Shape");
            std::vector<std::string> items;
            for (int i = 0; i <= 11; ++i)
                items.push_back(EmitterShapeName(static_cast<LumeX::EmitterShape>(i)));
            int index = std::clamp(static_cast<int>(em->shape), 0, 11);
            const int picked = ui.Combo(Slate::Context::ID("lumex.details.em.shape"), r, items, index);
            if (picked != index) {
                PushUndo("shape");
                m_asset.emitters[static_cast<usize>(m_selection.emitter)].shape =
                    static_cast<LumeX::EmitterShape>(picked);
                MarkDirty();
            }
        }
        {
            Rect r = rowRect("Radius");
            if (ui.SpinBox(Slate::Context::ID("lumex.details.em.radius"), r, em->shapeRadius,
                           {.min = 0.0, .max = 500.0, .speed = 0.01})
                    .changed) {
                PushUndo("shape radius");
                MarkDirty();
            }
        }
        {
            Rect r = rowRect("Inner Radius");
            if (ui.SpinBox(Slate::Context::ID("lumex.details.em.inner"), r, em->shapeInnerRadius,
                           {.min = 0.0, .max = 500.0, .speed = 0.01})
                    .changed) {
                PushUndo("inner radius");
                MarkDirty();
            }
        }
        {
            Rect r = rowRect("Extents");
            f32 values[3] = {em->shapeExtents.x, em->shapeExtents.y, em->shapeExtents.z};
            if (ui.VectorField(Slate::Context::ID("lumex.details.em.extents"), r, values, 3,
                               {.min = 0.0, .max = 500.0, .speed = 0.01})
                    .changed) {
                PushUndo("extents");
                m_asset.emitters[static_cast<usize>(m_selection.emitter)].shapeExtents =
                    {values[0], values[1], values[2]};
                MarkDirty();
            }
        }
        {
            Rect r = rowRect("Cone Angle");
            if (ui.SpinBox(Slate::Context::ID("lumex.details.em.cone"), r, em->coneAngleDeg,
                           {.min = 0.0, .max = 180.0, .speed = 0.2})
                    .changed) {
                PushUndo("cone angle");
                MarkDirty();
            }
        }
        {
            Rect r = rowRect("Surface Only");
            bool surface = em->surfaceOnly;
            if (ui.Checkbox(Slate::Context::ID("lumex.details.em.surface"), {r.x, r.y, 16.0f, r.h},
                            "", surface)) {
                PushUndo("surface only");
                m_asset.emitters[static_cast<usize>(m_selection.emitter)].surfaceOnly = surface;
                MarkDirty();
            }
        }

        section("Life & Color");
        {
            Rect r = rowRect("Lifetime Min");
            if (ui.SpinBox(Slate::Context::ID("lumex.details.em.lmin"), r, em->lifetimeMin,
                           {.min = 0.01, .max = 120.0, .speed = 0.005})
                    .changed) {
                PushUndo("lifetime min");
                MarkDirty();
            }
        }
        {
            Rect r = rowRect("Lifetime Max");
            if (ui.SpinBox(Slate::Context::ID("lumex.details.em.lmax"), r, em->lifetimeMax,
                           {.min = 0.01, .max = 120.0, .speed = 0.005})
                    .changed) {
                PushUndo("lifetime max");
                MarkDirty();
            }
        }
        {
            Rect r = rowRect("Velocity Min");
            f32 values[3] = {em->velocityMin.x, em->velocityMin.y, em->velocityMin.z};
            if (ui.VectorField(Slate::Context::ID("lumex.details.em.vmin"), r, values, 3,
                               {.speed = 0.01})
                    .changed) {
                PushUndo("velocity min");
                m_asset.emitters[static_cast<usize>(m_selection.emitter)].velocityMin =
                    {values[0], values[1], values[2]};
                MarkDirty();
            }
        }
        {
            Rect r = rowRect("Velocity Max");
            f32 values[3] = {em->velocityMax.x, em->velocityMax.y, em->velocityMax.z};
            if (ui.VectorField(Slate::Context::ID("lumex.details.em.vmax"), r, values, 3,
                               {.speed = 0.01})
                    .changed) {
                PushUndo("velocity max");
                m_asset.emitters[static_cast<usize>(m_selection.emitter)].velocityMax =
                    {values[0], values[1], values[2]};
                MarkDirty();
            }
        }
        {
            Rect r = rowRect("Sprite Size Min");
            f32 values[2] = {em->spriteSizeMin.x, em->spriteSizeMin.y};
            if (ui.VectorField(Slate::Context::ID("lumex.details.em.smin"), r, values, 2,
                               {.min = 0.01, .speed = 0.01})
                    .changed) {
                PushUndo("sprite size min");
                m_asset.emitters[static_cast<usize>(m_selection.emitter)].spriteSizeMin = {values[0], values[1]};
                MarkDirty();
            }
        }
        {
            Rect r = rowRect("Sprite Size Max");
            f32 values[2] = {em->spriteSizeMax.x, em->spriteSizeMax.y};
            if (ui.VectorField(Slate::Context::ID("lumex.details.em.smax"), r, values, 2,
                               {.min = 0.01, .speed = 0.01})
                    .changed) {
                PushUndo("sprite size max");
                m_asset.emitters[static_cast<usize>(m_selection.emitter)].spriteSizeMax = {values[0], values[1]};
                MarkDirty();
            }
        }
        {
            Rect r = rowRect("Color Start");
            f32 values[4] = {em->colorStart.x, em->colorStart.y, em->colorStart.z, em->colorStart.w};
            if (ui.VectorField(Slate::Context::ID("lumex.details.em.cstart"), r, values, 4,
                               {.min = 0.0, .max = 1.0, .speed = 0.005})
                    .changed) {
                PushUndo("color start");
                m_asset.emitters[static_cast<usize>(m_selection.emitter)].colorStart =
                    {values[0], values[1], values[2], values[3]};
                MarkDirty();
            }
        }
        {
            Rect r = rowRect("Color End");
            f32 values[4] = {em->colorEnd.x, em->colorEnd.y, em->colorEnd.z, em->colorEnd.w};
            if (ui.VectorField(Slate::Context::ID("lumex.details.em.cend"), r, values, 4,
                               {.min = 0.0, .max = 1.0, .speed = 0.005})
                    .changed) {
                PushUndo("color end");
                m_asset.emitters[static_cast<usize>(m_selection.emitter)].colorEnd =
                    {values[0], values[1], values[2], values[3]};
                MarkDirty();
            }
        }

        section("Forces");
        {
            Rect r = rowRect("Gravity");
            f32 values[3] = {em->gravity.x, em->gravity.y, em->gravity.z};
            if (ui.VectorField(Slate::Context::ID("lumex.details.em.gravity"), r, values, 3,
                               {.min = -200.0, .max = 200.0, .speed = 0.05})
                    .changed) {
                PushUndo("gravity");
                m_asset.emitters[static_cast<usize>(m_selection.emitter)].gravity =
                    {values[0], values[1], values[2]};
                MarkDirty();
            }
        }
        {
            Rect r = rowRect("Wind");
            f32 values[3] = {em->wind.x, em->wind.y, em->wind.z};
            if (ui.VectorField(Slate::Context::ID("lumex.details.em.wind"), r, values, 3,
                               {.min = -200.0, .max = 200.0, .speed = 0.05})
                    .changed) {
                PushUndo("wind");
                m_asset.emitters[static_cast<usize>(m_selection.emitter)].wind =
                    {values[0], values[1], values[2]};
                MarkDirty();
            }
        }
        {
            Rect r = rowRect("Drag");
            if (ui.SpinBox(Slate::Context::ID("lumex.details.em.drag"), r, em->drag,
                           {.min = 0.0, .max = 100.0, .speed = 0.01})
                    .changed) {
                PushUndo("drag");
                MarkDirty();
            }
        }
        {
            Rect r = rowRect("Curl Amplitude");
            if (ui.SpinBox(Slate::Context::ID("lumex.details.em.curl"), r, em->curlNoiseAmplitude,
                           {.min = 0.0, .max = 200.0, .speed = 0.01})
                    .changed) {
                PushUndo("curl noise");
                MarkDirty();
            }
        }
        {
            Rect r = rowRect("Curl Frequency");
            if (ui.SpinBox(Slate::Context::ID("lumex.details.em.curlf"), r, em->curlNoiseFrequency,
                           {.min = 0.0, .max = 100.0, .speed = 0.01})
                    .changed) {
                PushUndo("curl frequency");
                MarkDirty();
            }
        }
        {
            Rect r = rowRect("Curl Speed");
            if (ui.SpinBox(Slate::Context::ID("lumex.details.em.curls"), r, em->curlNoiseSpeed,
                           {.min = 0.0, .max = 20.0, .speed = 0.01})
                    .changed) {
                PushUndo("curl speed");
                em->curlNoiseSpeed = std::max(0.0f, em->curlNoiseSpeed);
                MarkDirty();
            }
            ui.Tooltip(Slate::Context::ID("lumex.details.em.curls.tip"), r,
                       "How fast the turbulence evolves. 0 freezes the noise field, so "
                       "the effect always bends the same way; raise it to make swirls "
                       "form, drift and re-form over time.");
        }
        {
            Rect r = rowRect("Vortex");
            if (ui.SpinBox(Slate::Context::ID("lumex.details.em.vortex"), r, em->vortexStrength,
                           {.min = -200.0, .max = 200.0, .speed = 0.05})
                    .changed) {
                PushUndo("vortex");
                MarkDirty();
            }
        }
        {
            Rect r = rowRect("Radial Force");
            if (ui.SpinBox(Slate::Context::ID("lumex.details.em.radial"), r, em->radialForceStrength,
                           {.min = -200.0, .max = 200.0, .speed = 0.05})
                    .changed) {
                PushUndo("radial force");
                MarkDirty();
            }
        }

        section("Collision");
        {
            Rect r = rowRect("Plane Collision");
            bool enabled = em->enablePlaneCollision;
            if (ui.Checkbox(Slate::Context::ID("lumex.details.em.collide"), {r.x, r.y, 16.0f, r.h},
                            "", enabled)) {
                PushUndo("plane collision");
                m_asset.emitters[static_cast<usize>(m_selection.emitter)].enablePlaneCollision =
                    enabled;
                MarkDirty();
            }
        }
        {
            Rect r = rowRect("Plane Y");
            if (ui.SpinBox(Slate::Context::ID("lumex.details.em.planey"), r, em->collisionPlaneY,
                           {.min = -200.0, .max = 200.0, .speed = 0.01})
                    .changed) {
                PushUndo("collision plane");
                MarkDirty();
            }
        }
        {
            Rect r = rowRect("Restitution");
            if (ui.SpinBox(Slate::Context::ID("lumex.details.em.restitution"), r,
                           em->collisionRestitution, {.min = 0.0, .max = 1.0, .speed = 0.005})
                    .changed) {
                PushUndo("restitution");
                MarkDirty();
            }
        }
        {
            Rect r = rowRect("Friction");
            if (ui.SpinBox(Slate::Context::ID("lumex.details.em.friction"), r, em->collisionFriction,
                           {.min = 0.0, .max = 1.0, .speed = 0.005})
                    .changed) {
                PushUndo("collision friction");
                MarkDirty();
            }
        }

        section("Renderer");
        {
            Rect r = rowRect("Renderer");
            std::vector<std::string> items;
            for (int i = 0; i <= 8; ++i)
                items.push_back(RendererKindName(static_cast<LumeX::RendererKind>(i)));
            int index = std::clamp(static_cast<int>(em->renderer), 0, 8);
            const int picked = ui.Combo(Slate::Context::ID("lumex.details.em.renderer"), r, items, index);
            if (picked != index) {
                PushUndo("renderer");
                m_asset.emitters[static_cast<usize>(m_selection.emitter)].renderer =
                    static_cast<LumeX::RendererKind>(picked);
                MarkDirty();
            }
        }
        {
            materialPicker(
                "lumex.details.em.material", em->materialPath,
                [this, emitter = m_selection.emitter](const std::string& path) {
                    auto& materialPath =
                        m_asset.emitters[static_cast<usize>(emitter)].materialPath;
                    if (materialPath == path) return;
                    PushUndo("material");
                    materialPath = path;
                    MarkDirty();
                });
        }
        if (em->renderer == LumeX::RendererKind::Sprite || em->renderer == LumeX::RendererKind::Flipbook) {
            const int emitter = m_selection.emitter;
            auto& target = m_asset.emitters[static_cast<usize>(emitter)];
            section("Sprite Material");
            assetPicker(SlotKind::Texture, "Texture", "lumex.sprite.tex", em->spriteTexturePath,
                        "No texture: the material's first texture, else a soft round dot.",
                        [this, emitter](const std::string& path) {
                            auto& em = m_asset.emitters[static_cast<usize>(emitter)];
                            if (em.spriteTexturePath == path) return;
                            PushUndo("sprite texture");
                            em.spriteTexturePath = path;
                            // Flipbook sheets named "..._8x8" set their grid, so the
                            // sprite shows one frame instead of the whole sheet.
                            u32 cols = 0, rows = 0;
                            if (LumeX::ParseFlipbookGrid(path, cols, rows)) {
                                em.flipbookCols = cols;
                                em.flipbookRows = rows;
                                SyncModulesFromEmitter(emitter);
                            }
                            MarkDirty();
                        });
            assetPicker(SlotKind::Texture, "Normal Map", "lumex.sprite.normal", em->spriteNormalPath,
                        "No normal map: a rounded billboard normal (Lit only).",
                        [this, emitter](const std::string& path) {
                            auto& dst = m_asset.emitters[static_cast<usize>(emitter)].spriteNormalPath;
                            if (dst == path) return;
                            PushUndo("sprite normal map");
                            dst = path;
                            MarkDirty();
                        });
            auto spriteSpin = [&](const char* label, const char* id, f32& dst, f32 cur, f64 minV, f64 maxV,
                                  f64 spd, const char* tip) {
                Rect r = rowRect(label);
                f32 v = cur;
                if (ui.SpinBox(Slate::Context::ID(id), r, v,
                               {.min = minV, .max = maxV, .speed = spd, .enableWheel = true})
                        .changed) {
                    PushUndo(label);
                    dst = v;
                    MarkDirty();
                }
                ui.Tooltip(Slate::Context::ID(std::string(id) + ".tip"), r, tip);
            };
            {
                Rect r = rowRect("Blend Mode");
                const std::vector<std::string> items{"Alpha", "Additive"};
                const int index = em->spriteBlend == LumeX::SpriteBlend::Additive ? 1 : 0;
                const int picked = ui.Combo(Slate::Context::ID("lumex.sprite.blend"), r, items, index);
                if (picked != index) {
                    PushUndo("sprite blend");
                    target.spriteBlend = picked == 1 ? LumeX::SpriteBlend::Additive : LumeX::SpriteBlend::Alpha;
                    MarkDirty();
                }
                ui.Tooltip(Slate::Context::ID("lumex.sprite.blend.tip"), r,
                           "Alpha: covers what is behind (smoke, dust, debris). Additive: adds light, so "
                           "overlapping sprites build a hot bright core (fire, sparks, glows).");
            }
            {
                Rect r = rowRect("Lighting");
                const std::vector<std::string> items{"Unlit", "Lit"};
                const int index = em->spriteLighting == LumeX::SpriteLighting::Lit ? 1 : 0;
                const int picked = ui.Combo(Slate::Context::ID("lumex.sprite.lighting"), r, items, index);
                if (picked != index) {
                    PushUndo("sprite lighting");
                    target.spriteLighting = picked == 1 ? LumeX::SpriteLighting::Lit : LumeX::SpriteLighting::Unlit;
                    MarkDirty();
                }
                ui.Tooltip(Slate::Context::ID("lumex.sprite.lighting.tip"), r,
                           "Unlit: colour x texture (fire, sparks, glows). Lit: shaded by the sun and sky "
                           "through the normal map (smoke, dust, debris).");
            }
            if (em->spriteLighting == LumeX::SpriteLighting::Lit) {
                spriteSpin("Normal Strength", "lumex.sprite.nstr", target.spriteNormalStrength,
                           em->spriteNormalStrength, 0.0, 2.0, 0.01,
                           "How strongly the normal map (or rounded normal) bends the lighting. 0 = flat card.");
                spriteSpin("Translucency", "lumex.sprite.transl", target.spriteTranslucency,
                           em->spriteTranslucency, 0.0, 1.0, 0.01,
                           "Sunlight scattered through the sprite when the sun is behind it (thin smoke glows).");
                spriteSpin("Self-Lit", "lumex.sprite.emis", target.spriteEmissiveStrength,
                           em->spriteEmissiveStrength, 0.0, 1.0, 0.01,
                           "Share of the colour kept unshaded (embers, hot smoke cores).");
            }
            spriteSpin("Heat Haze", "lumex.sprite.haze", target.heatHazeStrength, em->heatHazeStrength, 0.0, 5.0,
                       0.01, "Turns these sprites into a heat-haze field: the scene behind them shimmers like "
                             "air above a fire instead of drawing colour. Sprite opacity masks it; 0 = off.");
            if (em->heatHazeStrength > 0.0f) {
                spriteSpin("Haze Speed", "lumex.sprite.hazespeed", target.heatHazeSpeed, em->heatHazeSpeed, 0.0,
                           20.0, 0.05, "How fast the shimmer rises and churns.");
            }
            spriteSpin("Rotation Range", "lumex.sprite.rotrange", target.spriteRotationRangeDeg,
                       em->spriteRotationRangeDeg, 0.0, 360.0, 1.0,
                       "Spawn rotation spread in degrees around upright. 360 = any angle (smoke, "
                       "sparks); small values keep flames and directional sheets upright.");
            spriteSpin("Soft Fade", "lumex.sprite.soft", target.spriteSoftFade, em->spriteSoftFade, 0.0, 10.0,
                       0.01, "Metres over which sprites fade out where they meet geometry (no hard edges "
                             "where smoke touches the ground). 0 = off.");
            spriteSpin("Erosion", "lumex.sprite.erosion", target.spriteErosion, em->spriteErosion, 0.0, 1.0,
                       0.01, "Dissolves the texture's thin parts first as the particle ages, like smoke "
                             "breaking up, instead of a uniform fade.");
            {
                Rect r = rowRect("Random Start");
                bool v = em->flipbookRandomStart;
                if (ui.Toggle(Slate::Context::ID("lumex.sprite.randstart"), {r.x, r.y, 38.0f, r.h}, v)) {
                    PushUndo("random start frame");
                    target.flipbookRandomStart = v;
                    MarkDirty();
                }
                ui.Tooltip(Slate::Context::ID("lumex.sprite.randstart.tip"), r,
                           "Each particle starts its flipbook at a random frame, so neighbouring flames "
                           "and puffs do not animate in lockstep.");
            }
            {
                Rect r = rowRect("Frame Blend");
                bool v = em->spriteFrameBlend;
                if (ui.Toggle(Slate::Context::ID("lumex.sprite.fblend"), {r.x, r.y, 38.0f, r.h}, v)) {
                    PushUndo("frame blend");
                    target.spriteFrameBlend = v;
                    MarkDirty();
                }
                ui.Tooltip(Slate::Context::ID("lumex.sprite.fblend.tip"), r,
                           "Cross-fade between flipbook frames for smooth motion at low frame counts.");
            }
        }
        if (em->renderer == LumeX::RendererKind::Mesh) {
            auto& target = m_asset.emitters[static_cast<usize>(m_selection.emitter)];
            {
                Rect r = rowRect("Mesh Path");
                std::string path = em->meshPath;
                if (ui.TextField(Slate::Context::ID("lumex.details.em.mesh"), r, path)) {
                    PushUndo("mesh path");
                    target.meshPath = path;
                    MarkDirty();
                }
            }
            {
                Rect r = rowRect("Rotation 3D Min");
                f32 v[3] = {em->rotation3DMinDeg.x, em->rotation3DMinDeg.y, em->rotation3DMinDeg.z};
                if (ui.VectorField(Slate::Context::ID("lumex.details.em.rot3dmin"), r, v, 3, {.speed = 1.0, .enableWheel = true}).changed) {
                    PushUndo("rotation 3D min");
                    target.rotation3DMinDeg = {v[0], v[1], v[2]};
                    MarkDirty();
                }
            }
            {
                Rect r = rowRect("Rotation 3D Max");
                f32 v[3] = {em->rotation3DMaxDeg.x, em->rotation3DMaxDeg.y, em->rotation3DMaxDeg.z};
                if (ui.VectorField(Slate::Context::ID("lumex.details.em.rot3dmax"), r, v, 3, {.speed = 1.0, .enableWheel = true}).changed) {
                    PushUndo("rotation 3D max");
                    target.rotation3DMaxDeg = {v[0], v[1], v[2]};
                    MarkDirty();
                }
            }
            {
                Rect r = rowRect("Angular Vel Min");
                f32 v[3] = {em->angularVelocityMinDeg.x, em->angularVelocityMinDeg.y, em->angularVelocityMinDeg.z};
                if (ui.VectorField(Slate::Context::ID("lumex.details.em.angmin"), r, v, 3, {.speed = 1.0, .enableWheel = true}).changed) {
                    PushUndo("angular velocity min");
                    target.angularVelocityMinDeg = {v[0], v[1], v[2]};
                    MarkDirty();
                }
            }
            {
                Rect r = rowRect("Angular Vel Max");
                f32 v[3] = {em->angularVelocityMaxDeg.x, em->angularVelocityMaxDeg.y, em->angularVelocityMaxDeg.z};
                if (ui.VectorField(Slate::Context::ID("lumex.details.em.angmax"), r, v, 3, {.speed = 1.0, .enableWheel = true}).changed) {
                    PushUndo("angular velocity max");
                    target.angularVelocityMaxDeg = {v[0], v[1], v[2]};
                    MarkDirty();
                }
            }
            {
                Rect r = rowRect("Cast Shadows");
                bool v = em->meshCastShadows;
                if (ui.Toggle(Slate::Context::ID("lumex.details.em.castshadow"), {r.x, r.y, 38.0f, r.h}, v)) {
                    PushUndo("cast shadows");
                    target.meshCastShadows = v;
                    MarkDirty();
                }
            }
            {
                Rect r = rowRect("Receive Lighting");
                bool v = em->meshReceiveLighting;
                if (ui.Toggle(Slate::Context::ID("lumex.details.em.recvlgt"), {r.x, r.y, 38.0f, r.h}, v)) {
                    PushUndo("receive lighting");
                    target.meshReceiveLighting = v;
                    MarkDirty();
                }
            }
        }
        if (em->renderer == LumeX::RendererKind::Volumetric) {
            auto& target = m_asset.emitters[static_cast<usize>(m_selection.emitter)];
            section("Volumetric Renderer");
            auto spinF = [&](const char* label, const char* id, f32& dst, f32 cur, f64 minV, f64 maxV, f64 spd) {
                Rect r = rowRect(label);
                f32 v = cur;
                if (ui.SpinBox(Slate::Context::ID(id), r, v, {.min = minV, .max = maxV, .speed = spd, .enableWheel = true}).changed) {
                    PushUndo(label);
                    dst = v;
                    MarkDirty();
                }
            };
            spinF("Density Multiplier", "lumex.vol.dens", target.volumetricDensityMultiplier, em->volumetricDensityMultiplier, 0.0, 20.0, 0.02);
            spinF("Radius Multiplier", "lumex.vol.rad", target.volumetricRadiusMultiplier, em->volumetricRadiusMultiplier, 0.05, 10.0, 0.02);
            {
                Rect r = rowRect("Density Falloff");
                const std::vector<std::string> items{"Gaussian", "Smooth", "Linear"};
                int idx = std::clamp(static_cast<int>(em->volumetricDensityFalloff), 0, 2);
                int picked = ui.Combo(Slate::Context::ID("lumex.vol.falloff"), r, items, idx);
                if (picked != idx) {
                    PushUndo("density falloff");
                    target.volumetricDensityFalloff = static_cast<LumeX::DensityFalloff>(picked);
                    MarkDirty();
                }
            }
            {
                Rect r = rowRect("Volume Resolution");
                i32 v = static_cast<i32>(em->volumetricResolution);
                if (ui.SpinBoxInt(Slate::Context::ID("lumex.vol.res"), r, v,
                                  {.min = 16.0, .max = 128.0, .delta = 8.0, .minFractionalDigits = 0, .maxFractionalDigits = 0}).changed) {
                    PushUndo("volume resolution");
                    target.volumetricResolution = static_cast<u32>(std::clamp(v, 16, 128));
                    MarkDirty();
                }
            }
            {
                Rect r = rowRect("Ray March Steps");
                i32 v = static_cast<i32>(em->volumetricRayMarchSteps);
                if (ui.SpinBoxInt(Slate::Context::ID("lumex.vol.steps"), r, v,
                                  {.min = 8.0, .max = 128.0, .delta = 4.0, .minFractionalDigits = 0, .maxFractionalDigits = 0}).changed) {
                    PushUndo("ray march steps");
                    target.volumetricRayMarchSteps = static_cast<u32>(std::clamp(v, 8, 128));
                    MarkDirty();
                }
            }
            spinF("Max Ray Distance", "lumex.vol.maxdist", target.volumetricMaxRayDistance, em->volumetricMaxRayDistance, 1.0, 500.0, 0.5);
            spinF("Scattering Strength", "lumex.vol.scat", target.volumetricScatteringStrength, em->volumetricScatteringStrength, 0.0, 10.0, 0.02);
            spinF("Absorption Strength", "lumex.vol.abs", target.volumetricAbsorptionStrength, em->volumetricAbsorptionStrength, 0.0, 10.0, 0.02);
            spinF("Emission Multiplier", "lumex.vol.emit", target.volumetricEmissionMultiplier, em->volumetricEmissionMultiplier, 0.0, 20.0, 0.05);
            spinF("Anisotropy", "lumex.vol.aniso", target.volumetricAnisotropy, em->volumetricAnisotropy, -0.9, 0.9, 0.01);
            {
                Rect r = rowRect("Shadow Quality");
                const std::vector<std::string> items{"Off", "Low", "Medium", "High"};
                int idx = std::clamp(static_cast<int>(em->volumetricShadowQuality), 0, 3);
                int picked = ui.Combo(Slate::Context::ID("lumex.vol.shadow"), r, items, idx);
                if (picked != idx) {
                    PushUndo("volumetric shadow quality");
                    target.volumetricShadowQuality = static_cast<LumeX::ShadowQuality>(picked);
                    MarkDirty();
                }
            }
            spinF("Noise Strength", "lumex.vol.nstr", target.volumetricNoiseStrength, em->volumetricNoiseStrength, 0.0, 2.0, 0.01);
            spinF("Noise Frequency", "lumex.vol.nfreq", target.volumetricNoiseFrequency, em->volumetricNoiseFrequency, 0.05, 16.0, 0.05);
            {
                Rect r = rowRect("Temporal Accum");
                bool v = em->volumetricTemporalAccumulation;
                if (ui.Toggle(Slate::Context::ID("lumex.vol.temp"), {r.x, r.y, 38.0f, r.h}, v)) {
                    PushUndo("temporal accumulation");
                    target.volumetricTemporalAccumulation = v;
                    MarkDirty();
                }
            }
            {
                Rect r = rowRect("Rendering Quality");
                const std::vector<std::string> items{"Low", "Medium", "High", "Ultra"};
                int idx = std::clamp(static_cast<int>(em->volumetricRenderingQuality), 0, 3);
                int picked = ui.Combo(Slate::Context::ID("lumex.vol.qual"), r, items, idx);
                if (picked != idx) {
                    PushUndo("volumetric quality");
                    target.volumetricRenderingQuality = static_cast<LumeX::QualityLevel>(picked);
                    MarkDirty();
                }
            }
            {
                Rect r = rowRect("Distance LOD");
                bool v = em->volumetricDistanceLod;
                if (ui.Toggle(Slate::Context::ID("lumex.vol.lod"), {r.x, r.y, 38.0f, r.h}, v)) {
                    PushUndo("distance LOD");
                    target.volumetricDistanceLod = v;
                    MarkDirty();
                }
            }
            spinF("LOD Distance", "lumex.vol.loddist", target.volumetricLodDistance, em->volumetricLodDistance, 5.0, 500.0, 0.5);
            {
                Rect r = rowRect("Anisotropic Scale");
                f32 v[3] = {em->volumetricAnisotropicScale.x, em->volumetricAnisotropicScale.y, em->volumetricAnisotropicScale.z};
                if (ui.VectorField(Slate::Context::ID("lumex.vol.ascale"), r, v, 3, {.speed = 0.02, .enableWheel = true}).changed) {
                    PushUndo("anisotropic scale");
                    target.volumetricAnisotropicScale = {std::max(0.05f, v[0]), std::max(0.05f, v[1]), std::max(0.05f, v[2])};
                    MarkDirty();
                }
            }
            spinF("Temperature Scale", "lumex.vol.tscale", target.volumetricTemperatureScale, em->volumetricTemperatureScale, 0.0, 5.0, 0.02);
        }
        {
            Rect r = rowRect("Flipbook");
            i32 cols = static_cast<i32>(em->flipbookCols);
            i32 rows = static_cast<i32>(em->flipbookRows);
            const f32 half = (r.w - 6.0f) * 0.5f;
            const auto a = ui.SpinBoxInt(Slate::Context::ID("lumex.details.em.fbcols"),
                                         {r.x, r.y, half, r.h}, cols,
                                         {.min = 1.0, .max = 64.0, .delta = 1.0,
                                          .minFractionalDigits = 0, .maxFractionalDigits = 0});
            const auto b = ui.SpinBoxInt(Slate::Context::ID("lumex.details.em.fbrows"),
                                         {r.x + half + 6.0f, r.y, half, r.h}, rows,
                                         {.min = 1.0, .max = 64.0, .delta = 1.0,
                                          .minFractionalDigits = 0, .maxFractionalDigits = 0});
            if (a.changed || b.changed) {
                PushUndo("flipbook");
                auto& target = m_asset.emitters[static_cast<usize>(m_selection.emitter)];
                target.flipbookCols = static_cast<u32>(std::max(1, cols));
                target.flipbookRows = static_cast<u32>(std::max(1, rows));
                MarkDirty();
            }
        }

        section("Modules");
        {
            auto& target = m_asset.emitters[static_cast<usize>(m_selection.emitter)];
            for (usize m = 0; m < target.modules.size(); ++m) {
                if (m_selection.module == static_cast<int>(m)) {
                    const ModuleDef* def = FindModuleDef(target.modules[m].type);
                    if (!def) {
                        ui.LabelIn({body.x + 8.0f, y, body.w - 16.0f, 18.0f},
                                   "Unknown module '" + target.modules[m].type + "'", t.warning);
                        y += 20.0f;
                        continue;
                    }
                    ui.LabelIn({body.x + 8.0f, y, body.w - 16.0f, 18.0f}, def->label, t.text);
                    y += 20.0f;
                    if (target.modules[m].type == "Material" || target.modules[m].type == "Renderer") {
                        materialPicker(
                            "lumex.details.mod.material", target.materialPath,
                            [this, emitter = m_selection.emitter](const std::string& path) {
                                auto& materialPath =
                                    m_asset.emitters[static_cast<usize>(emitter)].materialPath;
                                if (materialPath == path) return;
                                PushUndo("material");
                                materialPath = path;
                                MarkDirty();
                            });
                    }
                    bool enabled = target.modules[m].enabled;
                    Rect r = rowRect("Enabled");
                    if (ui.Checkbox(Slate::Context::ID("lumex.details.module.enabled"),
                                    {r.x, r.y, 16.0f, r.h}, "", enabled)) {
                        PushUndo("module enabled");
                        target.modules[m].enabled = enabled;
                        MarkDirty();
                    }
                    DrawModuleParamRows(ui, body, target.modules[m], *def, y, kRowH + 6.0f,
                                        labelWidth);
                } else {
                    ui.LabelIn({body.x + 14.0f, y, body.w - 28.0f, 18.0f},
                               "• " + target.modules[m].type, t.textDim);
                    y += 18.0f;
                }
            }
        }
    } else {
        ui.LabelIn({body.x + 16.0f, body.y + 16.0f, body.w - 32.0f, 20.0f},
                   "Select the system, an emitter or a module.", t.textDim);
    }

    if (!m_diagnostics.empty() && m_selection.kind != SelectionKind::System) {
        y += 8.0f;
        ui.LabelIn({body.x + 8.0f, y, body.w - 16.0f, 18.0f}, "Diagnostics", t.accent);
        y += 20.0f;
        for (const auto& d : m_diagnostics) {
            const Color color = d.severity == Diagnostic::Severity::Error
                                    ? t.error
                                    : (d.severity == Diagnostic::Severity::Warning ? t.warning
                                                                                   : t.textDim);
            ui.LabelIn({body.x + 12.0f, y, body.w - 24.0f, 18.0f}, "• " + d.message, color);
            y += 18.0f;
        }
    }

    m_detailsContentHeight = std::max(200.0f, y - startY + 24.0f);
    ui.PopClip();
}

// ---------------------------------------------------------------------------
// Frame
// ---------------------------------------------------------------------------

void LumeXEditor::Draw(Slate::Context& ui, const Rect& area) {
    if (!m_loaded) {
        const Slate::Theme& t = ui.theme();
        ui.Panel(area, t.recessed);
        ui.LabelIn(area, "Open a .lumex asset to start authoring.", t.textDim, Slate::Align::Center);
        return;
    }

    UpdateSimulation(ui);

    constexpr f32 kToolbarH = 36.0f;
    constexpr f32 kStatusH = 22.0f;
    if (area.w < 40.0f || area.h < kToolbarH + kStatusH + 20.0f) return;

    DrawToolbar(ui, {area.x, area.y, area.w, kToolbarH});
    const Rect dockArea{area.x, area.y + kToolbarH, area.w, area.h - kToolbarH - kStatusH};
    m_dock.Draw(ui, dockArea);
    DrawStatusBar(ui, {area.x, area.Bottom() - kStatusH, area.w, kStatusH});
}

void LumeXEditor::DrawFloating(Slate::Context& ui) {
    if (m_graphWidget) m_graphWidget->DrawOverlays(ui);
}

}  // namespace Luma
