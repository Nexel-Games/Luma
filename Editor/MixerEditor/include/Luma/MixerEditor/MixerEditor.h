#pragma once

#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "Luma/Audio/AudioMixer.h"
#include "Luma/Core/Types.h"
#include "Luma/Slate/Context.h"
#include "Luma/Slate/Font.h"

// Luma::MixerEditor — the native Audio Mixer editor (our take on Unreal's
// Submix/Sound-class console). One instance edits one `.lmix` asset: a tree of
// named mixer buses (submixes) with dB faders, pan, mute/solo, routing, and live
// VU meters fed from the running audio engine.
//
// The editor never mutates the mixer document directly: every change goes
// through Luma::Audio::Api (AddBus/RemoveBus/RenameBus/RouteBus/SetBusGainDb…),
// the exact same command surface the scene system and the future Python/MCP
// agent binding call. The host (EditorScreen) wraps it in an AssetWindowManager
// tab so save/dock/close behave like every other asset editor.

namespace Luma {

struct MixerEditorServices {
    // Route messages to the editor Output Log.
    std::function<void(std::string_view level, std::string_view message)> log;
    // Live meter peak (linear 0..1) for a bus by name ("Master" for the master
    // bus). Null, or returning <0, means no live engine — the meter reads silent.
    std::function<f32(const std::string& busName)> meter;
    // Applies the current (possibly unsaved) mixer document to the running audio
    // engine so edits are heard immediately while play-in-editor runs. Optional.
    std::function<void(const Audio::AudioMixerAsset&)> applyLive;
    // The shared "LUMA ___" brand face drawn faint in the console background;
    // null = none.
    const Slate::Font* watermarkFont = nullptr;
};

class MixerEditor {
public:
    explicit MixerEditor(MixerEditorServices services = {});

    // Loads the `.lmix` asset at `file`. Returns false (and logs) on failure.
    bool OpenFile(const std::filesystem::path& file);
    bool SaveFile(std::string* error = nullptr);

    const std::filesystem::path& AssetPath() const { return m_path; }
    bool IsDirty() const { return m_dirty; }
    std::string Title() const;

    const Audio::AudioMixerAsset& Mixer() const { return m_mixer; }

    void Draw(Slate::Context& ui, const Slate::Rect& area);
    void DrawFloating(Slate::Context&) {}

private:
    // One vertical channel strip (Master or a bus). `busName` is "Master" for the
    // master strip; otherwise the stored bus name.
    void DrawStrip(Slate::Context& ui, const Slate::Rect& rect, const std::string& busName,
                   bool isMaster);
    // The vertical fader control. Maps gainDb in [kMinFaderDb..kMaxFaderDb]; drag
    // to set, right-click to reset to 0 dB. Returns true if the value changed.
    bool Fader(Slate::Context& ui, u64 id, const Slate::Rect& track, f32& gainDb);
    // The VU meter column (peak linear 0..1): green→amber→red bar with a
    // peak-hold tick and a latching clip LED above it.
    void Meter(Slate::Context& ui, const Slate::Rect& column, const std::string& busName);
    // The dB scale ruler drawn between the fader and the meter.
    void DrawScale(Slate::Context& ui, const Slate::Rect& col);
    // Horizontal pan control with a centre detent; drag to set, right-click to
    // centre. Writes through Api::SetBusPan.
    void DrawPan(Slate::Context& ui, const Slate::Rect& row, const std::string& busName, f32 pan);
    // A lit latch button (mute/solo) with an LED dot and glow; returns true on click.
    bool LatchButton(Slate::Context& ui, const Slate::Rect& r, const char* label, bool active,
                     Slate::Color onCol);
    void DrawToolbar(Slate::Context& ui, const Slate::Rect& bar);
    // The workspace tab row (Mixer / Buses / Routing / Effects Chains / ...).
    void DrawTabBar(Slate::Context& ui, const Slate::Rect& bar);
    // --- The workspace tabs (each fills the body below the tab bar) ---------
    void DrawMixerTab(Slate::Context& ui, const Slate::Rect& body);
    void DrawBusesTab(Slate::Context& ui, const Slate::Rect& body);
    void DrawRoutingTab(Slate::Context& ui, const Slate::Rect& body);
    void DrawEffectsChainsTab(Slate::Context& ui, const Slate::Rect& body);
    void DrawMonitoringTab(Slate::Context& ui, const Slate::Rect& body);
    // A framed "planned" view for tabs whose engine support is not built yet.
    void DrawPlaceholderTab(Slate::Context& ui, const Slate::Rect& body, const char* title,
                            const char* blurb, const std::vector<const char*>& bullets);
    // The docked FX rack for the currently selected strip: the effect insert
    // chain with add/remove/reorder/bypass, wet/dry, and per-parameter controls.
    void DrawFxRack(Slate::Context& ui, const Slate::Rect& area);
    // One effect card inside the FX rack. Advances `y` by the card's height.
    void DrawEffectCard(Slate::Context& ui, const Slate::Rect& panel, f32& y,
                        const std::string& bus, usize index);
    void MarkDirty();

    MixerEditorServices m_services;
    Audio::AudioMixerAsset m_mixer;
    std::filesystem::path m_path;
    bool m_dirty = false;
    std::string m_status;

    int m_activeTab = 0;   // selected workspace tab (see kTabNames in the .cpp)
    f32 m_scrollX = 0.0f;  // horizontal scroll of the strip rack
    u64 m_activeFader = 0;  // the fader currently being dragged (0 = none)

    // Inline rename of a bus header: the bus being renamed and its edit buffer.
    std::string m_renaming;        // bus name being renamed ("" = none)
    std::string m_renameBuffer;

    // Decaying peak-hold per bus (name -> held linear peak), for the meter tick.
    std::unordered_map<std::string, f32> m_peakHold;
    // Clip latch per bus (name -> seconds remaining): lit when the level reached
    // 0 dBFS, decays so a transient clip stays visible for a moment.
    std::unordered_map<std::string, f32> m_clipHold;
    f64 m_lastTime = 0.0;

    // FX rack: the strip whose effect chain is open ("" = rack hidden), its
    // vertical scroll, and the effect index whose parameters are expanded (-1 =
    // all collapsed).
    std::string m_selectedStrip;
    f32 m_fxScrollY = 0.0f;
    i32 m_expandedEffect = -1;

    // Vertical scroll for the list-style workspace tabs (Buses / Effects Chains).
    f32 m_tabScrollY = 0.0f;
};

}  // namespace Luma
