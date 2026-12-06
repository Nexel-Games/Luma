#include "Luma/Editor/Panels/SettingsPages.h"

#include <algorithm>
#include <array>
#include <memory>
#include <string>

#include "Luma/Editor/Panels/SettingsRow.h"

namespace Luma::Editor::Panels {

namespace {

// Key-token picker. Shows "" as "None"; maps the Combo index back to a token.
bool KeyCombo(Slate::Context& ui, u64 id, const Rect& r, std::string& token) {
    const std::vector<std::string>& tokens = Settings::KnownKeyTokens();
    static const std::vector<std::string> display = [] {
        std::vector<std::string> d;
        for (const std::string& t : Settings::KnownKeyTokens()) d.push_back(t.empty() ? "None" : t);
        return d;
    }();
    int idx = 0;
    for (usize i = 0; i < tokens.size(); ++i) {
        if (tokens[i] == token) {
            idx = static_cast<int>(i);
            break;
        }
    }
    const int picked = ui.Combo(id, r, display, idx);
    if (picked == idx || picked < 0 || picked >= static_cast<int>(tokens.size())) return false;
    token = tokens[picked];
    return true;
}

Slate::SpinBoxOptions VolumeOpts() {
    Slate::SpinBoxOptions o;
    o.min = 0.0;
    o.max = 1.0;
    o.sliderMin = 0.0;
    o.sliderMax = 1.0;
    o.speed = 0.01;
    o.maxFractionalDigits = 2;
    o.minFractionalDigits = 2;
    return o;
}

// Updates the stored page's contentHeight each frame to the measured height, so
// a list that grows or shrinks always scrolls to exactly its content. The slot
// is filled in after Register() with the registry's stable desc pointer.
void SetHeight(const std::shared_ptr<SettingsPageDesc*>& slot, f32 h) {
    if (slot && *slot) (*slot)->contentHeight = h;
}

std::function<bool(Slate::Context&, const Rect&)> WrapList(
    std::shared_ptr<SettingsPageDesc*> slot,
    std::function<bool(Slate::Context&, const Rect&, f32*)> body) {
    return [slot = std::move(slot), body = std::move(body)](Slate::Context& ui, const Rect& r) {
        f32 h = 0.0f;
        const bool changed = body(ui, r, &h);
        SetHeight(slot, h);
        return changed;
    };
}

}  // namespace

// --- Audio --------------------------------------------------------------------

bool DrawAudioPage(Slate::Context& ui, const Rect& area, Settings::AudioSettings& s, f32* outHeight) {
    RowLayout rows(ui, area, "ps.audio");
    bool changed = false;

    rows.Heading("Output");
    changed |= rows.Number("master", "Master Volume", "Overall output level.", s.masterVolume, VolumeOpts());
    changed |= rows.Check("mute", "Mute All", "Silence all output without changing the volumes.", s.muteAll);
    {
        const std::vector<i32> rates = {44100, 48000, 96000};
        const std::vector<std::string> items = {"44100 Hz", "48000 Hz", "96000 Hz"};
        int idx = 1;
        for (usize i = 0; i < rates.size(); ++i) {
            if (rates[i] == s.sampleRate) idx = static_cast<int>(i);
        }
        if (rows.Choice("rate", "Sample Rate", "Output device mixing rate.", items, idx)) {
            s.sampleRate = rates[static_cast<usize>(idx)];
            changed = true;
        }
    }
    changed |= rows.Integer("voices", "Max Audible Voices",
                            "Most sound sources mixed at once; quieter sources beyond this are culled.",
                            s.maxAudibleVoices, [] {
                                Slate::SpinBoxOptions o;
                                o.min = 1;
                                o.max = 512;
                                o.speed = 0.5;
                                return o;
                            }());
    changed |= rows.Number("doppler", "Doppler Factor", "Scales the 3D doppler pitch shift (0 disables it).",
                           s.dopplerFactor, [] {
                               Slate::SpinBoxOptions o;
                               o.min = 0.0;
                               o.max = 10.0;
                               o.speed = 0.01;
                               o.maxFractionalDigits = 2;
                               return o;
                           }());

    rows.Heading("Mixer Buses");
    int removeAt = -1;
    for (usize i = 0; i < s.buses.size(); ++i) {
        Settings::AudioBus& bus = s.buses[i];
        const Rect line = rows.CustomRow(30.0f);
        const f32 pad = 4.0f;
        const Rect remove{line.Right() - 26.0f, line.y + pad, 22.0f, 22.0f};
        const Rect muteBox{remove.x - 26.0f, line.y + pad + 2.0f, 18.0f, 18.0f};
        const f32 left = line.x + 8.0f;
        const f32 contentW = muteBox.x - 8.0f - left;
        const Rect nameR{left, line.y + pad, contentW * 0.5f, 22.0f};
        const Rect volR{nameR.Right() + 8.0f, line.y + pad, contentW * 0.5f - 8.0f, 22.0f};
        const std::string key = "bus" + std::to_string(i);
        if (ui.TextField(rows.Id(key + ".name"), nameR, bus.name, "Bus name")) changed = true;
        if (ui.SpinBox(rows.Id(key + ".vol"), volR, bus.volume, VolumeOpts()).changed) changed = true;
        if (ui.Checkbox(rows.Id(key + ".mute"), muteBox, "", bus.mute)) changed = true;
        if (ui.Button(rows.Id(key + ".rm"), remove, "X")) removeAt = static_cast<int>(i);
    }
    if (removeAt >= 0) {
        s.buses.erase(s.buses.begin() + removeAt);
        changed = true;
    }
    {
        const Rect line = rows.CustomRow(32.0f);
        if (ui.Button(rows.Id("addbus"), {line.x + 8.0f, line.y + 4.0f, 120.0f, 24.0f}, "+ Add Bus")) {
            s.buses.push_back(Settings::AudioBus{"New Bus", 1.0f, false});
            changed = true;
        }
    }
    rows.Note("A mixer reads these when it starts; master/mute apply live where a mixer is present.");

    if (changed) Settings::Sanitize(s);
    if (outHeight) *outHeight = rows.y() - area.y;
    return changed;
}

// --- Tags & Layers ------------------------------------------------------------

bool DrawTagsAndLayersPage(Slate::Context& ui, const Rect& area, Settings::LayerSettings& s, f32* outHeight) {
    RowLayout rows(ui, area, "ps.layers");
    bool changed = false;

    rows.Heading("Tags");
    int removeTag = -1;
    for (usize i = 0; i < s.tags.size(); ++i) {
        const Rect line = rows.CustomRow(30.0f);
        const Rect remove{line.Right() - 26.0f, line.y + 4.0f, 22.0f, 22.0f};
        const Rect nameR{line.x + 8.0f, line.y + 4.0f, remove.x - 16.0f - line.x, 22.0f};
        if (ui.TextField(rows.Id("tag" + std::to_string(i)), nameR, s.tags[i], "Tag")) changed = true;
        if (ui.Button(rows.Id("tagrm" + std::to_string(i)), remove, "X")) removeTag = static_cast<int>(i);
    }
    if (removeTag >= 0) {
        s.tags.erase(s.tags.begin() + removeTag);
        changed = true;
    }
    {
        const Rect line = rows.CustomRow(32.0f);
        if (ui.Button(rows.Id("addtag"), {line.x + 8.0f, line.y + 4.0f, 120.0f, 24.0f}, "+ Add Tag")) {
            s.tags.push_back("NewTag");
            changed = true;
        }
    }

    rows.Heading("Layers");
    for (usize i = 0; i < Settings::kLayerCount; ++i) {
        const Rect line = rows.CustomRow(30.0f);
        const Rect indexR{line.x + 8.0f, line.y, 56.0f, line.h};
        ui.LabelIn(indexR, std::to_string(i), ui.theme().textDim);
        const Rect nameR{indexR.Right() + 6.0f, line.y + 4.0f, line.Right() - 14.0f - indexR.Right(), 22.0f};
        if (s.IsReservedLayer(i)) {
            ui.LabelIn(nameR, s.layers[i] + "  (reserved)", ui.theme().textDim);
        } else if (ui.TextField(rows.Id("layer" + std::to_string(i)), nameR, s.layers[i], "(empty)")) {
            changed = true;
        }
    }
    rows.Note("Layers are a fixed set of 32 bitmask slots used for rendering and collision masks.");

    if (changed) Settings::Sanitize(s);
    if (outHeight) *outHeight = rows.y() - area.y;
    return changed;
}

// --- Input --------------------------------------------------------------------

bool DrawInputPage(Slate::Context& ui, const Rect& area, Settings::InputSettings& s, f32* outHeight) {
    RowLayout rows(ui, area, "ps.input");
    bool changed = false;

    rows.Heading("Actions");
    int removeAction = -1;
    for (usize i = 0; i < s.actions.size(); ++i) {
        Settings::InputAction& a = s.actions[i];
        const Rect line = rows.CustomRow(30.0f);
        const f32 pad = 4.0f;
        const Rect remove{line.Right() - 26.0f, line.y + pad, 22.0f, 22.0f};
        const f32 left = line.x + 8.0f;
        const f32 w = (remove.x - 8.0f - left) / 3.0f;
        const Rect nameR{left, line.y + pad, w - 6.0f, 22.0f};
        const Rect priR{left + w, line.y + pad, w - 6.0f, 22.0f};
        const Rect secR{left + 2.0f * w, line.y + pad, w - 6.0f, 22.0f};
        const std::string key = "act" + std::to_string(i);
        if (ui.TextField(rows.Id(key + ".name"), nameR, a.name, "Action")) changed = true;
        if (KeyCombo(ui, rows.Id(key + ".pri"), priR, a.primary)) changed = true;
        if (KeyCombo(ui, rows.Id(key + ".sec"), secR, a.secondary)) changed = true;
        if (ui.Button(rows.Id(key + ".rm"), remove, "X")) removeAction = static_cast<int>(i);
    }
    if (removeAction >= 0) {
        s.actions.erase(s.actions.begin() + removeAction);
        changed = true;
    }
    {
        const Rect line = rows.CustomRow(32.0f);
        if (ui.Button(rows.Id("addaction"), {line.x + 8.0f, line.y + 4.0f, 130.0f, 24.0f}, "+ Add Action")) {
            s.actions.push_back(Settings::InputAction{"NewAction", "", ""});
            changed = true;
        }
    }

    rows.Heading("Axes");
    int removeAxis = -1;
    for (usize i = 0; i < s.axes.size(); ++i) {
        Settings::InputAxis& a = s.axes[i];
        const Rect line = rows.CustomRow(30.0f);
        const f32 pad = 4.0f;
        const Rect remove{line.Right() - 26.0f, line.y + pad, 22.0f, 22.0f};
        const Rect scaleR{remove.x - 70.0f, line.y + pad, 64.0f, 22.0f};
        const f32 left = line.x + 8.0f;
        const f32 w = (scaleR.x - 8.0f - left) / 3.0f;
        const Rect nameR{left, line.y + pad, w - 6.0f, 22.0f};
        const Rect posR{left + w, line.y + pad, w - 6.0f, 22.0f};
        const Rect negR{left + 2.0f * w, line.y + pad, w - 6.0f, 22.0f};
        const std::string key = "axis" + std::to_string(i);
        if (ui.TextField(rows.Id(key + ".name"), nameR, a.name, "Axis")) changed = true;
        if (KeyCombo(ui, rows.Id(key + ".pos"), posR, a.positive)) changed = true;
        if (KeyCombo(ui, rows.Id(key + ".neg"), negR, a.negative)) changed = true;
        {
            Slate::SpinBoxOptions o;
            o.min = -1000.0;
            o.max = 1000.0;
            o.speed = 0.05;
            o.maxFractionalDigits = 2;
            if (ui.SpinBox(rows.Id(key + ".scale"), scaleR, a.scale, o).changed) changed = true;
        }
        if (ui.Button(rows.Id(key + ".rm"), remove, "X")) removeAxis = static_cast<int>(i);
    }
    if (removeAxis >= 0) {
        s.axes.erase(s.axes.begin() + removeAxis);
        changed = true;
    }
    {
        const Rect line = rows.CustomRow(32.0f);
        if (ui.Button(rows.Id("addaxis"), {line.x + 8.0f, line.y + 4.0f, 130.0f, 24.0f}, "+ Add Axis")) {
            s.axes.push_back(Settings::InputAxis{"NewAxis", "", "", 1.0f});
            changed = true;
        }
    }
    rows.Note("Positive/negative keys drive an axis to +1/-1; a runtime input map binds these tokens to "
              "live device state.");

    if (changed) Settings::Sanitize(s);
    if (outHeight) *outHeight = rows.y() - area.y;
    return changed;
}

// --- Packaging ----------------------------------------------------------------

bool DrawPackagingPage(Slate::Context& ui, const Rect& area, Settings::PackagingSettings& s,
                       const std::vector<std::string>& availableScenes, f32* outHeight) {
    RowLayout rows(ui, area, "ps.pkg");
    bool changed = false;

    rows.Heading("Build");
    changed |= rows.Text("outdir", "Output Directory",
                         "Where the packaged build is written. Leave empty for the default next to the "
                         "project.",
                         s.outputDir, "<project>_Package");
    {
        std::vector<std::string> items = Settings::PackagingConfigNames();
        int idx = 0;
        for (usize i = 0; i < items.size(); ++i) {
            if (items[i] == s.configName) idx = static_cast<int>(i);
        }
        if (std::find(items.begin(), items.end(), s.configName) == items.end() && !s.configName.empty()) {
            items.push_back(s.configName);
            idx = static_cast<int>(items.size()) - 1;
        }
        if (rows.Choice("config", "Build Configuration",
                        "Which compiled configuration to stage into the package.", items, idx)) {
            s.configName = items[static_cast<usize>(idx)];
            changed = true;
        }
    }

    rows.Heading("Scenes");
    changed |= rows.Check("all", "Cook All Scenes",
                          "Include every scene under Assets/. Turn off to package only the listed scenes.",
                          s.cookAllScenes);
    if (!s.cookAllScenes) {
        int removeAt = -1;
        for (usize i = 0; i < s.includedScenes.size(); ++i) {
            const Rect line = rows.CustomRow(30.0f);
            const Rect remove{line.Right() - 26.0f, line.y + 4.0f, 22.0f, 22.0f};
            const Rect nameR{line.x + 8.0f, line.y + 4.0f, remove.x - 16.0f - line.x, 22.0f};
            if (ui.TextField(rows.Id("scene" + std::to_string(i)), nameR, s.includedScenes[i],
                             "Assets/Scenes/....lscene")) {
                changed = true;
            }
            if (ui.Button(rows.Id("scenerm" + std::to_string(i)), remove, "X")) removeAt = static_cast<int>(i);
        }
        if (removeAt >= 0) {
            s.includedScenes.erase(s.includedScenes.begin() + removeAt);
            changed = true;
        }
        // Picker of project scenes not yet included.
        if (!availableScenes.empty()) {
            const Rect line = rows.CustomRow(32.0f);
            std::vector<std::string> items = {"Add a scene..."};
            for (const std::string& scene : availableScenes) {
                if (std::find(s.includedScenes.begin(), s.includedScenes.end(), scene) ==
                    s.includedScenes.end()) {
                    items.push_back(scene);
                }
            }
            const int picked = ui.Combo(rows.Id("addpick"), {line.x + 8.0f, line.y + 4.0f, 280.0f, 24.0f},
                                        items, 0);
            if (picked > 0 && picked < static_cast<int>(items.size())) {
                s.includedScenes.push_back(items[static_cast<usize>(picked)]);
                changed = true;
            }
        }
        const Rect line = rows.CustomRow(32.0f);
        if (ui.Button(rows.Id("addscene"), {line.x + 8.0f, line.y + 4.0f, 150.0f, 24.0f},
                      "+ Add Scene Path")) {
            s.includedScenes.push_back("");
            changed = true;
        }
    }
    rows.Note("The cook pipeline reads these from Config/Packaging.json when packaging the project.");

    if (changed) Settings::Sanitize(s);
    if (outHeight) *outHeight = rows.y() - area.y;
    return changed;
}

// --- Registration -------------------------------------------------------------

namespace {
SettingsPageDesc MakeListPage(std::string id, std::string category, std::string title, std::string tooltip,
                              std::string_view configFile) {
    SettingsPageDesc page;
    page.id = std::move(id);
    page.category = std::move(category);
    page.title = std::move(title);
    page.tooltip = std::move(tooltip);
    page.owner = "Engine";
    page.configFile = std::string(configFile);
    page.contentHeight = 400;  // initial; replaced each draw by the measured height
    return page;
}
}  // namespace

RegistrationToken RegisterAudioPage(SettingsPageRegistry& pages, Settings::AudioSettings& settings) {
    SettingsPageDesc page = MakeListPage(std::string(Settings::kAudioPageId), "Engine", "Audio",
                                         "Master output and mixer buses (Config/Audio.json).",
                                         Settings::kAudioConfigFile);
    Settings::AudioSettings* s = &settings;
    page.load = [s](const SerialValue& section) { *s = Settings::LoadAudio(section); };
    page.save = [s] { return Settings::SaveAudio(*s); };
    auto slot = std::make_shared<SettingsPageDesc*>(nullptr);
    page.draw = WrapList(slot, [s](Slate::Context& ui, const Rect& r, f32* h) {
        return DrawAudioPage(ui, r, *s, h);
    });
    RegistrationToken tok = pages.Register(std::move(page));
    *slot = const_cast<SettingsPageDesc*>(pages.Find(Settings::kAudioPageId));
    return tok;
}

RegistrationToken RegisterTagsAndLayersPage(SettingsPageRegistry& pages, Settings::LayerSettings& settings) {
    SettingsPageDesc page = MakeListPage(std::string(Settings::kLayersPageId), "Project", "Tags & Layers",
                                         "User tags and the 32 layer slots (Config/Layers.json).",
                                         Settings::kLayersConfigFile);
    Settings::LayerSettings* s = &settings;
    page.load = [s](const SerialValue& section) { *s = Settings::LoadLayers(section); };
    page.save = [s] { return Settings::SaveLayers(*s); };
    auto slot = std::make_shared<SettingsPageDesc*>(nullptr);
    page.draw = WrapList(slot, [s](Slate::Context& ui, const Rect& r, f32* h) {
        return DrawTagsAndLayersPage(ui, r, *s, h);
    });
    RegistrationToken tok = pages.Register(std::move(page));
    *slot = const_cast<SettingsPageDesc*>(pages.Find(Settings::kLayersPageId));
    return tok;
}

RegistrationToken RegisterInputPage(SettingsPageRegistry& pages, Settings::InputSettings& settings) {
    SettingsPageDesc page = MakeListPage(std::string(Settings::kInputPageId), "Engine", "Input",
                                         "Action and axis key bindings (Config/Input.json).",
                                         Settings::kInputConfigFile);
    Settings::InputSettings* s = &settings;
    page.load = [s](const SerialValue& section) { *s = Settings::LoadInput(section); };
    page.save = [s] { return Settings::SaveInput(*s); };
    auto slot = std::make_shared<SettingsPageDesc*>(nullptr);
    page.draw = WrapList(slot, [s](Slate::Context& ui, const Rect& r, f32* h) {
        return DrawInputPage(ui, r, *s, h);
    });
    RegistrationToken tok = pages.Register(std::move(page));
    *slot = const_cast<SettingsPageDesc*>(pages.Find(Settings::kInputPageId));
    return tok;
}

RegistrationToken RegisterPackagingPage(SettingsPageRegistry& pages, Settings::PackagingSettings& settings,
                                        std::function<std::vector<std::string>()> listScenes) {
    SettingsPageDesc page = MakeListPage(std::string(Settings::kPackagingPageId), "Project", "Packaging",
                                         "Output directory, build configuration and included scenes "
                                         "(Config/Packaging.json).",
                                         Settings::kPackagingConfigFile);
    Settings::PackagingSettings* s = &settings;
    page.load = [s](const SerialValue& section) { *s = Settings::LoadPackaging(section); };
    page.save = [s] { return Settings::SavePackaging(*s); };
    auto slot = std::make_shared<SettingsPageDesc*>(nullptr);
    page.draw = [s, slot, listScenes = std::move(listScenes)](Slate::Context& ui, const Rect& r) {
        f32 h = 0.0f;
        const std::vector<std::string> scenes =
            listScenes ? listScenes() : std::vector<std::string>{};
        const bool changed = DrawPackagingPage(ui, r, *s, scenes, &h);
        SetHeight(slot, h);
        return changed;
    };
    RegistrationToken tok = pages.Register(std::move(page));
    *slot = const_cast<SettingsPageDesc*>(pages.Find(Settings::kPackagingPageId));
    return tok;
}

}  // namespace Luma::Editor::Panels
