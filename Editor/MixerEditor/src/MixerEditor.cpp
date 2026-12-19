#include "Luma/MixerEditor/MixerEditor.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

#include "Luma/Audio/AudioApi.h"
#include "Luma/Audio/AudioEffect.h"
#include "Luma/Slate/Theme.h"

namespace Luma {

using Slate::Align;
using Slate::Color;
using Slate::Rect;
using Slate::Vec2;
namespace Api = Audio::Api;

namespace {

// --- Layout metrics (logical points; the UI scales them per-monitor) ---------
constexpr f32 kStripWidth = 150.0f;
constexpr f32 kStripGap = 12.0f;
constexpr f32 kToolbarH = 48.0f;
constexpr f32 kRackPad = 16.0f;
constexpr f32 kStripRadius = 10.0f;
constexpr f32 kPad = 10.0f;

// --- Meter / scale colours ---------------------------------------------------
const Color kMeterGreen = Color::RGB(66, 206, 110);
const Color kMeterAmber = Color::RGB(240, 192, 64);
const Color kMeterRed = Color::RGB(238, 74, 62);

// Parse "#rrggbb" into a Color; falls back to `def` on anything unexpected.
Color ParseColor(const std::string& hex, Color def) {
    if (hex.size() != 7 || hex[0] != '#') return def;
    auto nib = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    int r1 = nib(hex[1]), r2 = nib(hex[2]), g1 = nib(hex[3]), g2 = nib(hex[4]),
        b1 = nib(hex[5]), b2 = nib(hex[6]);
    if ((r1 | r2 | g1 | g2 | b1 | b2) < 0) return def;
    return Color::RGB(static_cast<u8>(r1 * 16 + r2), static_cast<u8>(g1 * 16 + g2),
                      static_cast<u8>(b1 * 16 + b2));
}

// A pleasant default strip colour derived from the bus name (stable hash → hue),
// used when the bus has no explicit colour set.
Color StripColor(const std::string& name) {
    u32 h = 2166136261u;
    for (char c : name) { h ^= static_cast<u8>(c); h *= 16777619u; }
    const f32 hue = static_cast<f32>(h % 360u);
    return Slate::HSVToRGB(hue, 0.55f, 0.92f);
}

f32 Clampf(f32 v, f32 lo, f32 hi) { return v < lo ? lo : (v > hi ? hi : v); }

// Normalised fader/scale position [0..1] for a dB value (shared by the fader,
// the scale ruler and the meter so they always line up).
f32 DbToT(f32 db) {
    return Clampf((db - Audio::kMinFaderDb) / (Audio::kMaxFaderDb - Audio::kMinFaderDb),
                  0.0f, 1.0f);
}

// The effect chain for a bus name in a mixer ("Master" -> the master chain);
// null for an unknown bus.
const std::vector<Audio::AudioEffectDef>* ChainOf(const Audio::AudioMixerAsset& m,
                                                  const std::string& bus) {
    if (bus.empty() || bus == Audio::kMasterBusName) return &m.masterEffects;
    if (const Audio::AudioBusDef* b = m.graph.Find(bus)) return &b->effects;
    return nullptr;
}

// A parameter value formatted for display ("1.2 kHz", "-6.0 dB", "4.0:1", ...).
std::string FormatParam(const Audio::AudioParamDesc& d, f32 v) {
    char buf[48];
    if (d.kind == Audio::AudioParamKind::Choice) {
        const int idx = static_cast<int>(std::lround(v));
        if (d.choices && idx >= 0 && idx < static_cast<int>(d.choiceCount)) return d.choices[idx];
        return std::to_string(idx);
    }
    if (d.kind == Audio::AudioParamKind::Bool) return v > 0.5f ? "On" : "Off";
    if (std::string(d.unit) == "Hz" && std::fabs(v) >= 1000.0f) {
        std::snprintf(buf, sizeof(buf), "%.2f kHz", static_cast<double>(v / 1000.0f));
        return buf;
    }
    std::snprintf(buf, sizeof(buf), "%.2f%s%s", static_cast<double>(v), d.unit[0] ? " " : "", d.unit);
    return buf;
}

// Normalized [0..1] <-> parameter value, honoring the descriptor's log scaling
// (so a frequency slider is perceptually even).
f32 ParamToNorm(const Audio::AudioParamDesc& d, f32 v) {
    if (d.logScale && d.min > 0.0f && d.max > d.min) {
        const f32 lv = std::log(Clampf(v, d.min, d.max));
        return (lv - std::log(d.min)) / (std::log(d.max) - std::log(d.min));
    }
    if (d.max <= d.min) return 0.0f;
    return Clampf((v - d.min) / (d.max - d.min), 0.0f, 1.0f);
}
f32 NormToParam(const Audio::AudioParamDesc& d, f32 norm) {
    norm = Clampf(norm, 0.0f, 1.0f);
    if (d.logScale && d.min > 0.0f && d.max > d.min)
        return d.min * std::exp(norm * (std::log(d.max) - std::log(d.min)));
    return d.min + norm * (d.max - d.min);
}

}  // namespace

MixerEditor::MixerEditor(MixerEditorServices services) : m_services(std::move(services)) {
    m_mixer = Audio::AudioMixerAsset::Default();
}

bool MixerEditor::OpenFile(const std::filesystem::path& file) {
    std::string err;
    Audio::AudioMixerAsset loaded;
    if (!Audio::LoadMixerFromFile(loaded, file, &err)) {
        if (m_services.log) m_services.log("Error", "Cannot open mixer '" + file.string() + "': " + err);
        return false;
    }
    loaded.Sanitize();
    m_mixer = std::move(loaded);
    m_path = file;
    m_dirty = false;
    m_status = "Opened " + file.filename().string();
    return true;
}

bool MixerEditor::SaveFile(std::string* error) {
    if (m_path.empty()) {
        if (error) *error = "Mixer has no path";
        return false;
    }
    if (!Audio::SaveMixerToFile(m_mixer, m_path)) {
        if (error) *error = "Could not write " + m_path.string();
        if (m_services.log) m_services.log("Error", "Could not save mixer '" + m_path.string() + "'");
        return false;
    }
    m_dirty = false;
    m_status = "Saved " + m_path.filename().string();
    if (m_services.log) m_services.log("Info", "Saved mixer '" + m_path.string() + "'");
    return true;
}

std::string MixerEditor::Title() const {
    std::string name = m_path.empty() ? "Audio Mixer" : m_path.stem().string();
    return m_dirty ? name + " *" : name;
}

void MixerEditor::MarkDirty() {
    m_dirty = true;
    if (m_services.applyLive) m_services.applyLive(m_mixer);
}

// ---------------------------------------------------------------------------

void MixerEditor::Draw(Slate::Context& ui, const Rect& area) {
    const Slate::Theme& th = ui.theme();

    // Console backdrop: a deep vertical gradient, a touch warmer at the top.
    ui.GradientRect(area, Slate::Lighten(th.surface0, 0.02f), Slate::Darken(th.surface0, 0.35f));

    const Rect bar{area.x, area.y, area.w, kToolbarH};
    DrawToolbar(ui, bar);

    // Content area below the toolbar. When a strip's FX chain is open, dock a
    // rack panel on the right and shrink the strip rack to fit beside it.
    const Rect content{area.x, area.y + kToolbarH, area.w, area.h - kToolbarH};
    const bool fxOpen = !m_selectedStrip.empty() &&
                        (m_selectedStrip == Audio::kMasterBusName ||
                         m_mixer.graph.Find(m_selectedStrip) != nullptr);
    const f32 fxW = fxOpen ? std::min(380.0f, std::max(320.0f, content.w * 0.34f)) : 0.0f;
    const Rect rack{content.x, content.y, content.w - fxW, content.h};
    // Recessed rack well with an inner top shadow for depth.
    ui.Panel(rack, Slate::Darken(th.surface0, 0.18f));
    ui.GradientRect({rack.x, rack.y, rack.w, 16.0f}, Color::RGBA(0, 0, 0, 90),
                    Color::RGBA(0, 0, 0, 0));

    // Faint brand watermark bottom-right ("LUMA MIXER").
    if (m_services.watermarkFont) {
        const Color faint = th.text.WithAlpha(14);
        ui.drawList().AddText(*m_services.watermarkFont,
                              {area.x + area.w - 158.0f, area.y + area.h - 30.0f},
                              "LUMA MIXER", faint);
    }

    // The ordered strip list: Master first, then every bus in document order.
    std::vector<std::string> strips;
    strips.emplace_back(Audio::kMasterBusName);
    for (const auto& b : m_mixer.graph.Buses()) strips.push_back(b.name);

    const f32 contentW =
        kRackPad * 2.0f + static_cast<f32>(strips.size() + 1) * (kStripWidth + kStripGap);
    const f32 maxScroll = std::max(0.0f, contentW - rack.w);

    // Horizontal scroll by mouse wheel while hovering the rack.
    if (rack.Contains(ui.mouse()) && ui.scrollDelta() != 0.0f) {
        m_scrollX -= ui.scrollDelta() * 48.0f;
    }
    m_scrollX = Clampf(m_scrollX, 0.0f, maxScroll);

    ui.PushClip(rack);
    f32 x = rack.x + kRackPad - m_scrollX;
    const f32 stripTop = rack.y + kRackPad;
    const f32 stripH = rack.h - kRackPad * 2.0f;
    // Master first; a subtle divider separates it from the bus strips.
    for (usize i = 0; i < strips.size(); ++i) {
        const std::string& name = strips[i];
        const Rect sr{x, stripTop, kStripWidth, stripH};
        if (sr.Right() >= rack.x && sr.x <= rack.Right()) {
            DrawStrip(ui, sr, name, name == Audio::kMasterBusName);
        }
        if (i == 0) {  // divider after Master
            const f32 dx = x + kStripWidth + kStripGap * 0.5f;
            ui.drawList().AddLine({dx, stripTop + 6.0f}, {dx, stripTop + stripH - 6.0f},
                                  th.outline.WithAlpha(90), 1.0f);
        }
        x += kStripWidth + kStripGap;
    }

    // Trailing "+ Add Bus" ghost strip.
    {
        const Rect ghost{x, stripTop, kStripWidth, stripH};
        if (ghost.Right() >= rack.x && ghost.x <= rack.Right()) {
            const bool hovered = ghost.Contains(ui.mouse());
            ui.PanelRoundedBordered(ghost, th.surface1.WithAlpha(hovered ? 70 : 40),
                                    th.outline.WithAlpha(hovered ? 130 : 70), kStripRadius, 1.0f);
            const Rect btn{ghost.x + 16.0f, ghost.y + ghost.h * 0.5f - 20.0f, ghost.w - 32.0f, 40.0f};
            if (ui.Button(Slate::Context::ID("mixer.addbus.ghost"), btn, "+  Add Bus")) {
                std::string created;
                Api::AddBus(m_mixer, "Bus", &created);
                MarkDirty();
                m_status = "Added bus '" + created + "'";
            }
        }
    }
    ui.PopClip();

    // The docked FX rack for the selected strip (drawn after the clip so it is
    // not scrolled with the strips).
    if (fxOpen) {
        const Rect fxRect{rack.Right(), content.y, fxW, content.h};
        DrawFxRack(ui, fxRect);
    }
}

void MixerEditor::DrawToolbar(Slate::Context& ui, const Rect& bar) {
    const Slate::Theme& th = ui.theme();
    ui.GradientRect(bar, Slate::Lighten(th.surface2, 0.02f), Slate::Darken(th.surface2, 0.16f));
    ui.HeaderSeparator(bar);

    // Accent pip + title.
    const f32 cy = bar.y + bar.h * 0.5f;
    ui.drawList().AddCircleFilled({bar.x + 18.0f, cy}, 4.0f, th.accent, 20);
    ui.Heading({bar.x + 32.0f, bar.y, 240.0f, bar.h}, "AUDIO MIXER", th.text, Align::Left);

    // Right-aligned action buttons.
    f32 rx = bar.Right() - 14.0f;
    const f32 bw = 94.0f, bh = 30.0f;
    const f32 by = bar.y + (bar.h - bh) * 0.5f;

    rx -= bw;
    if (ui.Button(Slate::Context::ID("mixer.tb.addbus"), {rx, by, bw, bh}, "+ Bus")) {
        std::string created;
        Api::AddBus(m_mixer, "Bus", &created);
        MarkDirty();
        m_status = "Added bus '" + created + "'";
    }
    rx -= bw + 8.0f;
    if (ui.PrimaryButton(Slate::Context::ID("mixer.tb.save"), {rx, by, bw, bh}, "Save")) {
        SaveFile();
    }

    // Status text fills the middle gap.
    if (!m_status.empty()) {
        const Rect statusRect{bar.x + 230.0f, bar.y, rx - (bar.x + 240.0f), bar.h};
        if (statusRect.w > 40.0f) ui.LabelIn(statusRect, m_status, th.textDim, Align::Left);
    }
}

// ---------------------------------------------------------------------------

void MixerEditor::DrawStrip(Slate::Context& ui, const Rect& rect, const std::string& busName,
                            bool isMaster) {
    const Slate::Theme& th = ui.theme();
    Audio::AudioBusDef* bus = isMaster ? nullptr : m_mixer.graph.Find(busName);
    if (!isMaster && !bus) return;  // vanished mid-frame

    Color stripCol = isMaster ? th.accent : ParseColor(bus->color, StripColor(busName));

    // Drop shadow + strip body. The master strip reads a touch brighter and
    // carries a faint tint of the accent so it stands apart.
    ui.drawList().AddRectShadow(rect, kStripRadius, 0.45f, 10.0f);
    const Color body = isMaster ? Slate::Lighten(th.surface2, 0.05f) : th.surface1;
    ui.PanelRoundedBordered(rect, body, th.outline.WithAlpha(130), kStripRadius, 1.0f);
    // Colour wash at the very top, fading into the body (channel identity).
    ui.GradientRect({rect.x + 1.0f, rect.y + 1.0f, rect.w - 2.0f, 40.0f},
                    stripCol.WithAlpha(46), stripCol.WithAlpha(0));

    const f32 innerW = rect.w - kPad * 2.0f;
    f32 y = rect.y + kPad;

    // --- Colour bar + name header ------------------------------------------
    const Rect colourBar{rect.x + kPad, y, innerW, 4.0f};
    ui.PanelRounded(colourBar, stripCol, 2.0f);
    y += 10.0f;

    const Rect nameRect{rect.x + kPad, y, innerW, 24.0f};
    if (!isMaster && m_renaming == busName) {
        Slate::TextFieldOptions opt;
        opt.selectAllOnFocus = true;
        Slate::TextResult r = ui.EditableText(Slate::Context::ID("mixer.rename." + busName),
                                              nameRect, m_renameBuffer, opt);
        if (r.commit == Slate::TextCommit::OnEnter || r.commit == Slate::TextCommit::OnFocusLost) {
            if (!m_renameBuffer.empty() && m_renameBuffer != busName) {
                Api::Result res = Api::RenameBus(m_mixer, busName, m_renameBuffer);
                m_status = res.ok ? "Renamed to '" + m_renameBuffer + "'" : res.message;
                if (res.ok) {
                    if (m_selectedStrip == busName) m_selectedStrip = m_renameBuffer;
                    MarkDirty();
                }
            }
            m_renaming.clear();
        } else if (r.commit == Slate::TextCommit::OnCleared) {
            m_renaming.clear();
        }
    } else {
        // Name plate: a recessed pill, centered bold text; click a bus to rename.
        const bool hovered = nameRect.Contains(ui.mouse());
        ui.PanelRounded(nameRect, Slate::Darken(body, 0.18f), 5.0f);
        if (hovered && !isMaster)
            ui.PanelRoundedBordered(nameRect, Color::RGBA(0, 0, 0, 0),
                                    stripCol.WithAlpha(150), 5.0f, 1.0f);
        const std::string label = isMaster ? "MASTER" : busName;
        ui.Heading(nameRect, label, isMaster ? th.text : th.text, Align::Center);
        if (!isMaster && hovered && ui.mouseReleased(0)) {
            m_renaming = busName;
            m_renameBuffer = busName;
        }
    }
    y += 28.0f;

    // --- Route (output) dropdown -------------------------------------------
    const Rect routeRect{rect.x + kPad, y, innerW, 22.0f};
    if (isMaster) {
        ui.PanelRounded(routeRect, th.recessed, 4.0f);
        ui.LabelIn(routeRect.Inset(8.0f, 0.0f), "MAIN OUTPUT", th.textDim, Align::Center);
    } else {
        std::vector<std::string> options;
        options.emplace_back(Audio::kMasterBusName);
        int current = 0;
        for (const auto& b : m_mixer.graph.Buses()) {
            if (b.name == busName) continue;
            options.push_back(b.name);
        }
        const std::string parent = bus->parent.empty() ? std::string(Audio::kMasterBusName) : bus->parent;
        for (int i = 0; i < static_cast<int>(options.size()); ++i)
            if (options[i] == parent) current = i;
        const int picked = ui.Dropdown(Slate::Context::ID("mixer.route." + busName), routeRect,
                                       options, current);
        if (picked != current && picked >= 0 && picked < static_cast<int>(options.size())) {
            Api::Result res = Api::RouteBus(m_mixer, busName, options[picked]);
            m_status = res.ok ? busName + " -> " + options[picked] : res.message;
            if (res.ok) MarkDirty();
        }
    }
    y += 28.0f;

    // --- FX chain button (opens the docked rack) ---------------------------
    {
        const usize fxCount = Api::EffectCount(m_mixer, busName);
        const bool selected = m_selectedStrip == busName;
        const Rect fxRect{rect.x + kPad, y, innerW, 22.0f};
        const bool hovered = fxRect.Contains(ui.mouse());
        Color fill = selected ? th.accent : th.surface3;
        if (hovered) fill = Slate::Lighten(fill, 0.1f);
        if (selected) ui.drawList().AddRectShadow(fxRect, 4.0f, 0.45f, 5.0f);
        ui.PanelRoundedBordered(fxRect, fill,
                                selected ? Slate::Lighten(th.accent, 0.2f) : th.outline.WithAlpha(120),
                                4.0f, 1.0f);
        // Insert-chain glyph (three stacked bars) + label.
        const Color gl = selected ? th.accentText : th.textDim;
        const f32 gx = fxRect.x + 10.0f, gcy = fxRect.y + fxRect.h * 0.5f;
        for (int i = -1; i <= 1; ++i)
            ui.drawList().AddLine({gx, gcy + i * 4.0f}, {gx + 10.0f, gcy + i * 4.0f}, gl, 1.5f);
        std::string label = "FX";
        if (fxCount > 0) label += "  " + std::to_string(fxCount);
        ui.LabelIn({fxRect.x + 14.0f, fxRect.y, fxRect.w - 16.0f, fxRect.h}, label, gl, Align::Center);
        if (hovered && ui.mouseReleased(0)) {
            m_selectedStrip = selected ? std::string() : busName;  // toggle
            m_fxScrollY = 0.0f;
            m_expandedEffect = -1;
        }
    }
    y += 26.0f;

    // --- Pan control (buses only) ------------------------------------------
    if (!isMaster) {
        const Rect panRow{rect.x + kPad, y, innerW, 22.0f};
        DrawPan(ui, panRow, busName, bus->pan);
        y += 26.0f;
    } else {
        y += 6.0f;
    }

    // --- Fader | scale | meter block ---------------------------------------
    const f32 bottomBlockH = isMaster ? 54.0f : 76.0f;  // db + M/S (+ remove)
    const f32 blockTop = y;
    const f32 blockBottom = rect.Bottom() - kPad - bottomBlockH;
    const f32 blockH = std::max(80.0f, blockBottom - blockTop);

    const f32 faderColW = 30.0f;
    const f32 meterW = 20.0f;
    const f32 scaleW = innerW - faderColW - meterW - 6.0f;

    const Rect faderTrack{rect.x + kPad + 5.0f, blockTop, 20.0f, blockH};
    const Rect scaleCol{rect.x + kPad + faderColW, blockTop, scaleW, blockH};
    const Rect meterCol{rect.x + rect.w - kPad - meterW, blockTop, meterW, blockH};

    DrawScale(ui, scaleCol);

    f32& gainDb = isMaster ? m_mixer.masterGainDb : bus->gainDb;
    if (Fader(ui, Slate::Context::ID("mixer.fader." + busName), faderTrack, gainDb)) {
        gainDb = Audio::ClampFaderDb(gainDb);
        MarkDirty();
    }
    Meter(ui, meterCol, busName);

    y = blockBottom + 6.0f;

    // --- dB readout (LCD-style) --------------------------------------------
    const Rect dbRect{rect.x + kPad, y, innerW, 22.0f};
    ui.PanelRounded(dbRect, Slate::Darken(th.surface0, 0.35f), 4.0f);
    Slate::SpinBoxOptions dbOpt;
    dbOpt.min = static_cast<f64>(Audio::kSilenceDb);
    dbOpt.max = static_cast<f64>(Audio::kMaxFaderDb);
    dbOpt.delta = 0.1;
    dbOpt.speed = 0.15;
    dbOpt.suffix = " dB";
    f32 dbVal = gainDb;
    if (ui.SpinBox(Slate::Context::ID("mixer.db." + busName), dbRect, dbVal, dbOpt).changed) {
        gainDb = Audio::ClampFaderDb(dbVal);
        MarkDirty();
    }
    y += 26.0f;

    // --- Mute / Solo (LED latch buttons) -----------------------------------
    const f32 half = (innerW - 6.0f) * 0.5f;
    const Rect muteRect{rect.x + kPad, y, half, 24.0f};
    const Rect soloRect{rect.x + kPad + half + 6.0f, y, half, 24.0f};

    bool mute = isMaster ? m_mixer.masterMute : bus->mute;
    bool solo = isMaster ? m_mixer.masterSolo : bus->solo;

    if (LatchButton(ui, muteRect, "M", mute, th.warning)) {
        Api::SetBusMute(m_mixer, busName, !mute);
        MarkDirty();
    }
    if (LatchButton(ui, soloRect, "S", solo, th.accent)) {
        Api::SetBusSolo(m_mixer, busName, !solo);
        MarkDirty();
    }
    y += 28.0f;

    // --- Remove (buses only) -----------------------------------------------
    if (!isMaster) {
        const Rect rmRect{rect.x + kPad, y, innerW, 18.0f};
        const bool hovered = rmRect.Contains(ui.mouse());
        ui.PanelRounded(rmRect, hovered ? th.error.WithAlpha(40) : Color::RGBA(0, 0, 0, 0), 4.0f);
        ui.LabelIn(rmRect, "Remove", hovered ? th.error : th.textDim, Align::Center);
        if (hovered && ui.mouseReleased(0)) {
            Api::Result res = Api::RemoveBus(m_mixer, busName);
            if (res.ok) {
                m_status = "Removed bus '" + busName + "'";
                m_peakHold.erase(busName);
                m_clipHold.erase(busName);
                if (m_selectedStrip == busName) m_selectedStrip.clear();
                MarkDirty();
            } else {
                m_status = res.message;
            }
        }
    }
}

// ---------------------------------------------------------------------------

void MixerEditor::DrawPan(Slate::Context& ui, const Rect& row, const std::string& busName, f32 pan) {
    const Slate::Theme& th = ui.theme();
    ui.LabelIn({row.x, row.y, 24.0f, row.h}, "PAN", th.textDim, Align::Left);
    const Rect track{row.x + 26.0f, row.y + row.h * 0.5f - 3.0f, row.w - 26.0f - 30.0f, 6.0f};
    ui.PanelRounded(track, Slate::Darken(th.surface0, 0.3f), 3.0f);

    const f32 cx = track.x + track.w * 0.5f;
    // Centre detent tick.
    ui.drawList().AddLine({cx, track.y - 2.0f}, {cx, track.Bottom() + 2.0f},
                          th.textDim.WithAlpha(120), 1.0f);

    const u64 id = Slate::Context::ID("mixer.pan." + busName);
    const Rect hit = track.Inset(-4.0f, -8.0f);
    if (ui.mousePressed(0) && hit.Contains(ui.mouse())) m_activeFader = id;
    if (ui.mousePressed(1) && hit.Contains(ui.mouse())) {  // right-click → centre
        Api::SetBusPan(m_mixer, busName, 0.0f);
        MarkDirty();
        pan = 0.0f;
    }
    if (m_activeFader == id) {
        if (ui.isMouseDown(0)) {
            f32 nx = Clampf((ui.mouse().x - track.x) / track.w, 0.0f, 1.0f);
            f32 np = nx * 2.0f - 1.0f;
            if (std::fabs(np) < 0.05f) np = 0.0f;  // snap to centre
            Api::SetBusPan(m_mixer, busName, np);
            MarkDirty();
            pan = np;
        }
        if (ui.mouseReleased(0)) m_activeFader = 0;
    }

    // Fill from centre to the handle; handle knob on top.
    const f32 hx = track.x + (pan + 1.0f) * 0.5f * track.w;
    const Rect fill{std::min(cx, hx), track.y, std::fabs(hx - cx), track.h};
    ui.PanelRounded(fill, th.accent.WithAlpha(200), 3.0f);
    const bool hot = m_activeFader == id || hit.Contains(ui.mouse());
    ui.drawList().AddCircleFilled({hx, track.y + track.h * 0.5f}, hot ? 6.0f : 5.0f,
                                  Slate::Lighten(th.surface4, hot ? 0.15f : 0.0f), 18);
    ui.drawList().AddCircleFilled({hx, track.y + track.h * 0.5f}, 2.0f, th.accent, 14);

    // Value readout (L/C/R).
    char buf[16];
    if (std::fabs(pan) < 0.005f) std::snprintf(buf, sizeof(buf), "C");
    else std::snprintf(buf, sizeof(buf), "%c%d", pan < 0 ? 'L' : 'R',
                       static_cast<int>(std::lround(std::fabs(pan) * 100.0f)));
    ui.LabelIn({track.Right() + 4.0f, row.y, 26.0f, row.h}, buf, th.textDim, Align::Right);
}

bool MixerEditor::LatchButton(Slate::Context& ui, const Rect& r, const char* label, bool active,
                              Color onCol) {
    const Slate::Theme& th = ui.theme();
    const bool hovered = r.Contains(ui.mouse());
    Color fill = active ? onCol : th.surface3;
    if (active) ui.drawList().AddRectShadow(r, 4.0f, 0.5f, 5.0f);  // soft glow when lit
    if (hovered) fill = Slate::Lighten(fill, 0.1f);
    ui.PanelRoundedBordered(r, fill, active ? Slate::Lighten(onCol, 0.2f) : th.outline.WithAlpha(120),
                            4.0f, 1.0f);
    // LED dot.
    const f32 cyr = r.y + r.h * 0.5f;
    ui.drawList().AddCircleFilled({r.x + 9.0f, cyr}, 2.5f,
                                  active ? th.accentText : th.textDim.WithAlpha(120), 12);
    ui.LabelIn({r.x + 14.0f, r.y, r.w - 16.0f, r.h}, label, active ? th.accentText : th.textDim,
               Align::Center);
    return hovered && ui.mouseReleased(0);
}

// ---------------------------------------------------------------------------

void MixerEditor::DrawScale(Slate::Context& ui, const Rect& col) {
    const Slate::Theme& th = ui.theme();
    const Slate::Font& font = ui.smallFont();
    const f32 lh = font.LineHeight();

    // Tick marks; a subset carries labels to avoid crowding.
    struct Tick { f32 db; bool label; };
    static const std::array<Tick, 9> ticks = {{
        {12, true}, {6, false}, {0, true}, {-6, true}, {-12, true},
        {-24, true}, {-36, false}, {-48, true}, {-60, true},
    }};
    for (const Tick& t : ticks) {
        const f32 ty = col.Bottom() - DbToT(t.db) * col.h;
        const bool zero = std::fabs(t.db) < 0.01f;
        const Color line = zero ? th.text.WithAlpha(150) : th.textDim.WithAlpha(90);
        ui.drawList().AddLine({col.x, ty}, {col.x + (t.label ? 6.0f : 3.0f), ty}, line,
                              zero ? 1.3f : 1.0f);
        if (t.label) {
            char buf[8];
            if (t.db <= Audio::kMinFaderDb + 0.1f) std::snprintf(buf, sizeof(buf), "-inf");
            else std::snprintf(buf, sizeof(buf), "%d", static_cast<int>(t.db));
            const Color tx = zero ? th.text.WithAlpha(190) : th.textDim.WithAlpha(150);
            ui.drawList().AddText(font, {col.x + 9.0f, ty - lh * 0.5f}, buf, tx);
        }
    }
}

bool MixerEditor::Fader(Slate::Context& ui, u64 id, const Rect& track, f32& gainDb) {
    const Slate::Theme& th = ui.theme();
    const f32 lo = Audio::kMinFaderDb;
    const f32 hi = Audio::kMaxFaderDb;

    // Groove (recessed, inner shadow feel).
    const Rect groove{track.x + track.w * 0.5f - 3.5f, track.y, 7.0f, track.h};
    ui.PanelRounded(groove, Slate::Darken(th.surface0, 0.4f), 3.5f);
    ui.drawList().AddRectOutlineRounded(groove, Color::RGBA(0, 0, 0, 120), 1.0f, 3.5f);

    bool changed = false;

    // Interaction: press within a padded band begins a drag; drag maps y → dB.
    const Rect hit = track.Inset(-8.0f, -6.0f);
    if (ui.mousePressed(0) && hit.Contains(ui.mouse())) m_activeFader = id;
    if (ui.mousePressed(1) && hit.Contains(ui.mouse())) {  // right-click resets to unity
        gainDb = 0.0f;
        changed = true;
    }
    if (m_activeFader == id) {
        if (ui.isMouseDown(0)) {
            const f32 t = Clampf((track.Bottom() - ui.mouse().y) / track.h, 0.0f, 1.0f);
            const f32 nv = lo + t * (hi - lo);
            if (nv != gainDb) { gainDb = nv; changed = true; }
        }
        if (ui.mouseReleased(0)) m_activeFader = 0;
    }

    const f32 t = DbToT(gainDb);
    const f32 handleY = track.Bottom() - t * track.h;

    // Fill from bottom to the handle (accent gradient).
    const Rect fill{groove.x, handleY, groove.w, track.Bottom() - handleY};
    ui.GradientRect(fill, th.accent, Slate::Darken(th.accent, 0.35f));

    // 0 dB reference line across the track.
    const f32 y0 = track.Bottom() - DbToT(0.0f) * track.h;
    ui.drawList().AddLine({track.x - 3.0f, y0}, {track.Right() + 3.0f, y0},
                          th.text.WithAlpha(90), 1.0f);

    // Fader cap: a wide handle with a grip line, raised look.
    const bool hot = m_activeFader == id || hit.Contains(ui.mouse());
    const Rect handle{track.x - 5.0f, handleY - 8.0f, track.w + 10.0f, 16.0f};
    ui.drawList().AddRectShadow(handle, 3.0f, 0.4f, 5.0f);
    ui.GradientRect(handle, Slate::Lighten(th.surface4, hot ? 0.18f : 0.08f),
                    Slate::Darken(th.surface4, 0.1f));
    ui.drawList().AddRectOutlineRounded(handle, th.outline, 1.0f, 3.0f);
    // Centre grip line + two faint guides.
    ui.drawList().AddLine({handle.x + 3.0f, handle.y + handle.h * 0.5f},
                          {handle.Right() - 3.0f, handle.y + handle.h * 0.5f},
                          th.accent.WithAlpha(hot ? 255 : 200), 1.5f);
    ui.drawList().AddLine({handle.x + 4.0f, handle.y + 4.0f},
                          {handle.Right() - 4.0f, handle.y + 4.0f}, th.textDim.WithAlpha(90), 1.0f);
    ui.drawList().AddLine({handle.x + 4.0f, handle.Bottom() - 4.0f},
                          {handle.Right() - 4.0f, handle.Bottom() - 4.0f},
                          th.textDim.WithAlpha(90), 1.0f);
    return changed;
}

void MixerEditor::Meter(Slate::Context& ui, const Rect& column, const std::string& busName) {
    const Slate::Theme& th = ui.theme();

    // The well spans the full column so its dB positions line up with the fader
    // and the scale ruler; the clip LED is a small overlay at the very top.
    const Rect well = column;
    const Rect led{well.x, well.y, well.w, 8.0f};

    ui.PanelRounded(well, Slate::Darken(th.surface0, 0.5f), 3.0f);
    ui.drawList().AddRectOutlineRounded(well, Color::RGBA(0, 0, 0, 120), 1.0f, 3.0f);

    // Read the live peak (linear). >= 1.0 means it reached 0 dBFS → clip.
    f32 raw = 0.0f;
    if (m_services.meter) {
        const f32 m = m_services.meter(busName);
        if (m > 0.0f) raw = m;
    }
    const bool clipping = raw >= 1.0f;
    const f32 peak = raw > 1.0f ? 1.0f : raw;

    // Time step for decays.
    const f32 now = static_cast<f32>(ui.time());
    f32 dt = now - static_cast<f32>(m_lastTime);
    if (dt < 0.0f || dt > 0.25f) dt = 0.0f;

    // Peak-hold with time-based decay (≈ 0.6 linear units/sec).
    f32& held = m_peakHold[busName];
    if (peak >= held) held = peak;
    else held = std::max(peak, held - 0.6f * dt);

    // Clip latch: lit for ~1.5 s after a clip.
    f32& clipT = m_clipHold[busName];
    if (clipping) clipT = 1.5f;
    else clipT = std::max(0.0f, clipT - dt);

    auto toT = [&](f32 lin) -> f32 { return DbToT(Audio::LinearToDb(lin)); };
    const f32 t = toT(peak);
    const f32 levelY = well.Bottom() - t * well.h;

    // Fixed green→amber→red column, revealed only up to the current level.
    if (t > 0.001f) {
        const Rect fillClip{well.x + 1.0f, levelY, well.w - 2.0f, well.Bottom() - levelY};
        ui.PushClip(fillClip);
        const f32 yAmber = well.Bottom() - DbToT(-6.0f) * well.h;  // green→amber knee
        const f32 yRed = well.Bottom() - DbToT(0.0f) * well.h;     // amber→red knee
        // green (bottom) → amber (at -6 dB)
        ui.GradientRect({well.x + 1.0f, yAmber, well.w - 2.0f, well.Bottom() - yAmber},
                        kMeterAmber, kMeterGreen);
        // amber (-6) → red (0 dB)
        ui.GradientRect({well.x + 1.0f, yRed, well.w - 2.0f, yAmber - yRed}, kMeterRed, kMeterAmber);
        // solid red above 0 dB (headroom)
        ui.Panel({well.x + 1.0f, well.y, well.w - 2.0f, yRed - well.y}, kMeterRed);
        ui.PopClip();

        // Faint LED segment lines across the whole well for texture.
        for (f32 sy = well.Bottom() - 4.0f; sy > well.y; sy -= 4.0f)
            ui.drawList().AddLine({well.x + 1.0f, sy}, {well.Right() - 1.0f, sy},
                                  Color::RGBA(0, 0, 0, 70), 1.0f);
    }

    // Peak-hold tick.
    if (held > 0.001f) {
        const f32 hy = well.Bottom() - toT(held) * well.h;
        ui.drawList().AddLine({well.x + 1.0f, hy}, {well.Right() - 1.0f, hy},
                              Color::RGB(255, 255, 255), 2.0f);
    }

    // Clip LED.
    const bool lit = clipT > 0.0f;
    if (lit) ui.drawList().AddRectShadow(led, 3.0f, 0.6f * Clampf(clipT / 1.5f, 0.2f, 1.0f), 5.0f);
    ui.PanelRounded(led,
                    lit ? Slate::Mix(Slate::Darken(kMeterRed, 0.3f), kMeterRed,
                                     Clampf(clipT / 1.5f, 0.0f, 1.0f))
                        : Slate::Darken(th.surface0, 0.4f),
                    3.0f);

    m_lastTime = now;
}

// ---------------------------------------------------------------------------

void MixerEditor::DrawFxRack(Slate::Context& ui, const Rect& area) {
    const Slate::Theme& th = ui.theme();
    const std::string bus = m_selectedStrip;

    // Panel body + left divider, matching the console aesthetic.
    ui.GradientRect(area, Slate::Lighten(th.surface2, 0.02f), Slate::Darken(th.surface2, 0.1f));
    ui.drawList().AddLine({area.x, area.y}, {area.x, area.Bottom()}, th.outline.WithAlpha(160), 1.0f);

    const f32 pad = 14.0f;

    // Header: "<Bus> — FX" and a close button.
    const Rect header{area.x, area.y, area.w, 42.0f};
    ui.GradientRect(header, Slate::Lighten(th.surface3, 0.02f), Slate::Darken(th.surface3, 0.1f));
    ui.HeaderSeparator(header);
    ui.drawList().AddCircleFilled({header.x + pad + 2.0f, header.y + header.h * 0.5f}, 4.0f, th.accent, 20);
    const std::string title = (bus == Audio::kMasterBusName ? std::string("MASTER") : bus) + " — FX CHAIN";
    ui.Heading({header.x + pad + 14.0f, header.y, area.w - 80.0f, header.h}, title, th.text, Align::Left);
    const Rect closeRect{header.Right() - pad - 24.0f, header.y + 9.0f, 24.0f, 24.0f};
    if (ui.Button(Slate::Context::ID("mixer.fx.close"), closeRect, "X")) {
        m_selectedStrip.clear();
        return;
    }

    const Rect body{area.x, header.Bottom(), area.w, area.h - header.h};

    // Add Effect: a dropdown whose first row is the prompt; picking a type
    // appends it with default parameters and expands it.
    const Rect addRect{body.x + pad, body.y + 12.0f, body.w - pad * 2.0f, 28.0f};
    std::vector<std::string> typeKeys = Api::ListEffectTypes();
    std::vector<std::string> addOptions;
    addOptions.reserve(typeKeys.size() + 1);
    addOptions.emplace_back("+ Add Effect");
    for (const std::string& k : typeKeys) addOptions.push_back(Api::EffectTypeLabel(k));
    const int picked = ui.Dropdown(Slate::Context::ID("mixer.fx.add"), addRect, addOptions, 0);
    if (picked > 0 && picked <= static_cast<int>(typeKeys.size())) {
        usize idx = 0;
        Api::Result res = Api::AddEffect(m_mixer, bus, typeKeys[picked - 1], &idx);
        if (res.ok) {
            m_expandedEffect = static_cast<i32>(idx);
            m_status = "Added " + Api::EffectTypeLabel(typeKeys[picked - 1]) + " to " + bus;
            MarkDirty();
        } else {
            m_status = res.message;
        }
    }

    // Scrollable list of effect cards.
    const Rect list{body.x, addRect.Bottom() + 10.0f, body.w,
                    body.Bottom() - (addRect.Bottom() + 10.0f)};
    if (list.Contains(ui.mouse()) && ui.scrollDelta() != 0.0f) m_fxScrollY -= ui.scrollDelta() * 42.0f;

    ui.PushClip(list);
    const usize count = Api::EffectCount(m_mixer, bus);
    if (count == 0) {
        ui.LabelIn({list.x + pad, list.y + 10.0f, list.w - pad * 2.0f, 24.0f},
                   "No effects yet — add one above.", th.textDim, Align::Left);
    }
    f32 y = list.y - m_fxScrollY;
    for (usize i = 0; i < count; ++i) DrawEffectCard(ui, list, y, bus, i);
    const f32 totalH = (y + m_fxScrollY) - list.y;
    const f32 maxScroll = std::max(0.0f, totalH - list.h);
    m_fxScrollY = Clampf(m_fxScrollY, 0.0f, maxScroll);
    ui.PopClip();
}

void MixerEditor::DrawEffectCard(Slate::Context& ui, const Rect& panel, f32& y,
                                 const std::string& bus, usize index) {
    const Slate::Theme& th = ui.theme();
    const std::vector<Audio::AudioEffectDef>* chain = ChainOf(m_mixer, bus);
    if (!chain || index >= chain->size()) { y += 36.0f; return; }
    const Audio::AudioEffectDef& fx = (*chain)[index];
    const auto& descs = Audio::AudioEffectParams(fx.type);
    const bool hasWetDry = Audio::AudioEffectHasWetDry(fx.type);
    const bool expanded = m_expandedEffect == static_cast<i32>(index);

    const f32 pad = 10.0f;
    const f32 headH = 32.0f;
    const f32 rowH = 24.0f;
    const f32 bodyH = expanded
                          ? static_cast<f32>(descs.size()) * rowH + (hasWetDry ? rowH : 0.0f) + 10.0f
                          : 0.0f;
    const f32 cardH = headH + bodyH;
    const Rect card{panel.x + pad, y, panel.w - pad * 2.0f, cardH};

    const std::string sfx = std::to_string(index);  // unique control-id suffix
    ui.drawList().AddRectShadow(card, 6.0f, 0.3f, 6.0f);
    ui.PanelRoundedBordered(card, fx.bypass ? Slate::Darken(th.surface1, 0.12f) : th.surface1,
                            th.outline.WithAlpha(130), 6.0f, 1.0f);
    // A slim accent spine on the left edge marks an active (non-bypassed) effect.
    if (!fx.bypass)
        ui.PanelRounded({card.x + 1.0f, card.y + 4.0f, 3.0f, headH - 8.0f}, th.accent, 1.5f);

    // --- Header row: name (expand), bypass, move up/down, remove ------------
    f32 rx = card.Right() - 7.0f;
    const f32 btn = 22.0f, by = card.y + (headH - btn) * 0.5f;
    auto iconBtn = [&](const char* label, bool enabled, Color onCol, bool active) -> bool {
        rx -= btn;
        const Rect r{rx, by, btn, btn};
        const bool hov = enabled && r.Contains(ui.mouse());
        Color fill = active ? onCol : th.surface3;
        if (hov) fill = Slate::Lighten(fill, 0.1f);
        ui.PanelRounded(r, enabled ? fill : Slate::Darken(th.surface3, 0.2f), 3.0f);
        ui.LabelIn(r, label, active ? th.accentText : (enabled ? th.text : th.textDim),
                   Align::Center);
        rx -= 4.0f;
        return enabled && hov && ui.mouseReleased(0);
    };

    if (iconBtn("X", true, th.error, false)) {
        Api::RemoveEffect(m_mixer, bus, index);
        if (m_expandedEffect == static_cast<i32>(index)) m_expandedEffect = -1;
        m_status = "Removed effect";
        MarkDirty();
        y += cardH + 8.0f;
        return;
    }
    if (iconBtn("v", index + 1 < chain->size(), th.accent, false)) {
        Api::MoveEffect(m_mixer, bus, index, index + 1);
        MarkDirty();
    }
    if (iconBtn("^", index > 0, th.accent, false)) {
        Api::MoveEffect(m_mixer, bus, index, index - 1);
        MarkDirty();
    }
    if (iconBtn("B", true, th.warning, fx.bypass)) {
        Api::SetEffectBypass(m_mixer, bus, index, !fx.bypass);
        m_status = fx.bypass ? "Effect enabled" : "Effect bypassed";
        MarkDirty();
    }

    // Name fills the remaining space on the left; clicking it expands/collapses.
    const Rect nameRect{card.x + 10.0f, card.y, rx - card.x - 14.0f, headH};
    const bool nameHov = nameRect.Contains(ui.mouse());
    const Color nameCol = fx.bypass ? th.textDim : th.text;
    ui.LabelIn(nameRect, (expanded ? "- " : "+ ") + fx.name, nameHov ? th.accent : nameCol,
               Align::Left);
    if (nameHov && ui.mouseReleased(0))
        m_expandedEffect = expanded ? -1 : static_cast<i32>(index);

    // --- Parameter rows (expanded) -----------------------------------------
    if (expanded) {
        f32 py = card.y + headH;
        const f32 labelW = card.w * 0.34f;
        const f32 ctlX = card.x + labelW + 6.0f;
        const f32 ctlW = card.Right() - ctlX - 8.0f;

        for (usize p = 0; p < descs.size(); ++p) {
            const Audio::AudioParamDesc& d = descs[p];
            const f32 cur = fx.Param(p);
            const Rect labelRect{card.x + 10.0f, py, labelW - 10.0f, rowH};
            ui.LabelIn(labelRect, d.label, th.textDim, Align::Left);

            if (d.kind == Audio::AudioParamKind::Choice && d.choices) {
                std::vector<std::string> opts;
                for (u32 c = 0; c < d.choiceCount; ++c) opts.emplace_back(d.choices[c]);
                const int curIdx = static_cast<int>(
                    Clampf(static_cast<f32>(std::lround(cur)), 0.0f,
                           static_cast<f32>(d.choiceCount - 1)));
                const Rect r{ctlX, py + 2.0f, ctlW, rowH - 4.0f};
                const int pick = ui.Dropdown(
                    Slate::Context::ID("mixer.fx.p." + sfx + "." + d.key), r, opts, curIdx);
                if (pick != curIdx) {
                    Api::SetEffectParam(m_mixer, bus, index, d.key, static_cast<f32>(pick));
                    MarkDirty();
                }
            } else if (d.kind == Audio::AudioParamKind::Bool) {
                bool on = cur > 0.5f;
                const Rect r{ctlX, py + 2.0f, 44.0f, rowH - 4.0f};
                if (ui.Toggle(Slate::Context::ID("mixer.fx.p." + sfx + "." + d.key), r, on)) {
                    Api::SetEffectParam(m_mixer, bus, index, d.key, on ? 1.0f : 0.0f);
                    MarkDirty();
                }
            } else {
                // Float: a normalized slider (log-aware) plus a value readout.
                f32 norm = ParamToNorm(d, cur);
                const Rect sr{ctlX, py + 7.0f, ctlW * 0.6f, 10.0f};
                if (ui.Slider(Slate::Context::ID("mixer.fx.p." + sfx + "." + d.key), sr, norm,
                              0.0f, 1.0f)) {
                    Api::SetEffectParam(m_mixer, bus, index, d.key, NormToParam(d, norm));
                    MarkDirty();
                }
                const Rect valRect{sr.Right() + 6.0f, py, card.Right() - (sr.Right() + 6.0f) - 8.0f,
                                   rowH};
                ui.LabelIn(valRect, FormatParam(d, cur), th.text, Align::Right);
            }
            py += rowH;
        }

        if (hasWetDry) {
            const Rect labelRect{card.x + 10.0f, py, labelW - 10.0f, rowH};
            ui.LabelIn(labelRect, "Mix", th.textDim, Align::Left);
            f32 mix = fx.mix;
            const Rect sr{ctlX, py + 7.0f, ctlW * 0.6f, 10.0f};
            if (ui.Slider(Slate::Context::ID("mixer.fx.mix." + sfx), sr, mix, 0.0f, 1.0f)) {
                Api::SetEffectMix(m_mixer, bus, index, mix);
                MarkDirty();
            }
            char buf[16];
            std::snprintf(buf, sizeof(buf), "%d%%", static_cast<int>(std::lround(fx.mix * 100.0f)));
            const Rect valRect{sr.Right() + 6.0f, py, card.Right() - (sr.Right() + 6.0f) - 8.0f,
                               rowH};
            ui.LabelIn(valRect, buf, th.text, Align::Right);
        }
    }

    y += cardH + 8.0f;
}

}  // namespace Luma
