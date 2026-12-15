#include "Luma/MixerEditor/MixerEditor.h"

#include <algorithm>
#include <cmath>

#include "Luma/Audio/AudioApi.h"
#include "Luma/Slate/Theme.h"

namespace Luma {

using Slate::Align;
using Slate::Color;
using Slate::Rect;
using Slate::Vec2;
namespace Api = Audio::Api;

namespace {

constexpr f32 kStripWidth = 136.0f;
constexpr f32 kStripGap = 10.0f;
constexpr f32 kToolbarH = 46.0f;
constexpr f32 kRackPad = 14.0f;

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
    return Slate::HSVToRGB(hue, 0.45f, 0.85f);
}

f32 Clampf(f32 v, f32 lo, f32 hi) { return v < lo ? lo : (v > hi ? hi : v); }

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

    // Console backdrop: a dark vertical gradient, a touch warmer at the top.
    ui.GradientRect(area, Slate::Lighten(th.surface0, 0.015f), Slate::Darken(th.surface0, 0.25f));

    // Faint brand watermark bottom-right ("LUMA MIXER"), matching sister editors.
    if (m_services.watermarkFont) {
        const Color faint = th.text.WithAlpha(16);
        ui.Label({area.x + area.w - 150.0f, area.y + area.h - 26.0f}, "LUMA MIXER", faint);
    }

    const Rect bar{area.x, area.y, area.w, kToolbarH};
    DrawToolbar(ui, bar);

    const Rect rack{area.x, area.y + kToolbarH, area.w, area.h - kToolbarH};
    ui.Panel(rack, Slate::Darken(th.surface0, 0.12f));

    // The ordered strip list: Master first, then every bus in document order.
    std::vector<std::string> strips;
    strips.emplace_back(Audio::kMasterBusName);
    for (const auto& b : m_mixer.graph.Buses()) strips.push_back(b.name);

    const f32 contentW = kRackPad * 2.0f + static_cast<f32>(strips.size() + 1) * (kStripWidth + kStripGap);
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
    for (const std::string& name : strips) {
        const Rect sr{x, stripTop, kStripWidth, stripH};
        if (sr.Right() >= rack.x && sr.x <= rack.Right()) {
            DrawStrip(ui, sr, name, name == Audio::kMasterBusName);
        }
        x += kStripWidth + kStripGap;
    }

    // Trailing "+ Add Bus" ghost strip.
    {
        const Rect ghost{x, stripTop, kStripWidth, stripH};
        if (ghost.Right() >= rack.x && ghost.x <= rack.Right()) {
            ui.PanelRoundedBordered(ghost, th.surface1.WithAlpha(60),
                                    th.outline.WithAlpha(90), 8.0f, 1.0f);
            const Rect btn{ghost.x + 12.0f, ghost.y + ghost.h * 0.5f - 18.0f, ghost.w - 24.0f, 36.0f};
            if (ui.Button(Slate::Context::ID("mixer.addbus.ghost"), btn, "+ Add Bus")) {
                std::string created;
                Api::AddBus(m_mixer, "Bus", &created);
                MarkDirty();
                m_status = "Added bus '" + created + "'";
            }
        }
    }
    ui.PopClip();
}

void MixerEditor::DrawToolbar(Slate::Context& ui, const Rect& bar) {
    const Slate::Theme& th = ui.theme();
    ui.GradientRect(bar, th.surface2, Slate::Darken(th.surface2, 0.12f));
    ui.HeaderSeparator(bar);

    ui.Heading({bar.x + 16.0f, bar.y, 240.0f, bar.h}, "AUDIO MIXER", th.text, Align::Left);

    // Right-aligned action buttons.
    f32 rx = bar.Right() - 12.0f;
    const f32 bw = 92.0f, bh = 28.0f;
    const f32 by = bar.y + (bar.h - bh) * 0.5f;

    rx -= bw;
    if (ui.Button(Slate::Context::ID("mixer.tb.addbus"), {rx, by, bw, bh}, "Add Bus")) {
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
        const Rect statusRect{bar.x + 270.0f, bar.y, rx - (bar.x + 280.0f), bar.h};
        if (statusRect.w > 40.0f) ui.LabelIn(statusRect, m_status, th.textDim, Align::Left);
    }
}

// ---------------------------------------------------------------------------

void MixerEditor::DrawStrip(Slate::Context& ui, const Rect& rect, const std::string& busName,
                            bool isMaster) {
    const Slate::Theme& th = ui.theme();
    Audio::AudioBusDef* bus = isMaster ? nullptr : m_mixer.graph.Find(busName);
    if (!isMaster && !bus) return;  // vanished mid-frame

    // Strip body.
    const Color body = isMaster ? Slate::Lighten(th.surface2, 0.04f) : th.surface1;
    ui.PanelRoundedBordered(rect, body, th.outline.WithAlpha(120), 8.0f, 1.0f);

    const f32 pad = 8.0f;
    const f32 innerW = rect.w - pad * 2.0f;
    f32 y = rect.y + pad;

    // --- Colour bar + name header ------------------------------------------
    Color stripCol = isMaster ? th.accent
                              : ParseColor(bus->color, StripColor(busName));
    const Rect colourBar{rect.x + pad, y, innerW, 5.0f};
    ui.PanelRounded(colourBar, stripCol, 2.5f);
    y += 9.0f;

    const Rect nameRect{rect.x + pad, y, innerW, 22.0f};
    if (!isMaster && m_renaming == busName) {
        Slate::TextFieldOptions opt;
        opt.selectAllOnFocus = true;
        Slate::TextResult r = ui.EditableText(Slate::Context::ID("mixer.rename." + busName),
                                              nameRect, m_renameBuffer, opt);
        (void)r;
        if (r.commit == Slate::TextCommit::OnEnter || r.commit == Slate::TextCommit::OnFocusLost) {
            if (!m_renameBuffer.empty() && m_renameBuffer != busName) {
                Api::Result res = Api::RenameBus(m_mixer, busName, m_renameBuffer);
                m_status = res.ok ? "Renamed to '" + m_renameBuffer + "'" : res.message;
                if (res.ok) MarkDirty();
            }
            m_renaming.clear();
        } else if (r.commit == Slate::TextCommit::OnCleared) {
            m_renaming.clear();
        }
    } else {
        const std::string label = isMaster ? "MASTER" : busName;
        if (ui.Button(Slate::Context::ID("mixer.name." + busName), nameRect, label) && !isMaster) {
            m_renaming = busName;
            m_renameBuffer = busName;
        }
    }
    y += 26.0f;

    // --- Route (output) dropdown -------------------------------------------
    const Rect routeRect{rect.x + pad, y, innerW, 22.0f};
    if (isMaster) {
        ui.PanelRounded(routeRect, th.recessed, 4.0f);
        ui.LabelIn(routeRect.Inset(8.0f, 0.0f), "OUTPUT", th.textDim, Align::Left);
    } else {
        // Options: Master + every other bus (RouteBus rejects cycles; a rejected
        // choice shows a status message and leaves the route unchanged).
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
            m_status = res.ok ? busName + " → " + options[picked] : res.message;
            if (res.ok) MarkDirty();
        }
    }
    y += 26.0f;

    // --- Pan slider (buses only) -------------------------------------------
    if (!isMaster) {
        const Rect panRect{rect.x + pad, y, innerW, 20.0f};
        ui.LabelIn({panRect.x, panRect.y, 28.0f, panRect.h}, "PAN", th.textDim, Align::Left);
        Rect panSlider{panRect.x + 30.0f, panRect.y + 4.0f, panRect.w - 30.0f, 12.0f};
        f32 panValue = bus->pan;  // -1..+1
        f32 norm = (panValue + 1.0f) * 0.5f;
        if (ui.Slider(Slate::Context::ID("mixer.pan." + busName), panSlider, norm, 0.0f, 1.0f)) {
            f32 np = norm * 2.0f - 1.0f;
            if (std::fabs(np) < 0.04f) np = 0.0f;  // snap to centre
            Api::SetBusPan(m_mixer, busName, np);
            MarkDirty();
        }
    }
    y += isMaster ? 6.0f : 26.0f;

    // --- Fader + meter ------------------------------------------------------
    const f32 bottomBlockH = 58.0f;  // dB readout + M/S + remove
    const f32 faderTop = y;
    const f32 faderBottom = rect.Bottom() - pad - bottomBlockH;
    const f32 faderH = std::max(60.0f, faderBottom - faderTop);

    const f32 meterW = 16.0f;
    const Rect faderTrack{rect.x + pad + 6.0f, faderTop, 20.0f, faderH};
    const Rect meterCol{rect.x + rect.w - pad - meterW, faderTop, meterW, faderH};

    f32& gainDb = isMaster ? m_mixer.masterGainDb : bus->gainDb;
    if (Fader(ui, Slate::Context::ID("mixer.fader." + busName), faderTrack, gainDb)) {
        gainDb = Audio::ClampFaderDb(gainDb);
        MarkDirty();
    }
    Meter(ui, meterCol, busName);

    y = faderBottom + 4.0f;

    // --- dB readout ---------------------------------------------------------
    const Rect dbRect{rect.x + pad, y, innerW, 20.0f};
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
    y += 24.0f;

    // --- Mute / Solo --------------------------------------------------------
    const f32 half = (innerW - 6.0f) * 0.5f;
    const Rect muteRect{rect.x + pad, y, half, 22.0f};
    const Rect soloRect{rect.x + pad + half + 6.0f, y, half, 22.0f};

    bool mute = isMaster ? m_mixer.masterMute : bus->mute;
    bool solo = isMaster ? m_mixer.masterSolo : bus->solo;

    // Mute/solo as coloured latch buttons (lit when active). Drawn by hand so the
    // active colour shows, with a manual click hit-test (a press and release
    // inside the rect) layered on top.
    auto latchButton = [&](const Rect& r, const char* label, bool active, Color onCol) -> bool {
        const bool hovered = r.Contains(ui.mouse());
        Color fill = active ? onCol : th.surface3;
        if (hovered) fill = Slate::Lighten(fill, 0.08f);
        const Color txt = active ? th.accentText : th.textDim;
        ui.PanelRounded(r, fill, 4.0f);
        ui.LabelIn(r, label, txt, Align::Center);
        return hovered && ui.mouseReleased(0);
    };
    if (latchButton(muteRect, "M", mute, th.warning)) {
        Api::SetBusMute(m_mixer, busName, !mute);
        MarkDirty();
    }
    if (latchButton(soloRect, "S", solo, th.accent)) {
        Api::SetBusSolo(m_mixer, busName, !solo);
        MarkDirty();
    }
    y += 26.0f;

    // --- Remove (buses only) -----------------------------------------------
    if (!isMaster) {
        const Rect rmRect{rect.x + pad, y, innerW, 18.0f};
        if (ui.Button(Slate::Context::ID("mixer.remove." + busName), rmRect, "Remove")) {
            Api::Result res = Api::RemoveBus(m_mixer, busName);
            if (res.ok) {
                m_status = "Removed bus '" + busName + "'";
                m_peakHold.erase(busName);
                MarkDirty();
            } else {
                m_status = res.message;
            }
        }
    }
}

// ---------------------------------------------------------------------------

bool MixerEditor::Fader(Slate::Context& ui, u64 id, const Rect& track, f32& gainDb) {
    const Slate::Theme& th = ui.theme();
    const f32 lo = Audio::kMinFaderDb;
    const f32 hi = Audio::kMaxFaderDb;

    // Groove.
    const Rect groove{track.x + track.w * 0.5f - 3.0f, track.y, 6.0f, track.h};
    ui.PanelRounded(groove, th.recessed, 3.0f);

    // 0 dB reference tick.
    {
        const f32 t0 = (0.0f - lo) / (hi - lo);
        const f32 y0 = track.Bottom() - t0 * track.h;
        ui.Panel({track.x - 2.0f, y0 - 0.5f, track.w + 4.0f, 1.0f}, th.textDim.WithAlpha(120));
    }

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

    const f32 t = Clampf((gainDb - lo) / (hi - lo), 0.0f, 1.0f);
    const f32 handleY = track.Bottom() - t * track.h;

    // Fill from bottom to the handle (accent gradient).
    const Rect fill{groove.x, handleY, groove.w, track.Bottom() - handleY};
    ui.GradientRect(fill, th.accent, Slate::Darken(th.accent, 0.3f));

    // Handle cap.
    const Rect handle{track.x - 3.0f, handleY - 6.0f, track.w + 6.0f, 12.0f};
    const bool hot = m_activeFader == id || hit.Contains(ui.mouse());
    ui.PanelRoundedBordered(handle, hot ? Slate::Lighten(th.surface4, 0.1f) : th.surface4,
                            th.outline, 3.0f, 1.0f);
    ui.Panel({handle.x + 3.0f, handle.y + handle.h * 0.5f - 0.5f, handle.w - 6.0f, 1.0f},
             th.textDim);
    return changed;
}

void MixerEditor::Meter(Slate::Context& ui, const Rect& column, const std::string& busName) {
    const Slate::Theme& th = ui.theme();
    ui.PanelRounded(column, Slate::Darken(th.surface0, 0.3f), 3.0f);

    f32 peak = 0.0f;
    if (m_services.meter) {
        const f32 m = m_services.meter(busName);
        if (m > 0.0f) peak = m > 1.0f ? 1.0f : m;
    }

    // Peak-hold with time-based decay (≈ 0.6 linear units/sec).
    const f32 now = ui.time();
    f32 dt = static_cast<f32>(now - m_lastTime);
    if (dt < 0.0f || dt > 0.25f) dt = 0.0f;
    f32& held = m_peakHold[busName];
    if (peak >= held) held = peak;
    else held = std::max(peak, held - 0.6f * dt);

    // Map linear amplitude over the fader dB range for visual alignment.
    auto toT = [&](f32 lin) -> f32 {
        const f32 db = Audio::LinearToDb(lin);
        return Clampf((db - Audio::kMinFaderDb) / (Audio::kMaxFaderDb - Audio::kMinFaderDb), 0.0f, 1.0f);
    };
    const f32 t = toT(peak);
    const f32 th0 = column.Bottom() - t * column.h;

    // Level fill: green low, yellow mid, red hot.
    if (t > 0.001f) {
        const Rect bar{column.x + 1.0f, th0, column.w - 2.0f, column.Bottom() - th0};
        ui.GradientRect(bar, Color::RGB(255, 170, 40), Color::RGB(60, 210, 90));
        // Red cap over the top 15%.
        if (t > 0.85f) {
            const f32 redTop = column.Bottom() - column.h;
            ui.Panel({column.x + 1.0f, redTop, column.w - 2.0f,
                      (column.Bottom() - column.h * 0.85f) - redTop},
                     Color::RGB(235, 70, 60).WithAlpha(200));
        }
    }

    // Peak-hold tick.
    const f32 htT = toT(held);
    const f32 hy = column.Bottom() - htT * column.h;
    ui.Panel({column.x + 1.0f, hy - 1.0f, column.w - 2.0f, 2.0f}, Color::RGB(255, 255, 255));

    m_lastTime = now;
}

}  // namespace Luma
