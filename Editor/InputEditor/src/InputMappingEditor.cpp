#include "Luma/InputEditor/InputMappingEditor.h"

#include <algorithm>
#include <chrono>
#include <cctype>
#include <iomanip>
#include <sstream>
#include <unordered_map>
#include <utility>

#include "Luma/Input/Actions/ActionTypes.h"
#include "Luma/Input/Actions/InputAction.h"
#include "Luma/Input/Asset/InputAssetTemplates.h"
#include "Luma/Input/Bindings/InputBinding.h"
#include "Luma/Input/Controls/ControlPath.h"
#include "Luma/Input/Conflicts/ConflictDetector.h"
#include "Luma/Input/Core/InputClock.h"
#include "Luma/Input/Devices/GamepadDevice.h"
#include "Luma/Input/Devices/KeyboardDevice.h"
#include "Luma/Input/Devices/MouseDevice.h"
#include "Luma/Input/Interactions/Interaction.h"
#include "Luma/Input/Processors/InputProcessor.h"
#include "Luma/Input/Runtime/InputInstance.h"
#include "Luma/Input/Serialization/InputAssetSerializer.h"
#include "Luma/Slate/Icons.h"

namespace Luma::InputEditor {

namespace {

using Input::ActionMap;
using Input::BindingKind;
using Input::ControlPath;
using Input::Guid;
using Input::InputAction;
using Input::InputActionAsset;
using Input::InputBinding;
using Input::InputControl;
using Input::InputDevice;
using Input::InputFeature;
using Input::InputValue;

std::string Lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    return value;
}

std::string BindingIconName(std::string path) {
    path = Lower(std::move(path));
    if (path.find("xrcontroller") != std::string::npos) return "xr_controller";
    if (path.find("joystick") != std::string::npos) return path.find("button") != std::string::npos ? "joystick_button" : "joystick";
    if (path.find("keyboard") != std::string::npos) return "keyboard_key";
    if (path.find("mouse") != std::string::npos) {
        if (path.find("delta") != std::string::npos) return "mouse_delta";
        if (path.find("leftbutton") != std::string::npos) return "mouse_left_button";
        if (path.find("rightbutton") != std::string::npos) return "mouse_right_button";
        if (path.find("middlebutton") != std::string::npos) return "mouse_middle_button";
        if (path.find("scroll") != std::string::npos) return "mouse_scroll";
        return "mouse";
    }
    if (path.find("gamepad") != std::string::npos) {
        if (path.find("leftstickpress") != std::string::npos) return "left_stick_click";
        if (path.find("rightstickpress") != std::string::npos) return "right_stick_click";
        if (path.find("leftstick") != std::string::npos) return "left_stick";
        if (path.find("rightstick") != std::string::npos) return "right_stick";
        if (path.find("buttonsouth") != std::string::npos) return "gamepad_button_a";
        if (path.find("buttoneast") != std::string::npos) return "gamepad_button_b";
        if (path.find("buttonwest") != std::string::npos) return "gamepad_button_x";
        if (path.find("buttonnorth") != std::string::npos) return "gamepad_button_y";
        if (path.find("leftshoulder") != std::string::npos) return "left_bumper";
        if (path.find("rightshoulder") != std::string::npos) return "right_bumper";
        return "gamepad_button";
    }
    return "binding";
}

std::string UniqueName(std::string desired, const std::vector<std::string>& names) {
    const auto exists = [&](const std::string& value) {
        return std::find(names.begin(), names.end(), value) != names.end();
    };
    if (!exists(desired)) return desired;
    for (u32 suffix = 1; suffix < 100000; ++suffix) {
        const std::string candidate = desired + " " + std::to_string(suffix);
        if (!exists(candidate)) return candidate;
    }
    return desired + " Copy";
}

std::string ValueText(const InputValue& value) {
    std::ostringstream out;
    out << std::fixed << std::setprecision(2);
    switch (value.Type()) {
        case Input::InputValueType::Bool:
            return value.ReadBool() ? "true" : "false";
        case Input::InputValueType::Float:
            out << value.ReadFloat();
            break;
        case Input::InputValueType::Vector2:
            out << '(' << value.X() << ", " << value.Y() << ')';
            break;
        case Input::InputValueType::Vector3:
            out << '(' << value.X() << ", " << value.Y() << ", " << value.Z() << ')';
            break;
        case Input::InputValueType::None:
        case Input::InputValueType::Count:
            return "None";
    }
    return out.str();
}

const char* PhaseText(Input::ActionPhase phase) {
    switch (phase) {
        case Input::ActionPhase::Disabled: return "Disabled";
        case Input::ActionPhase::Waiting: return "Waiting";
        case Input::ActionPhase::Started: return "Started";
        case Input::ActionPhase::Performed: return "Performed";
        case Input::ActionPhase::Canceled: return "Canceled";
    }
    return "Unknown";
}

struct ControlChoice {
    std::string device;
    std::string category;
    std::string label;
    std::string path;
    Input::ControlType type = Input::ControlType::Button;
};

std::vector<ControlChoice> ControlChoices(Input::InputValueType expected, int deviceFilter) {
    Input::KeyboardDevice keyboard;
    Input::MouseDevice mouse;
    Input::GamepadDevice gamepad;
    const InputDevice* devices[] = {&keyboard, &mouse, &gamepad};
    std::vector<ControlChoice> choices;
    for (usize deviceIndex = 0; deviceIndex < std::size(devices); ++deviceIndex) {
        if (deviceFilter != 0 && static_cast<int>(deviceIndex + 1) != deviceFilter) continue;
        const InputDevice& device = *devices[deviceIndex];
        for (const InputControl& control : device.Controls()) {
            if (!Input::IsBindingValueCompatible(expected, control.type)) continue;
            const ControlPath path = ControlPath::Make(device.Type(), control.name);
            choices.push_back({device.DisplayName(), control.category,
                               control.displayName, path.ToString(), control.type});
        }
    }
    return choices;
}

std::vector<ControlChoice> ControlChoices(const InputAction& action, const InputBinding& binding,
                                          int deviceFilter) {
    if (binding.kind == BindingKind::Composite) return {};
    if (binding.kind != BindingKind::CompositePart)
        return ControlChoices(action.valueType, deviceFilter);
    std::vector<ControlChoice> choices = ControlChoices(Input::InputValueType::Bool, deviceFilter);
    for (ControlChoice& choice : ControlChoices(Input::InputValueType::Float, deviceFilter)) {
        if (std::none_of(choices.begin(), choices.end(), [&](const ControlChoice& existing) {
                return existing.path == choice.path;
            }))
            choices.push_back(std::move(choice));
    }
    return choices;
}

void AddFeatureRow(Slate::Context& ui, const Slate::Rect& area, const std::string& id,
                  std::vector<InputFeature>& features, std::string& selectedType,
                  const std::vector<std::string>& types, int& selectedFeature) {
    using Slate::Rect;
    const f32 rowHeight = 24.0f;
    f32 y = area.y;
    for (usize i = 0; i < features.size() && y + rowHeight + 22.0f <= area.Bottom(); ++i) {
        const Rect row{area.x, y, area.w, rowHeight};
        const std::string featureLabel = features[i].type + " (" +
            std::to_string(features[i].params.size()) + ")";
        if (ui.Selectable(Slate::Context::ID(id + ".select." + std::to_string(i)),
                          {row.x, row.y, row.w - 74.0f, row.h}, featureLabel,
                          selectedFeature == static_cast<int>(i)))
            selectedFeature = static_cast<int>(i);
        if (ui.Button(Slate::Context::ID(id + ".up." + std::to_string(i)),
                      {row.Right() - 70.0f, row.y + 1.0f, 28.0f, 22.0f}, "Up") && i > 0) {
            std::swap(features[i], features[i - 1]);
            if (selectedFeature == static_cast<int>(i)) --selectedFeature;
            else if (selectedFeature == static_cast<int>(i - 1)) ++selectedFeature;
        }
        if (ui.Button(Slate::Context::ID(id + ".del." + std::to_string(i)),
                      {row.Right() - 36.0f, row.y + 1.0f, 32.0f, 22.0f}, "Del")) {
            features.erase(features.begin() + static_cast<isize>(i));
            if (selectedFeature == static_cast<int>(i)) selectedFeature = -1;
            else if (selectedFeature > static_cast<int>(i)) --selectedFeature;
            break;
        }
        y += rowHeight;
    }
    if (y + rowHeight > area.Bottom()) return;
    std::vector<std::string> options = types;
    if (options.empty()) options.push_back("No registered types");
    int current = 0;
    const auto selected = std::find(options.begin(), options.end(), selectedType);
    if (selected != options.end()) current = static_cast<int>(selected - options.begin());
    const Rect combo{area.x + 2.0f, y, std::max(80.0f, area.w - 78.0f), 22.0f};
    const int picked = ui.Combo(Slate::Context::ID(id + ".type"), combo, options, current);
    if (picked >= 0 && picked < static_cast<int>(types.size()))
        selectedType = types[static_cast<usize>(picked)];
    if (!types.empty() &&
        ui.Button(Slate::Context::ID(id + ".add"), {combo.Right() + 4.0f, y, 70.0f, 22.0f}, "Add")) {
        features.push_back({selectedType.empty() ? types.front() : selectedType, {}});
        selectedFeature = static_cast<int>(features.size() - 1);
        return;
    }

    y += 24.0f;
    if (selectedFeature < 0 || selectedFeature >= static_cast<int>(features.size()) ||
        y + 22.0f > area.Bottom()) return;
    InputFeature& feature = features[static_cast<usize>(selectedFeature)];
    const Rect addParamRow{area.x, y, area.w, 22.0f};
    if (ui.Button(Slate::Context::ID(id + ".param.add"),
                  {addParamRow.Right() - 88.0f, addParamRow.y, 84.0f, 21.0f}, "+ Number")) {
        std::vector<std::string> names;
        for (const auto& param : feature.params) names.push_back(param.name);
        feature.params.push_back(Input::FeatureParam::Num(UniqueName("parameter", names), 0.0));
        return;
    }
    ui.LabelIn({addParamRow.x + 4.0f, addParamRow.y, addParamRow.w - 98.0f, addParamRow.h},
               "Parameters: " + feature.type, ui.theme().textDim);
    y += 22.0f;
    for (usize i = 0; i < feature.params.size() && y + rowHeight <= area.Bottom(); ++i) {
        Input::FeatureParam& param = feature.params[i];
        const Rect row{area.x, y, area.w, rowHeight};
        const f32 nameWidth = std::max(40.0f, row.w * 0.34f);
        const f32 buttonWidth = 28.0f;
        const f32 valueWidth = std::max(40.0f, row.w - nameWidth - buttonWidth - 8.0f);
        ui.TextField(Slate::Context::ID(id + ".param.name." + std::to_string(selectedFeature) +
                                        "." + std::to_string(i)),
                     {row.x, row.y + 1.0f, nameWidth, 22.0f}, param.name, "Name");
        const Rect value{row.x + nameWidth + 4.0f, row.y + 1.0f, valueWidth, 22.0f};
        if (param.kind == Input::FeatureParam::Kind::Number) {
            f32 number = static_cast<f32>(param.number);
            if (ui.DragFloat(Slate::Context::ID(id + ".param.number." +
                                               std::to_string(selectedFeature) + "." +
                                               std::to_string(i)), value, number))
                param.number = number;
        } else if (param.kind == Input::FeatureParam::Kind::Bool) {
            ui.Checkbox(Slate::Context::ID(id + ".param.bool." +
                                           std::to_string(selectedFeature) + "." +
                                           std::to_string(i)),
                        value, {}, param.flag);
        } else {
            ui.TextField(Slate::Context::ID(id + ".param.string." +
                                            std::to_string(selectedFeature) + "." +
                                            std::to_string(i)),
                         value, param.text);
        }
        if (ui.Button(Slate::Context::ID(id + ".param.delete." +
                                         std::to_string(selectedFeature) + "." +
                                         std::to_string(i)),
                      {row.Right() - buttonWidth, row.y + 1.0f, buttonWidth, 22.0f}, "X")) {
            feature.params.erase(feature.params.begin() + static_cast<isize>(i));
            break;
        }
        y += rowHeight;
    }
}

bool HasGroup(std::string_view groups, std::string_view expected) {
    if (expected.empty()) return true;
    usize start = 0;
    while (start <= groups.size()) {
        const usize end = groups.find(';', start);
        const std::string_view item = groups.substr(
            start, end == std::string_view::npos ? groups.size() - start : end - start);
        if (item == expected) return true;
        if (end == std::string_view::npos) break;
        start = end + 1;
    }
    return false;
}

void RegenerateIds(InputAction& action) {
    action.id = Guid::Generate();
    std::unordered_map<Guid, Guid> remap;
    for (InputBinding& binding : action.bindings) {
        const Guid previous = binding.id;
        binding.id = Guid::Generate();
        remap.emplace(previous, binding.id);
    }
    for (InputBinding& binding : action.bindings)
        if (binding.parentId.IsValid() && remap.count(binding.parentId))
            binding.parentId = remap.at(binding.parentId);
}

std::vector<std::pair<usize, usize>> BindingBlocks(const InputAction& action) {
    std::vector<std::pair<usize, usize>> blocks;
    for (usize start = 0; start < action.bindings.size();) {
        usize end = start + 1;
        if (action.bindings[start].kind == BindingKind::Composite) {
            while (end < action.bindings.size() &&
                   action.bindings[end].kind == BindingKind::CompositePart &&
                   action.bindings[end].parentId == action.bindings[start].id)
                ++end;
        }
        blocks.push_back({start, end});
        start = end;
    }
    return blocks;
}

bool MoveBindingBlock(InputAction& action, Guid id, int direction) {
    const auto blocks = BindingBlocks(action);
    for (usize i = 0; i < blocks.size(); ++i) {
        const auto [start, end] = blocks[i];
        const bool contains = std::any_of(action.bindings.begin() + static_cast<isize>(start),
                                          action.bindings.begin() + static_cast<isize>(end),
                                          [&](const InputBinding& binding) { return binding.id == id; });
        if (!contains) continue;
        if (direction < 0 && i > 0) {
            const usize previous = blocks[i - 1].first;
            std::rotate(action.bindings.begin() + static_cast<isize>(previous),
                        action.bindings.begin() + static_cast<isize>(start),
                        action.bindings.begin() + static_cast<isize>(end));
            return true;
        }
        if (direction > 0 && i + 1 < blocks.size()) {
            const usize nextEnd = blocks[i + 1].second;
            std::rotate(action.bindings.begin() + static_cast<isize>(start),
                        action.bindings.begin() + static_cast<isize>(end),
                        action.bindings.begin() + static_cast<isize>(nextEnd));
            return true;
        }
        return false;
    }
    return false;
}

std::vector<InputBinding> CopyBindingBlock(const InputAction& action, Guid id) {
    std::vector<InputBinding> copy;
    const auto blocks = BindingBlocks(action);
    for (const auto& [start, end] : blocks) {
        if (std::none_of(action.bindings.begin() + static_cast<isize>(start),
                         action.bindings.begin() + static_cast<isize>(end),
                         [&](const InputBinding& binding) { return binding.id == id; }))
            continue;
        copy.assign(action.bindings.begin() + static_cast<isize>(start),
                    action.bindings.begin() + static_cast<isize>(end));
        break;
    }
    std::unordered_map<Guid, Guid> remap;
    for (InputBinding& binding : copy) {
        const Guid previous = binding.id;
        binding.id = Guid::Generate();
        remap.emplace(previous, binding.id);
        binding.name += " Copy";
    }
    for (InputBinding& binding : copy)
        if (binding.parentId.IsValid() && remap.count(binding.parentId))
            binding.parentId = remap.at(binding.parentId);
    return copy;
}

}  // namespace

std::unique_ptr<InputMappingEditor> InputMappingEditor::Open(const std::filesystem::path& file,
                                                            std::string* error) {
    Input::LoadResult loaded = Input::LoadFromFile(file);
    if (!loaded.ok) {
        if (error) *error = loaded.error;
        return {};
    }
    return std::unique_ptr<InputMappingEditor>(
        new InputMappingEditor(file, std::move(loaded.asset)));
}

InputMappingEditor::InputMappingEditor(std::filesystem::path file, InputActionAsset asset)
    : m_file(std::move(file)),
      m_asset(std::make_shared<InputActionAsset>(std::move(asset))),
      m_savedJson(Input::SaveToJson(*m_asset)),
      m_bridge(m_devices, m_eventQueue) {
    if (m_asset->defaultActionMap.IsValid()) m_selectedMap = m_asset->defaultActionMap;
    else if (!m_asset->maps.empty()) m_selectedMap = m_asset->maps.front().id;
    if (const ActionMap* map = m_asset->FindMap(m_selectedMap); map && !map->actions.empty())
        m_selectedAction = map->actions.front().id;
}

InputMappingEditor::~InputMappingEditor() = default;

std::string InputMappingEditor::Title() const {
    const std::string name = m_asset->name.empty() ? m_file.stem().string() : m_asset->name;
    return name + (IsDirty() ? "*" : "");
}

bool InputMappingEditor::IsDirty() const {
    return Input::SaveToJson(*m_asset) != m_savedJson;
}

bool InputMappingEditor::Save(std::string* error) {
    if (!Input::SaveToFile(*m_asset, m_file, error)) return false;
    m_savedJson = Input::SaveToJson(*m_asset);
    return true;
}

void InputMappingEditor::OnInputEvent(Luma::Event& event) {
    m_bridge.OnEvent(event, Input::ProcessInputTime());
}

void InputMappingEditor::ApplyEdit(std::string label, InputActionAsset before) {
    const std::string beforeJson = Input::SaveToJson(before);
    const std::string afterJson = Input::SaveToJson(*m_asset);
    if (beforeJson == afterJson || !m_onEdit) return;
    m_onEdit(std::move(label), std::move(before), *m_asset);
}

void InputMappingEditor::EnsureRuntime() {
    const std::string current = Input::SaveToJson(*m_asset);
    if (m_runtime && current == m_runtimeJson && m_runtimeMap == m_selectedMap) return;
    m_runtime = std::make_unique<Input::InputInstance>(*m_asset, m_devices);
    if (const ActionMap* map = m_asset->FindMap(m_selectedMap))
        m_runtime->EnableMap(map->id);
    m_runtimeJson = current;
    m_runtimeMap = m_selectedMap;
}

void InputMappingEditor::StartListening() {
    Input::RebindOptions options;
    options.timeout = 10.0;
    options.analogThreshold = 0.5f;
    options.excludedControls = {"escape"};
    if (m_deviceFilter == 1) options.allowedDevices = {Input::DeviceType::Keyboard};
    else if (m_deviceFilter == 2) options.allowedDevices = {Input::DeviceType::Mouse};
    else if (m_deviceFilter == 3) options.allowedDevices = {Input::DeviceType::Gamepad};
    m_rebinding = std::make_unique<Input::RebindingOperation>(m_devices, std::move(options));
    m_rebinding->Start(Input::ProcessInputTime());
    m_statusMessage = "Listening for input...";
}

void InputMappingEditor::Draw(Slate::Context& ui, const Slate::Rect& area) {
    const InputActionAsset before = *m_asset;
    const std::string beforeJson = Input::SaveToJson(before);
    std::string editLabel = "Edit Input Actions";
    bool historyApplied = false;
    m_devices.BeginFrame();
    Input::InputEvent queuedEvent;
    while (m_eventQueue.Pop(queuedEvent)) {
        m_recentEvents.push_back(std::move(queuedEvent));
        if (m_recentEvents.size() > 64) m_recentEvents.erase(m_recentEvents.begin());
    }

    const f64 now = Input::ProcessInputTime();
    if (m_rebinding) {
        const auto status = m_rebinding->Update(now);
        if (status == Input::RebindingOperation::Status::Completed) {
            bool compatible = false;
            if (auto* map = m_asset->FindMap(m_selectedMap)) {
                if (auto* action = map->FindAction(m_selectedAction)) {
                    InputBinding* binding = action->FindBinding(m_selectedBinding);
                    const auto choices = binding
                        ? ControlChoices(*action, *binding, m_deviceFilter)
                        : ControlChoices(action->valueType, m_deviceFilter);
                    compatible = binding && binding->kind != BindingKind::Composite &&
                        std::any_of(choices.begin(), choices.end(), [&](const ControlChoice& choice) {
                            return choice.path == m_rebinding->CapturedPath();
                        });
                    if (!compatible) {
                        m_statusMessage = "Detected control is incompatible with the selected action.";
                    } else {
                        binding->pathString = m_rebinding->CapturedPath();
                        editLabel = "Rebind Input";
                    }
                }
            }
            if (compatible) {
                m_statusMessage = "Binding captured";
                m_rebinding.reset();
            } else {
                m_rebinding->Start(now);
            }
        } else if (status == Input::RebindingOperation::Status::Canceled ||
                   status == Input::RebindingOperation::Status::TimedOut) {
            m_statusMessage = status == Input::RebindingOperation::Status::TimedOut
                ? "Listen timed out" : "Listen canceled";
            m_rebinding.reset();
        }
    }

    const Slate::Theme& theme = ui.theme();
    ui.Panel(area, theme.windowBg);
    constexpr f32 toolbarHeight = 34.0f;
    const Slate::Rect toolbar{area.x, area.y, area.w, toolbarHeight};
    ui.Panel(toolbar, theme.surface1);
    f32 x = toolbar.x + 6.0f;
    auto toolIcon = [&](std::string_view key, TextureHandle icon, Slate::Icon fallback,
                        std::string_view tip, auto action) {
        const Slate::Rect button{x, toolbar.y + 4.0f, 26.0f, 26.0f};
        const u64 id = Slate::Context::ID("input.toolbar." + m_file.generic_string() +
                                         "." + std::string(key));
        if (icon) {
            if (ui.IconButton(id, button, icon)) action();
        } else if (ui.IconTextButton(id, button, fallback, {}, theme.text, false, 16.0f)) {
            action();
        }
        ui.Tooltip(id ^ 0x71u, button, tip);
        x += 26.0f + 4.0f;
    };
    toolIcon("save", m_saveIcon, Slate::Icon::Save,
             "Save\nWrite this input actions asset to disk.", [&] {
        std::string error;
        if (Save(&error)) m_statusMessage = "Saved";
        else m_statusMessage = error;
    });
    toolIcon("undo", m_undoIcon, Slate::Icon::ArrowLeft,
             "Undo\nRevert the last edit to this asset.", [&] {
        if (m_undo) { m_undo(); historyApplied = true; }
    });
    toolIcon("redo", m_redoIcon, Slate::Icon::Refresh,
             "Redo\nReapply the last undone edit.", [&] {
        if (m_redo) { m_redo(); historyApplied = true; }
    });
    const std::string status = m_statusMessage.empty()
        ? (IsDirty() ? "Unsaved changes" : "Saved") : m_statusMessage;
    ui.LabelIn({x + 4.0f, toolbar.y, std::max(80.0f, toolbar.Right() - x - 8.0f), toolbar.h},
               status, IsDirty() ? theme.warning : theme.textDim);

    const Slate::Rect content{area.x, toolbar.Bottom(), area.w, area.h - toolbarHeight};
    Slate::Rect left, rest, center, right;
    ui.SplitterV(Slate::Context::ID("input.left.split." + m_file.generic_string()),
                 content, m_leftRatio, left, rest);
    ui.SplitterV(Slate::Context::ID("input.right.split." + m_file.generic_string()),
                 rest, m_rightRatio, center, right);
    DrawMaps(ui, left);
    DrawActions(ui, center);
    DrawProperties(ui, right);

    if (!historyApplied && Input::SaveToJson(*m_asset) != beforeJson)
        ApplyEdit(std::move(editLabel), before);
}

void InputMappingEditor::DrawMaps(Slate::Context& ui, const Slate::Rect& area) {
    using Slate::Rect;
    Rect body = ui.PanelWithTitle(area, "Action Maps");
    const Rect addMapButton{area.Right() - 27.0f, area.y + 2.0f, 23.0f, 22.0f};
    if (ui.Button(Slate::Context::ID("input.map.header.add"), addMapButton, "")) {
        ActionMap& added = m_asset->AddMap(UniqueName("New Map", [&] {
            std::vector<std::string> names; for (const auto& entry : m_asset->maps) names.push_back(entry.name); return names;
        }()));
        m_selectedMap = added.id; m_selectedAction = {}; m_selectedBinding = {};
    }
    Slate::DrawAddGlyph(ui, addMapButton.Inset(6.0f, 6.0f), ui.theme().text);
    const Rect tabs{body.x + 4.0f, body.y + 3.0f, body.w - 8.0f, 26.0f};
    const f32 tabWidth = std::max(58.0f, (tabs.w - 4.0f) * 0.5f);
    if (ui.Tab(Slate::Context::ID("input.maps.tab"), {tabs.x, tabs.y, tabWidth, tabs.h},
               "Maps", !m_schemeMode)) m_schemeMode = false;
    if (ui.Tab(Slate::Context::ID("input.schemes.tab"), {tabs.x + tabWidth + 4.0f, tabs.y,
               tabs.w - tabWidth - 4.0f, tabs.h}, "Schemes", m_schemeMode)) m_schemeMode = true;

    const f32 controlsY = tabs.Bottom() + 5.0f;
    if (!m_schemeMode) {
        ui.SearchBox(Slate::Context::ID("input.maps.search." + m_file.generic_string()),
                     {body.x + 5.0f, controlsY, body.w - 10.0f, 24.0f}, m_mapSearch, "Search maps");
        f32 y = controlsY + 28.0f;
        const Rect list{body.x + 4.0f, y, body.w - 8.0f, body.Bottom() - y - 6.0f};
        const std::string query = Lower(m_mapSearch);
        const usize visibleMaps = static_cast<usize>(std::count_if(
            m_asset->maps.begin(), m_asset->maps.end(), [&](const ActionMap& map) {
                return query.empty() || Lower(map.name).find(query) != std::string::npos;
            }));
        m_mapScroll = ui.VerticalScroll(Slate::Context::ID("input.maps.scroll." + m_file.generic_string()),
                                       list, static_cast<f32>(visibleMaps) * 25.0f, m_mapScroll);
        ui.PushClip(list);
        y = list.y - m_mapScroll;
        for (const ActionMap& map : m_asset->maps) {
            if (!query.empty() && Lower(map.name).find(query) == std::string::npos) continue;
            const Rect row{list.x, y, list.w, 25.0f};
            const bool selected = map.id == m_selectedMap;
            if (ui.Selectable(Slate::Context::ID("input.map." + map.id.ToString()), row,
                              "      " + map.name, selected, Slate::Icon::None)) {
                m_selectedMap = map.id;
                m_selectedAction = map.actions.empty() ? Guid{} : map.actions.front().id;
                m_selectedBinding = {};
                m_selectedInteraction = -1;
                m_selectedProcessor = -1;
                m_selectedBindingInteraction = -1;
                m_selectedBindingProcessor = -1;
            }
            if (m_actionMapIcon) ui.Image(m_actionMapIcon, {row.x + 7.0f, row.y + 4.0f, 17.0f, 17.0f});
            const u64 mapMenu = Slate::Context::ID("input.map.context." + map.id.ToString());
            if (row.Contains(ui.mouse()) && ui.mousePressed(1)) ui.OpenPopup(mapMenu);
            const int mapChoice = ui.MenuPopup(mapMenu, row,
                std::vector<Slate::Context::MenuItem>{
                    {"Set as Default", Slate::Icon::Check},
                    {"Duplicate", Slate::Icon::Duplicate},
                    {"Delete", Slate::Icon::Trash}});
            if (mapChoice == 0) m_asset->defaultActionMap = map.id;
            if (mapChoice == 1) {
                ActionMap copy = map; copy.id = Guid::Generate(); copy.name += " Copy";
                for (auto& copiedAction : copy.actions) RegenerateIds(copiedAction);
                m_asset->maps.push_back(std::move(copy)); m_selectedMap = m_asset->maps.back().id; return;
            }
            if (mapChoice == 2) {
                const Guid remove = map.id; std::erase_if(m_asset->maps, [&](const ActionMap& m) { return m.id == remove; });
                m_asset->Normalize(); m_selectedMap = m_asset->maps.empty() ? Guid{} : m_asset->maps.front().id; return;
            }
            if (row.Contains(ui.mouse()) && ui.mousePressed(0)) m_dragMap = map.id;
            if (m_dragMap.IsValid() && ui.isMouseDown(0) && row.Contains(ui.mouse()) && map.id != m_dragMap) {
                const auto from = std::find_if(m_asset->maps.begin(), m_asset->maps.end(), [&](const ActionMap& m) { return m.id == m_dragMap; });
                const auto to = std::find_if(m_asset->maps.begin(), m_asset->maps.end(), [&](const ActionMap& m) { return m.id == map.id; });
                if (from != m_asset->maps.end() && to != m_asset->maps.end()) std::iter_swap(from, to);
                return;
            }
            if (!ui.isMouseDown(0)) m_dragMap = {};
            if (map.id == m_asset->defaultActionMap)
                ui.LabelIn({row.Right() - 22.0f, row.y, 18.0f, row.h}, "*", ui.theme().accent);
            y += 25.0f;
        }
        ui.PopClip();
        const f32 buttonsY = body.Bottom() - 86.0f;
        const f32 half = (body.w - 18.0f) * 0.5f;
        if (false && ui.Button(Slate::Context::ID("input.map.add"), {body.x + 5.0f, buttonsY, half, 24.0f}, "Add Map")) {
            ActionMap& map = m_asset->AddMap(UniqueName("New Map", [&] {
                std::vector<std::string> names;
                for (const auto& entry : m_asset->maps) names.push_back(entry.name);
                return names;
            }()));
            m_selectedMap = map.id;
            m_selectedAction = {};
            m_selectedBinding = {};
        }
        if (false && ui.Button(Slate::Context::ID("input.map.default"), {body.x + 9.0f + half, buttonsY,
                         half, 24.0f}, "Set Default") && m_selectedMap.IsValid())
            m_asset->defaultActionMap = m_selectedMap;
        if (false && ui.Button(Slate::Context::ID("input.map.duplicate"), {body.x + 5.0f, buttonsY + 28.0f,
                         half, 24.0f}, "Duplicate") && m_asset->FindMap(m_selectedMap)) {
            const ActionMap* source = m_asset->FindMap(m_selectedMap);
            ActionMap copy = *source;
            std::vector<std::string> names;
            for (const auto& entry : m_asset->maps) names.push_back(entry.name);
            copy.name = UniqueName(copy.name + " Copy", names);
            copy.id = Guid::Generate();
            for (InputAction& action : copy.actions) RegenerateIds(action);
            m_asset->maps.push_back(std::move(copy));
            m_selectedMap = m_asset->maps.back().id;
            m_selectedAction = m_asset->maps.back().actions.empty()
                ? Guid{} : m_asset->maps.back().actions.front().id;
            m_selectedBinding = {};
        }
        const f32 moveY = buttonsY + 56.0f;
        const auto selectedMap = std::find_if(m_asset->maps.begin(), m_asset->maps.end(),
            [&](const ActionMap& candidate) { return candidate.id == m_selectedMap; });
        if (selectedMap != m_asset->maps.end()) {
            const usize index = static_cast<usize>(selectedMap - m_asset->maps.begin());
            if (false && ui.Button(Slate::Context::ID("input.map.up"),
                          {body.x + 5.0f, moveY, half, 24.0f}, "Move Up") && index > 0)
                std::swap(m_asset->maps[index], m_asset->maps[index - 1]);
            if (false && ui.Button(Slate::Context::ID("input.map.down"),
                          {body.x + 9.0f + half, moveY, half, 24.0f}, "Move Down") &&
                index + 1 < m_asset->maps.size())
                std::swap(m_asset->maps[index], m_asset->maps[index + 1]);
        }
        if (false && ui.Button(Slate::Context::ID("input.map.delete"), {body.x + 9.0f + half, buttonsY + 28.0f,
                         half, 24.0f}, "Delete") && m_asset->FindMap(m_selectedMap)) {
            std::erase_if(m_asset->maps, [&](const ActionMap& map) { return map.id == m_selectedMap; });
            m_asset->Normalize();
            m_selectedMap = m_asset->maps.empty() ? Guid{} : m_asset->maps.front().id;
            const ActionMap* map = m_asset->FindMap(m_selectedMap);
            m_selectedAction = map && !map->actions.empty() ? map->actions.front().id : Guid{};
            m_selectedBinding = {};
        }
    } else {
        const Rect nameRow{body.x + 5.0f, controlsY, body.w - 10.0f, 24.0f};
        ui.SearchBox(Slate::Context::ID("input.schemes.search." + m_file.generic_string()),
                     nameRow, m_mapSearch, "Search schemes");
        f32 y = nameRow.Bottom() + 4.0f;
        const Rect list{body.x + 4.0f, y, body.w - 8.0f, body.Bottom() - y - 36.0f};
        const std::string query = Lower(m_mapSearch);
        const usize visibleSchemes = static_cast<usize>(std::count_if(
            m_asset->schemes.begin(), m_asset->schemes.end(), [&](const Input::ControlScheme& scheme) {
                return query.empty() || Lower(scheme.name).find(query) != std::string::npos;
            }));
        m_schemeScroll = ui.VerticalScroll(
            Slate::Context::ID("input.schemes.scroll." + m_file.generic_string()),
            list, static_cast<f32>(visibleSchemes) * 25.0f, m_schemeScroll);
        ui.PushClip(list);
        y = list.y - m_schemeScroll;
        for (const Input::ControlScheme& scheme : m_asset->schemes) {
            if (!m_mapSearch.empty() && Lower(scheme.name).find(Lower(m_mapSearch)) == std::string::npos) continue;
            const Rect row{list.x, y, list.w, 25.0f};
            if (ui.Selectable(Slate::Context::ID("input.scheme." + scheme.id.ToString()),
                              row, scheme.name, scheme.id == m_selectedScheme)) {
                m_selectedScheme = scheme.id;
                m_selectedMap = {};
                m_selectedAction = {};
                m_selectedBinding = {};
            }
            y += 25.0f;
        }
        ui.PopClip();
        if (ui.Button(Slate::Context::ID("input.scheme.add"),
                      {body.x + 5.0f, body.Bottom() - 30.0f, body.w - 10.0f, 24.0f}, "+ Scheme")) {
            Input::ControlScheme scheme;
            scheme.id = Guid::Generate();
            std::vector<std::string> names;
            for (const auto& entry : m_asset->schemes) names.push_back(entry.name);
            scheme.name = UniqueName("New Scheme", names);
            scheme.bindingGroup = scheme.name;
            m_asset->schemes.push_back(std::move(scheme));
            m_selectedScheme = m_asset->schemes.back().id;
        }
    }
}

void InputMappingEditor::DrawActions(Slate::Context& ui, const Slate::Rect& area) {
    using Slate::Rect;
    Rect body = ui.PanelWithTitle(area, "Actions & Bindings");
    const Rect addActionButton{area.Right() - 27.0f, area.y + 2.0f, 23.0f, 22.0f};
    const u64 addActionMenu = Slate::Context::ID("input.action.header.menu");
    if (ui.Button(addActionMenu ^ 0x51u, addActionButton, "")) ui.OpenPopup(addActionMenu);
    Slate::DrawAddGlyph(ui, addActionButton.Inset(6.0f, 6.0f), ui.theme().text);
    ActionMap* map = m_asset->FindMap(m_selectedMap);
    if (!map || m_schemeMode) {
        ui.LabelIn({body.x + 8.0f, body.y + 8.0f, body.w - 16.0f, 24.0f},
                   m_schemeMode ? "Select an action map to edit bindings." : "Select or create an action map.",
                   ui.theme().textDim);
        return;
    }
    const int headerChoice = ui.MenuPopup(addActionMenu, addActionButton,
        std::vector<Slate::Context::MenuItem>{{"Add Action", Slate::Icon::Plus}});
    if (headerChoice == 0) {
        if (InputAction* added = m_asset->AddAction(map->id, "New Action", Input::ActionType::Button,
                                                     Input::InputValueType::Bool)) {
            m_selectedAction = added->id; m_selectedBinding = {};
        }
    }
    const Rect search{body.x + 5.0f, body.y + 4.0f, body.w - 10.0f, 24.0f};
    ui.SearchBox(Slate::Context::ID("input.actions.search." + m_file.generic_string()),
                 search, m_actionSearch, "Search actions");
    const std::vector<std::string> deviceFilters{"All Devices", "Keyboard", "Mouse", "Gamepad"};
    const f32 filterY = search.Bottom() + 3.0f;
    const f32 filterW = std::max(80.0f, (body.w - 18.0f) * 0.5f);
    int filter = ui.Combo(Slate::Context::ID("input.bindings.device-filter"),
                          {body.x + 5.0f, filterY, filterW, 23.0f},
                          deviceFilters, m_deviceFilter);
    if (filter >= 0 && filter < static_cast<int>(deviceFilters.size())) m_deviceFilter = filter;
    std::vector<std::string> groups{"All Schemes"};
    for (const auto& scheme : m_asset->schemes)
        if (!scheme.bindingGroup.empty() &&
            std::find(groups.begin(), groups.end(), scheme.bindingGroup) == groups.end())
            groups.push_back(scheme.bindingGroup);
    int currentGroup = 0;
    const auto groupIt = std::find(groups.begin() + 1, groups.end(), m_bindingFilterGroup);
    if (groupIt != groups.end()) currentGroup = static_cast<int>(groupIt - groups.begin());
    const int selectedGroup = ui.Combo(Slate::Context::ID("input.bindings.scheme-filter"),
        {body.x + 10.0f + filterW, filterY, filterW, 23.0f}, groups, currentGroup);
    if (selectedGroup >= 0 && selectedGroup < static_cast<int>(groups.size()))
        m_bindingFilterGroup = selectedGroup == 0 ? std::string{} : groups[static_cast<usize>(selectedGroup)];
    const f32 buttonsY = body.Bottom();
    const f32 buttonW = std::max(52.0f, (body.w - 36.0f) / 4.0f);
    if (false && ui.Button(Slate::Context::ID("input.action.add"),
                  {body.x + 5.0f, buttonsY, buttonW, 24.0f}, "Add Action")) {
        InputAction* action = m_asset->AddAction(map->id, "New Action",
                                                 Input::ActionType::Button,
                                                 Input::InputValueType::Bool);
        if (action) {
            m_selectedAction = action->id;
            m_selectedBinding = {};
            m_selectedInteraction = -1;
            m_selectedProcessor = -1;
        }
    }
    if (false && ui.Button(Slate::Context::ID("input.binding.add"),
                  {body.x + 10.0f + buttonW, buttonsY, buttonW, 24.0f}, "Add Binding") &&
        map->FindAction(m_selectedAction)) {
        InputBinding binding;
        binding.id = Guid::Generate();
        binding.name = "New Binding";
        binding.pathString = "<Keyboard>/space";
        map->FindAction(m_selectedAction)->bindings.push_back(std::move(binding));
        m_selectedBinding = map->FindAction(m_selectedAction)->bindings.back().id;
        m_selectedBindingInteraction = -1;
        m_selectedBindingProcessor = -1;
    }
    if (false && ui.Button(Slate::Context::ID("input.composite.add"),
                  {body.x + 15.0f + buttonW * 2.0f, buttonsY, buttonW, 24.0f}, "Add 2D") &&
        map->FindAction(m_selectedAction)) {
        InputAction* action = map->FindAction(m_selectedAction);
        InputBinding composite;
        composite.id = Guid::Generate();
        composite.name = "2D Vector";
        composite.kind = BindingKind::Composite;
        composite.compositeType = "2DVector";
        const Guid parent = composite.id;
        action->bindings.push_back(std::move(composite));
        const char* partNames[] = {"up", "down", "left", "right"};
        const char* keyNames[] = {"w", "s", "a", "d"};
        for (usize partIndex = 0; partIndex < 4; ++partIndex) {
            InputBinding part;
            part.id = Guid::Generate();
            part.kind = BindingKind::CompositePart;
            part.partName = partNames[partIndex];
            part.parentId = parent;
            part.name = partNames[partIndex];
            part.pathString = std::string("<Keyboard>/") + keyNames[partIndex];
            action->bindings.push_back(std::move(part));
        }
        m_selectedBinding = parent;
    }
    if (false && ui.Button(Slate::Context::ID("input.modifier.add"),
                  {body.x + 20.0f + buttonW * 3.0f, buttonsY, buttonW, 24.0f}, "Add Modifier") &&
        map->FindAction(m_selectedAction)) {
        InputAction* action = map->FindAction(m_selectedAction);
        InputBinding composite;
        composite.id = Guid::Generate();
        composite.name = "One Modifier";
        composite.kind = BindingKind::Composite;
        composite.compositeType = "OneModifier";
        const Guid parent = composite.id;
        action->bindings.push_back(std::move(composite));
        const char* partNames[] = {"modifier", "button"};
        const char* keyNames[] = {"leftShift", "space"};
        for (usize partIndex = 0; partIndex < 2; ++partIndex) {
            InputBinding part;
            part.id = Guid::Generate();
            part.kind = BindingKind::CompositePart;
            part.partName = partNames[partIndex];
            part.parentId = parent;
            part.name = partNames[partIndex];
            part.pathString = std::string("<Keyboard>/") + keyNames[partIndex];
            action->bindings.push_back(std::move(part));
        }
        m_selectedBinding = parent;
    }

    const Rect list{body.x + 4.0f, search.Bottom() + 30.0f,
                    body.w - 8.0f, buttonsY - search.Bottom() - 34.0f};
    auto bindingVisible = [&](const InputAction& action, const InputBinding& binding) {
        if (binding.kind == BindingKind::CompositePart &&
            std::none_of(action.bindings.begin(), action.bindings.end(), [&](const InputBinding& candidate) {
                return candidate.id == binding.parentId;
            })) return false;
        if (m_deviceFilter > 0) {
            const ControlPath path = binding.Path();
            const Input::DeviceType expected = m_deviceFilter == 1 ? Input::DeviceType::Keyboard :
                m_deviceFilter == 2 ? Input::DeviceType::Mouse : Input::DeviceType::Gamepad;
            if (path.IsValid() && !path.MatchesDevice(expected)) return false;
        }
        return m_bindingFilterGroup.empty() || binding.kind == BindingKind::Composite ||
            HasGroup(binding.groups, m_bindingFilterGroup);
    };
    f32 contentHeight = 0.0f;
    for (const InputAction& action : map->actions) {
        if (!m_actionSearch.empty() && Lower(action.name).find(Lower(m_actionSearch)) == std::string::npos)
            continue;
        contentHeight += 25.0f;
        if (std::find(m_collapsedActions.begin(), m_collapsedActions.end(), action.id) != m_collapsedActions.end())
            continue;
        for (const InputBinding& binding : action.bindings)
            if (bindingVisible(action, binding)) contentHeight += 23.0f;
    }
    m_actionScroll = ui.VerticalScroll(
        Slate::Context::ID("input.actions.scroll." + m_file.generic_string()),
        list, contentHeight, m_actionScroll);
    ui.PushClip(list);
    f32 y = list.y - m_actionScroll;
    const std::string query = Lower(m_actionSearch);
    auto addBinding = [&](InputAction& target, int kind) {
        InputBinding root;
        root.id = Guid::Generate();
        if (kind == 0) { root.name = "New Binding"; root.pathString = "<Keyboard>/space"; }
        else {
            root.name = kind == 1 ? "2D Vector" : "One Modifier";
            root.kind = BindingKind::Composite;
            root.compositeType = kind == 1 ? "2DVector" : "OneModifier";
        }
        const Guid parent = root.id;
        target.bindings.push_back(std::move(root));
        if (kind != 0) {
            const char* names2D[] = {"up", "down", "left", "right"};
            const char* keys2D[] = {"w", "s", "a", "d"};
            const char* namesMod[] = {"modifier", "button"};
            const char* keysMod[] = {"leftShift", "space"};
            const usize count = kind == 1 ? 4 : 2;
            for (usize i = 0; i < count; ++i) {
                InputBinding part; part.id = Guid::Generate(); part.kind = BindingKind::CompositePart;
                part.parentId = parent; part.partName = kind == 1 ? names2D[i] : namesMod[i];
                part.name = part.partName; part.pathString = std::string("<Keyboard>/") + (kind == 1 ? keys2D[i] : keysMod[i]);
                target.bindings.push_back(std::move(part));
            }
        }
        m_selectedAction = target.id; m_selectedBinding = parent;
    };
    usize visualRow = 0;
    for (InputAction& action : map->actions) {
        if (!query.empty() && Lower(action.name).find(query) == std::string::npos) continue;
        const Rect actionRow{list.x, y, list.w, 25.0f};
        if ((visualRow++ & 1u) == 0u) ui.drawList().AddRectFilled(actionRow, ui.theme().listRowAlt);
        const bool collapsed = std::find(m_collapsedActions.begin(), m_collapsedActions.end(), action.id) !=
            m_collapsedActions.end();
        const Rect disclosure{actionRow.x + 1.0f, actionRow.y + 1.0f, 18.0f, 22.0f};
        const Rect addBindingButton{actionRow.Right() - 24.0f, actionRow.y + 1.0f, 22.0f, 22.0f};
        if (ui.Selectable(Slate::Context::ID("input.action." + action.id.ToString()),
                          {actionRow.x + 20.0f, actionRow.y, actionRow.w - 20.0f - 26.0f, actionRow.h},
                          "      " + action.name + "  " + Input::ToString(action.valueType),
                          action.id == m_selectedAction, Slate::Icon::None)) {
            m_selectedAction = action.id;
            m_selectedBinding = {};
            m_selectedInteraction = -1;
            m_selectedProcessor = -1;
            m_selectedBindingInteraction = -1;
            m_selectedBindingProcessor = -1;
        }
        std::string actionIconName = action.type == Input::ActionType::PassThrough ? "action_pass_through" :
            action.type == Input::ActionType::Value ? "action_value" : "action_button";
        const std::string loweredName = Lower(action.name);
        for (const char* named : {"move", "look", "jump", "sprint", "attack"})
            if (loweredName.find(named) != std::string::npos) actionIconName = std::string("action_") + named;
        const TextureHandle actionIcon = m_icons.count(actionIconName) ? m_icons.at(actionIconName) : m_actionIcon;
        if (actionIcon) ui.Image(actionIcon, {actionRow.x + 24.0f, actionRow.y + 4.0f, 17.0f, 17.0f});
        if (ui.Button(Slate::Context::ID("input.action.collapse." + action.id.ToString()), disclosure, "")) {
            if (collapsed) m_collapsedActions.erase(
                std::remove(m_collapsedActions.begin(), m_collapsedActions.end(), action.id),
                m_collapsedActions.end());
            else m_collapsedActions.push_back(action.id);
        }
        Slate::DrawIcon(ui, {disclosure.x + 3.0f, disclosure.y + 5.0f, 12.0f, 12.0f},
                        collapsed ? Slate::Icon::ChevronRight : Slate::Icon::ChevronDown,
                        ui.theme().textDim);
        const u64 bindingMenu = Slate::Context::ID("input.binding.add.menu." + action.id.ToString());
        if (ui.Button(bindingMenu ^ 0x71u, addBindingButton, "")) ui.OpenPopup(bindingMenu);
        Slate::DrawAddGlyph(ui, addBindingButton.Inset(6.0f, 6.0f), ui.theme().textDim);
        const int addChoice = ui.MenuPopup(bindingMenu, addBindingButton,
            std::vector<Slate::Context::MenuItem>{
                {"Add Binding", Slate::Icon::Plus},
                {"Add 2D Composite", Slate::Icon::Cube},
                {"Add Modifier Composite", Slate::Icon::Gear}});
        if (addChoice >= 0) addBinding(action, addChoice);

        const u64 actionMenu = Slate::Context::ID("input.action.context." + action.id.ToString());
        if (actionRow.Contains(ui.mouse()) && ui.mousePressed(1)) ui.OpenPopup(actionMenu);
        const int actionChoice = ui.MenuPopup(actionMenu, actionRow,
            std::vector<Slate::Context::MenuItem>{
                {"Duplicate", Slate::Icon::Duplicate},
                {"Delete", Slate::Icon::Trash}});
        if (actionChoice == 0) {
            InputAction copy = action; copy.name = UniqueName(copy.name + " Copy", [&] { std::vector<std::string> n; for (const auto& a : map->actions) n.push_back(a.name); return n; }());
            RegenerateIds(copy); m_selectedAction = copy.id; map->actions.push_back(std::move(copy)); return;
        }
        if (actionChoice == 1) {
            const Guid remove = action.id; std::erase_if(map->actions, [&](const InputAction& a) { return a.id == remove; });
            m_selectedAction = map->actions.empty() ? Guid{} : map->actions.front().id; m_selectedBinding = {}; return;
        }
        if (actionRow.Contains(ui.mouse()) && ui.mousePressed(0)) m_dragAction = action.id;
        if (m_dragAction.IsValid() && ui.isMouseDown(0) && actionRow.Contains(ui.mouse()) && action.id != m_dragAction) {
            const auto from = std::find_if(map->actions.begin(), map->actions.end(), [&](const InputAction& a) { return a.id == m_dragAction; });
            const auto to = std::find_if(map->actions.begin(), map->actions.end(), [&](const InputAction& a) { return a.id == action.id; });
            if (from != map->actions.end() && to != map->actions.end()) std::iter_swap(from, to);
            return;
        }
        if (!ui.isMouseDown(0)) m_dragAction = {};
        y += 25.0f;
        if (collapsed) continue;
        for (InputBinding& binding : action.bindings) {
            if (!bindingVisible(action, binding)) continue;
            std::string display = binding.kind == BindingKind::Composite
                ? "      " + binding.name + " (" + binding.compositeType + ")"
                : binding.kind == BindingKind::CompositePart
                    ? "      " + binding.partName + ": " + binding.pathString
                    : "      " + (binding.name.empty() ? binding.pathString : binding.name + ": " + binding.pathString);
            const Rect bindingRow{list.x + 16.0f, y, list.w - 16.0f, 23.0f};
            if ((visualRow++ & 1u) == 0u) ui.drawList().AddRectFilled({list.x, y, list.w, 23.0f}, ui.theme().listRowAlt);
            if (ui.Selectable(Slate::Context::ID("input.binding." + binding.id.ToString()),
                              bindingRow, display, binding.id == m_selectedBinding,
                              Slate::Icon::None)) {
                m_selectedAction = action.id;
                m_selectedBinding = binding.id;
                m_selectedBindingInteraction = -1;
                m_selectedBindingProcessor = -1;
                m_bindingPath = binding.pathString;
                m_bindingLabel = binding.name;
                m_bindingGroups = binding.groups;
            }
            const u64 rowMenu = Slate::Context::ID("input.binding.context." + binding.id.ToString());
            if (bindingRow.Contains(ui.mouse()) && ui.mousePressed(1)) ui.OpenPopup(rowMenu);
            const int rowChoice = ui.MenuPopup(rowMenu, bindingRow,
                std::vector<Slate::Context::MenuItem>{
                    {"Duplicate", Slate::Icon::Duplicate},
                    {"Copy", Slate::Icon::LandscapeCopyPaste},
                    {"Paste", Slate::Icon::Import},
                    {"Delete", Slate::Icon::Trash}});
            if (rowChoice == 0) { auto block = CopyBindingBlock(action, binding.id); action.bindings.insert(action.bindings.end(), block.begin(), block.end()); return; }
            if (rowChoice == 1) m_bindingClipboard = CopyBindingBlock(action, binding.id);
            if (rowChoice == 2 && !m_bindingClipboard.empty()) { auto pasted = m_bindingClipboard; for (auto& b : pasted) b.id = Guid::Generate(); action.bindings.insert(action.bindings.end(), pasted.begin(), pasted.end()); return; }
            if (rowChoice == 3) { const Guid remove = binding.id; std::erase_if(action.bindings, [&](const InputBinding& b) { return b.id == remove || b.parentId == remove; }); m_selectedBinding = {}; return; }
            if (bindingRow.Contains(ui.mouse()) && ui.mousePressed(0)) m_dragBinding = binding.id;
            if (m_dragBinding.IsValid() && ui.isMouseDown(0) && bindingRow.Contains(ui.mouse()) && binding.id != m_dragBinding) {
                const auto from = std::find_if(action.bindings.begin(), action.bindings.end(), [&](const InputBinding& b) { return b.id == m_dragBinding; });
                const auto to = std::find_if(action.bindings.begin(), action.bindings.end(), [&](const InputBinding& b) { return b.id == binding.id; });
                if (from != action.bindings.end() && to != action.bindings.end()) std::iter_swap(from, to);
                return;
            }
            if (!ui.isMouseDown(0)) m_dragBinding = {};
            const std::string iconName = binding.kind == BindingKind::Composite ? "binding_composite" : BindingIconName(binding.pathString);
            const TextureHandle icon = m_icons.count(iconName) ? m_icons.at(iconName) :
                (binding.kind == BindingKind::Composite ? m_compositeIcon : m_bindingIcon);
            if (icon) ui.Image(icon, {bindingRow.x + 7.0f, bindingRow.y + 3.0f, 17.0f, 17.0f});
            y += 23.0f;
        }
    }
    ui.PopClip();
}

void InputMappingEditor::DrawProperties(Slate::Context& ui, const Slate::Rect& area) {
    using Slate::Rect;
    Rect body = ui.PanelWithTitle(area, "Properties");
    f32 y = body.y + 4.0f;
    const f32 rowHeight = 26.0f;
    auto divider = [&] {
        // Match Inspector section separation: one theme hairline, not a
        // table/grid extending through unused panel space.
        ui.Panel({body.x, y + 2.0f, body.w, 1.0f}, ui.theme().separator);
        y += 7.0f;
    };
    auto text = [&](std::string_view label, std::string& value, std::string_view placeholder = {}) {
        const Rect row{body.x + 4.0f, y, body.w - 8.0f, rowHeight};
        const Rect field = ui.PropertyRow(row, label, std::min(105.0f, body.w * 0.38f), 22.0f);
        ui.TextField(Slate::Context::ID("input.properties." + std::string(label) + "." + m_file.generic_string()),
                     field, value, placeholder);
        y += rowHeight;
    };
    auto toggle = [&](std::string_view label, bool& value) {
        const Rect row{body.x + 4.0f, y, body.w - 8.0f, rowHeight};
        const Rect field = ui.PropertyRow(row, label, std::min(105.0f, body.w * 0.38f), 22.0f);
        ui.Checkbox(Slate::Context::ID("input.properties." + std::string(label) + "." + m_file.generic_string()),
                    field, {}, value);
        y += rowHeight;
    };

    if (m_schemeMode) {
        Input::ControlScheme* scheme = nullptr;
        for (auto& candidate : m_asset->schemes)
            if (candidate.id == m_selectedScheme) { scheme = &candidate; break; }
        if (!scheme) {
            ui.LabelIn({body.x + 6.0f, y, body.w - 12.0f, 24.0f}, "Select or create a control scheme.", ui.theme().textDim);
            return;
        }
        if (m_nameSchemeId != scheme->id) {
            m_nameSchemeId = scheme->id;
            m_schemeName = scheme->name;
        }
        m_schemeGroup = scheme->bindingGroup;
        text("Name", m_schemeName);
        text("Binding Group", m_schemeGroup);
        const bool duplicateSchemeName = std::any_of(
            m_asset->schemes.begin(), m_asset->schemes.end(), [&](const Input::ControlScheme& candidate) {
                return candidate.id != scheme->id && candidate.name == m_schemeName;
            });
        if (!duplicateSchemeName) scheme->name = m_schemeName;
        else {
            ui.LabelIn({body.x + 8.0f, y, body.w - 16.0f, 20.0f},
                       "Another scheme already uses this name.", ui.theme().warning);
            y += 20.0f;
        }
        scheme->bindingGroup = m_schemeGroup;
        const Rect deviceHeader{body.x + 6.0f, y + 3.0f, body.w - 12.0f, 23.0f};
        ui.Heading(deviceHeader, "Required Devices", ui.theme().text);
        y += 28.0f;
        for (usize i = 0; i < scheme->devices.size() && y + 26.0f < body.Bottom(); ++i) {
            auto& device = scheme->devices[i];
            const Rect row{body.x + 5.0f, y, body.w - 10.0f, 24.0f};
            ui.LabelIn({row.x, row.y, row.w - 106.0f, row.h},
                       std::string(Input::ToString(device.type)) + (device.optional ? " (optional)" : ""),
                       ui.theme().text);
            bool optional = device.optional;
            if (ui.Checkbox(Slate::Context::ID("input.scheme.optional." + std::to_string(i)),
                            {row.Right() - 98.0f, row.y + 3.0f, 66.0f, 18.0f}, "Optional", optional))
                device.optional = optional;
            if (ui.Button(Slate::Context::ID("input.scheme.device.remove." + std::to_string(i)),
                          {row.Right() - 28.0f, row.y + 1.0f, 26.0f, 22.0f}, "X")) {
                scheme->devices.erase(scheme->devices.begin() + static_cast<isize>(i));
                break;
            }
            y += 25.0f;
        }
        const std::vector<std::string> devices{"Keyboard", "Mouse", "Gamepad"};
        int selected = std::clamp(m_schemeDeviceFilter, 0, 2);
        selected = ui.Combo(Slate::Context::ID("input.scheme.device.type"),
                            {body.x + 5.0f, y, body.w - 10.0f, 23.0f}, devices, selected);
        if (selected >= 0 && selected < static_cast<int>(devices.size())) m_schemeDeviceFilter = selected;
        y += 26.0f;
        const f32 half = (body.w - 16.0f) * 0.5f;
        const int schemeDevice = m_schemeDeviceFilter;
        if (ui.Button(Slate::Context::ID("input.scheme.add.required"),
                      {body.x + 5.0f, y, half, 24.0f}, "+ Required")) {
            const auto type = schemeDevice == 0 ? Input::DeviceType::Keyboard :
                              schemeDevice == 1 ? Input::DeviceType::Mouse : Input::DeviceType::Gamepad;
            scheme->devices.push_back({type, {}, false});
        }
        if (ui.Button(Slate::Context::ID("input.scheme.add.optional"),
                      {body.x + 10.0f + half, y, half, 24.0f}, "+ Optional")) {
            const auto type = schemeDevice == 0 ? Input::DeviceType::Keyboard :
                              schemeDevice == 1 ? Input::DeviceType::Mouse : Input::DeviceType::Gamepad;
            scheme->devices.push_back({type, {}, true});
        }
        y += 28.0f;
        if (ui.Button(Slate::Context::ID("input.scheme.delete"),
                      {body.x + 10.0f + half, y, half, 24.0f}, "Delete Scheme")) {
            std::erase_if(m_asset->schemes, [&](const auto& entry) { return entry.id == m_selectedScheme; });
            m_selectedScheme = {};
            return;
        }
        if (ui.Button(Slate::Context::ID("input.scheme.duplicate"),
                      {body.x + 5.0f, y, half, 24.0f}, "Duplicate Scheme")) {
            Input::ControlScheme copy = *scheme;
            std::vector<std::string> names;
            for (const auto& candidate : m_asset->schemes) names.push_back(candidate.name);
            copy.id = Guid::Generate();
            copy.name = UniqueName(copy.name + " Copy", names);
            m_asset->schemes.push_back(std::move(copy));
            m_selectedScheme = m_asset->schemes.back().id;
            return;
        }
        return;
    }

    ActionMap* map = m_asset->FindMap(m_selectedMap);
    if (!map) return;
    if (m_nameMapId != map->id) {
        m_nameMapId = map->id;
        m_mapName = map->name;
    }
    text("Action Map", m_mapName);
    const bool duplicateMapName = std::any_of(m_asset->maps.begin(), m_asset->maps.end(), [&](const auto& candidate) {
        return candidate.id != map->id && candidate.name == m_mapName;
    });
    if (!duplicateMapName) map->name = m_mapName;
    else {
        ui.LabelIn({body.x + 8.0f, y, body.w - 16.0f, 22.0f},
                   "Another map already uses this name.", ui.theme().warning);
        y += 20.0f;
    }
    divider();
    const Rect mapOptions{body.x + 5.0f, y, body.w - 10.0f, 24.0f};
    const u64 mapOptionsId = Slate::Context::ID("input.map.options." + m_file.generic_string());
    if (ui.Button(Slate::Context::ID("input.map.options.open." + m_file.generic_string()),
                  mapOptions, "Action Map Options"))
        ui.OpenPopup(mapOptionsId);
    const std::vector<Slate::Context::MenuItem> mapOptionsItems{
        {"Set as Default", Slate::Icon::Check, true, true},
        {"Duplicate Map", Slate::Icon::Duplicate},
        {"Delete Map", Slate::Icon::Trash}
    };
    const int mapOption = ui.MenuPopup(mapOptionsId, mapOptions, mapOptionsItems);
    if (mapOption == 0) {
        m_asset->defaultActionMap = map->id;
    } else if (mapOption == 1) {
        ActionMap copy = *map;
        std::vector<std::string> names;
        for (const auto& entry : m_asset->maps) names.push_back(entry.name);
        copy.name = UniqueName(copy.name + " Copy", names);
        copy.id = Guid::Generate();
        for (InputAction& copiedAction : copy.actions) RegenerateIds(copiedAction);
        m_asset->maps.push_back(std::move(copy));
        m_selectedMap = m_asset->maps.back().id;
        m_selectedAction = m_asset->maps.back().actions.empty()
            ? Guid{} : m_asset->maps.back().actions.front().id;
        m_selectedBinding = {};
        return;
    } else if (mapOption == 2) {
        const Guid deletedMap = map->id;
        std::erase_if(m_asset->maps, [&](const ActionMap& candidate) {
            return candidate.id == deletedMap;
        });
        m_asset->Normalize();
        m_selectedMap = m_asset->maps.empty() ? Guid{} : m_asset->maps.front().id;
        const ActionMap* selected = m_asset->FindMap(m_selectedMap);
        m_selectedAction = selected && !selected->actions.empty()
            ? selected->actions.front().id : Guid{};
        m_selectedBinding = {};
        return;
    }
    y += 28.0f;
    if (m_selectedBinding.IsValid()) {
        divider();
        InputAction* action = map->FindAction(m_selectedAction);
        InputBinding* binding = action ? action->FindBinding(m_selectedBinding) : nullptr;
        if (!binding) return;
        m_bindingLabel = binding->name;
        m_bindingPath = binding->pathString;
        m_bindingGroups = binding->groups;
        text("Label", m_bindingLabel);
        text("Binding Group", m_bindingGroups);
        binding->name = m_bindingLabel;
        binding->groups = m_bindingGroups;
        toggle("Enabled", binding->enabled);
        if (binding->kind == BindingKind::Composite) {
            std::string compositeType = binding->compositeType;
            text("Composite Type", compositeType);
            binding->compositeType = compositeType;
        } else {
            if (binding->kind == BindingKind::CompositePart)
                text("Composite Part", binding->partName);
            text("Control Path", m_bindingPath);
            binding->pathString = m_bindingPath;

            const std::vector<std::string> devices{"All Devices", "Keyboard", "Mouse", "Gamepad"};
            int selectedDevice = std::clamp(m_deviceFilter, 0, static_cast<int>(devices.size()) - 1);
            const Rect deviceRow{body.x + 4.0f, y, body.w - 8.0f, rowHeight};
            const Rect field = ui.PropertyRow(deviceRow, "Device", std::min(105.0f, body.w * 0.38f), 22.0f);
            const int chosen = ui.Combo(Slate::Context::ID("input.properties.control-device"),
                                        field, devices, selectedDevice);
            if (chosen >= 0 && chosen < static_cast<int>(devices.size())) m_deviceFilter = chosen;
            y += rowHeight;
            const std::vector<ControlChoice> choices = ControlChoices(*action, *binding, m_deviceFilter);
            std::vector<std::string> controlLabels;
            std::vector<std::string> controlPaths;
            for (const auto& choice : choices) {
                const std::string label = choice.device + " / " + choice.category + " / " + choice.label;
                if (!m_controlSearch.empty() &&
                    Lower(label).find(Lower(m_controlSearch)) == std::string::npos &&
                    Lower(choice.path).find(Lower(m_controlSearch)) == std::string::npos) continue;
                controlLabels.push_back(label);
                controlPaths.push_back(choice.path);
            }
            ui.SearchBox(Slate::Context::ID("input.control.search." + m_file.generic_string()),
                         {body.x + 5.0f, y, body.w - 10.0f, 23.0f}, m_controlSearch, "Filter controls");
            y += 26.0f;
            const Rect pickerRow{body.x + 4.0f, y, body.w - 8.0f, rowHeight};
            const Rect pickerField = ui.PropertyRow(pickerRow, "Control", std::min(105.0f, body.w * 0.38f), 22.0f);
            const auto currentPath = std::find(controlPaths.begin(), controlPaths.end(), binding->pathString);
            const int currentControl = currentPath == controlPaths.end() ? 0 :
                static_cast<int>(currentPath - controlPaths.begin());
            const int selectedControl = controlLabels.empty() ? -1 :
                ui.Combo(Slate::Context::ID("input.control.picker"), pickerField,
                         controlLabels, currentControl);
            if (selectedControl >= 0 && selectedControl < static_cast<int>(controlPaths.size())) {
                binding->pathString = controlPaths[static_cast<usize>(selectedControl)];
                m_bindingPath = binding->pathString;
            }
            const ControlPath parsedPath = binding->Path();
            const auto compatibleChoices = ControlChoices(*action, *binding, 0);
            const bool pathKnown = std::any_of(compatibleChoices.begin(), compatibleChoices.end(),
                [&](const ControlChoice& choice) { return choice.path == binding->pathString; });
            if (!binding->pathString.empty() && !parsedPath.IsValid())
                ui.LabelIn({body.x + 7.0f, y + rowHeight, body.w - 14.0f, 20.0f},
                           "Invalid control path.", ui.theme().warning);
            else if (!binding->pathString.empty() && !pathKnown)
                ui.LabelIn({body.x + 7.0f, y + rowHeight, body.w - 14.0f, 20.0f},
                           "Unknown or incompatible control path.", ui.theme().warning);
            y += rowHeight + ((!binding->pathString.empty() && !pathKnown) ? 20.0f : 0.0f);

            const auto conflicts = Input::DetectConflicts(*m_asset);
            const auto conflict = std::find_if(conflicts.begin(), conflicts.end(),
                [&](const Input::BindingConflict& entry) {
                    return entry.bindingA == binding->id || entry.bindingB == binding->id;
                });
            if (conflict != conflicts.end()) {
                ui.LabelIn({body.x + 7.0f, y, body.w - 14.0f, 20.0f},
                           "Conflict with action: " +
                               (conflict->bindingA == binding->id ? conflict->actionBName : conflict->actionAName),
                           ui.theme().warning);
                y += 20.0f;
            }

            if (m_rebinding) {
                const f32 halfListen = (body.w - 16.0f) * 0.5f;
                ui.Button(Slate::Context::ID("input.binding.listen.state"),
                          {body.x + 5.0f, y, halfListen, 24.0f}, "Listening...");
                if (ui.Button(Slate::Context::ID("input.binding.listen.cancel"),
                              {body.x + 10.0f + halfListen, y, halfListen, 24.0f}, "Cancel")) {
                    m_rebinding->Cancel();
                    m_rebinding.reset();
                    m_statusMessage = "Listen canceled";
                }
            } else if (ui.Button(Slate::Context::ID("input.binding.listen"),
                                 {body.x + 5.0f, y, body.w - 10.0f, 24.0f}, "Listen for Input")) {
                StartListening();
            }
            y += 27.0f;
            if (m_rebinding) {
                ui.LabelIn({body.x + 7.0f, y, body.w - 14.0f, 22.0f},
                           "Press a compatible control. Times out after 10 seconds.",
                           ui.theme().warning);
                y += 24.0f;
            }
        }
        const f32 featureTop = y;
        const f32 half = (body.w - 16.0f) * 0.5f;
        if (false && ui.Button(Slate::Context::ID("input.binding.duplicate"),
                      {body.x + 5.0f, y, half, 24.0f}, "Duplicate") && action) {
            std::vector<InputBinding> block = CopyBindingBlock(*action, binding->id);
            if (!block.empty()) {
                const Guid copiedId = block.front().id;
                const auto blocks = BindingBlocks(*action);
                usize insertion = action->bindings.size();
                for (const auto& range : blocks)
                    if (range.first <= static_cast<usize>(binding - action->bindings.data()) &&
                        static_cast<usize>(binding - action->bindings.data()) < range.second) {
                        insertion = range.second;
                        break;
                    }
                action->bindings.insert(action->bindings.begin() + static_cast<isize>(insertion),
                                        block.begin(), block.end());
                m_selectedBinding = copiedId;
                return;
            }
        }
        if (false && ui.Button(Slate::Context::ID("input.binding.delete"),
                      {body.x + 10.0f + half, y, half, 24.0f}, "Delete") && action) {
            const auto selected = std::find_if(action->bindings.begin(), action->bindings.end(),
                [&](const InputBinding& candidate) { return candidate.id == binding->id; });
            if (selected != action->bindings.end()) {
                if (selected->kind == BindingKind::Composite) {
                    const Guid parent = selected->id;
                    action->bindings.erase(std::remove_if(selected, action->bindings.end(),
                        [&](const InputBinding& candidate) {
                            return candidate.id == parent ||
                                (candidate.kind == BindingKind::CompositePart && candidate.parentId == parent);
                        }), action->bindings.end());
                } else {
                    action->bindings.erase(selected);
                }
                m_selectedBinding = {};
                return;
            }
        }
        y += 28.0f;
        if (false && ui.Button(Slate::Context::ID("input.binding.up"),
                      {body.x + 5.0f, y, half, 24.0f}, "Move Up") && action) {
            MoveBindingBlock(*action, binding->id, -1);
            return;
        }
        if (false && ui.Button(Slate::Context::ID("input.binding.down"),
                      {body.x + 10.0f + half, y, half, 24.0f}, "Move Down") && action) {
            MoveBindingBlock(*action, binding->id, 1);
            return;
        }
        y += 28.0f;
        if (false && ui.Button(Slate::Context::ID("input.binding.copy"),
                      {body.x + 5.0f, y, half, 24.0f}, "Copy") && action)
            m_bindingClipboard = CopyBindingBlock(*action, binding->id);
        if (false && ui.Button(Slate::Context::ID("input.binding.paste"),
                      {body.x + 10.0f + half, y, half, 24.0f}, "Paste") &&
            action && !m_bindingClipboard.empty()) {
            std::vector<InputBinding> pasted = m_bindingClipboard;
            std::unordered_map<Guid, Guid> remap;
            for (InputBinding& entry : pasted) {
                const Guid previous = entry.id;
                entry.id = Guid::Generate();
                remap.emplace(previous, entry.id);
            }
            for (InputBinding& entry : pasted)
                if (entry.parentId.IsValid() && remap.count(entry.parentId))
                    entry.parentId = remap.at(entry.parentId);
            const Guid pastedId = pasted.front().id;
            const auto blocks = BindingBlocks(*action);
            usize insertion = action->bindings.size();
            const usize selectedIndex = static_cast<usize>(binding - action->bindings.data());
            for (const auto& range : blocks) {
                if (range.first <= selectedIndex && selectedIndex < range.second) {
                    insertion = range.second;
                    break;
                }
            }
            action->bindings.insert(action->bindings.begin() + static_cast<isize>(insertion),
                                    pasted.begin(), pasted.end());
            m_selectedBinding = pastedId;
            return;
        }
        y += 28.0f;
        y = featureTop;
        const auto interactions = Input::Interactions().Types();
        const auto processors = Input::Processors().Names();
        const f32 featureHeight = 82.0f;
        if (!interactions.empty()) {
            if (std::find(interactions.begin(), interactions.end(), m_bindingInteractionType) == interactions.end())
                m_bindingInteractionType = interactions.front();
            ui.LabelIn({body.x + 6.0f, y, body.w - 12.0f, 19.0f}, "Binding Interactions", ui.theme().textDim);
            AddFeatureRow(ui, {body.x + 4.0f, y + 19.0f, body.w - 8.0f, featureHeight - 19.0f},
                          "input.binding.interactions", binding->interactions, m_bindingInteractionType,
                          interactions, m_selectedBindingInteraction);
        }
        y += featureHeight;
        if (!processors.empty()) {
            if (std::find(processors.begin(), processors.end(), m_bindingProcessorType) == processors.end())
                m_bindingProcessorType = processors.front();
            ui.LabelIn({body.x + 6.0f, y, body.w - 12.0f, 19.0f}, "Binding Processors", ui.theme().textDim);
            AddFeatureRow(ui, {body.x + 4.0f, y + 19.0f, body.w - 8.0f,
                               std::max(35.0f, body.Bottom() - y - 20.0f)},
                          "input.binding.processors", binding->processors, m_bindingProcessorType,
                          processors, m_selectedBindingProcessor);
        }
        return;
    }

    InputAction* action = map->FindAction(m_selectedAction);
    if (!action) return;
    if (m_nameActionId != action->id) {
        m_nameActionId = action->id;
        m_actionName = action->name;
    }
    text("Name", m_actionName);
    const bool duplicateName = std::any_of(map->actions.begin(), map->actions.end(), [&](const auto& candidate) {
        return candidate.id != action->id && candidate.name == m_actionName;
    });
    if (!duplicateName) action->name = m_actionName;
    else {
        ui.LabelIn({body.x + 8.0f, y, body.w - 16.0f, 22.0f},
                   "Another action already uses this name.", ui.theme().warning);
        y += 20.0f;
    }

    const Rect actionOptions{body.x + 5.0f, y, body.w - 10.0f, 24.0f};
    const u64 actionOptionsId = Slate::Context::ID("input.action.options." + m_file.generic_string());
    if (ui.Button(Slate::Context::ID("input.action.options.open." + m_file.generic_string()),
                  actionOptions, "Action Options"))
        ui.OpenPopup(actionOptionsId);
    const std::vector<Slate::Context::MenuItem> actionOptionsItems{
        {"Duplicate Action", Slate::Icon::Duplicate},
        {"Delete Action", Slate::Icon::Trash}
    };
    const int actionOption = ui.MenuPopup(actionOptionsId, actionOptions, actionOptionsItems);
    if (actionOption == 0) {
        const auto current = std::find_if(map->actions.begin(), map->actions.end(),
            [&](const InputAction& candidate) { return candidate.id == action->id; });
        if (current != map->actions.end()) {
            InputAction copy = *current;
            std::vector<std::string> names;
            for (const auto& candidate : map->actions) names.push_back(candidate.name);
            copy.name = UniqueName(copy.name + " Copy", names);
            RegenerateIds(copy);
            m_selectedAction = copy.id;
            map->actions.insert(std::next(current), std::move(copy));
            m_selectedBinding = {};
        }
        return;
    }
    if (actionOption == 1) {
        const auto current = std::find_if(map->actions.begin(), map->actions.end(),
            [&](const InputAction& candidate) { return candidate.id == action->id; });
        if (current != map->actions.end()) {
            const usize index = static_cast<usize>(current - map->actions.begin());
            map->actions.erase(current);
            m_selectedAction = map->actions.empty() ? Guid{} :
                map->actions[std::min(index, map->actions.size() - 1)].id;
            m_selectedBinding = {};
        }
        return;
    }
    y += 28.0f;

    const std::vector<std::string> actionTypes{"Button", "Value", "PassThrough"};
    const std::vector<std::string> valueTypes{"Bool", "Float", "Vector2", "Vector3"};
    auto combo = [&](std::string_view label, const std::vector<std::string>& options, int current) {
        const Rect row{body.x + 4.0f, y, body.w - 8.0f, rowHeight};
        const Rect field = ui.PropertyRow(row, label, std::min(105.0f, body.w * 0.38f), 22.0f);
        const int chosen = ui.Combo(Slate::Context::ID("input.properties.combo." + std::string(label)),
                                   field, options, current);
        y += rowHeight;
        return chosen;
    };
    int actionType = static_cast<int>(action->type);
    actionType = combo("Action Type", actionTypes, actionType);
    if (actionType >= 0 && actionType < static_cast<int>(actionTypes.size()))
        action->type = static_cast<Input::ActionType>(actionType);
    int valueType = static_cast<int>(action->valueType) - 1;
    valueType = combo("Value Type", valueTypes, valueType);
    if (valueType >= 0 && valueType < static_cast<int>(valueTypes.size()))
        action->valueType = static_cast<Input::InputValueType>(valueType + 1);
    toggle("Enabled by Default", action->enabledByDefault);
    toggle("Initial State Check", action->initialStateCheck);

    const f32 operationY = y + 3.0f;
    const f32 half = (body.w - 16.0f) * 0.5f;
    if (false && ui.Button(Slate::Context::ID("input.action.duplicate"),
                  {body.x + 5.0f, operationY, half, 24.0f}, "Duplicate")) {
        const auto current = std::find_if(map->actions.begin(), map->actions.end(),
            [&](const InputAction& candidate) { return candidate.id == action->id; });
        if (current != map->actions.end()) {
            InputAction copy = *current;
            std::vector<std::string> names;
            for (const auto& candidate : map->actions) names.push_back(candidate.name);
            copy.name = UniqueName(copy.name + " Copy", names);
            RegenerateIds(copy);
            const Guid copiedId = copy.id;
            map->actions.insert(std::next(current), std::move(copy));
            m_selectedAction = copiedId;
            m_selectedBinding = {};
        }
        return;
    }
    if (false && ui.Button(Slate::Context::ID("input.action.delete"),
                  {body.x + 10.0f + half, operationY, half, 24.0f}, "Delete")) {
        const auto current = std::find_if(map->actions.begin(), map->actions.end(),
            [&](const InputAction& candidate) { return candidate.id == action->id; });
        if (current != map->actions.end()) {
            const usize index = static_cast<usize>(current - map->actions.begin());
            map->actions.erase(current);
            m_selectedAction = map->actions.empty() ? Guid{} :
                map->actions[std::min(index, map->actions.size() - 1)].id;
            m_selectedBinding = {};
        }
        return;
    }
    const auto actionIt = std::find_if(map->actions.begin(), map->actions.end(),
        [&](const InputAction& candidate) { return candidate.id == action->id; });
    if (actionIt != map->actions.end()) {
        const usize index = static_cast<usize>(actionIt - map->actions.begin());
        if (false && ui.Button(Slate::Context::ID("input.action.up"),
                      {body.x + 5.0f, operationY + 28.0f, half, 24.0f}, "Move Up") && index > 0) {
            std::swap(map->actions[index], map->actions[index - 1]);
            return;
        }
        if (false && ui.Button(Slate::Context::ID("input.action.down"),
                      {body.x + 10.0f + half, operationY + 28.0f, half, 24.0f}, "Move Down") &&
            index + 1 < map->actions.size()) {
            std::swap(map->actions[index], map->actions[index + 1]);
            return;
        }
    }
    y = operationY + 4.0f;
    const f32 featureHeight = 82.0f;
    const Rect interactionsArea{body.x + 4.0f, y, body.w - 8.0f, featureHeight};
    ui.LabelIn({interactionsArea.x + 2.0f, interactionsArea.y, interactionsArea.w - 4.0f, 20.0f},
               "Interactions", ui.theme().textDim);
    const std::vector<std::string> interactions = Input::Interactions().Types();
    if (!interactions.empty()) {
        if (std::find(interactions.begin(), interactions.end(), m_actionInteractionType) == interactions.end())
            m_actionInteractionType = interactions.front();
        AddFeatureRow(ui, {interactionsArea.x, interactionsArea.y + 20.0f, interactionsArea.w,
                           featureHeight - 20.0f}, "input.action.interactions",
                     action->interactions, m_actionInteractionType, interactions, m_selectedInteraction);
    }
    y += featureHeight + 4.0f;
    const Rect processors{body.x + 4.0f, y, body.w - 8.0f,
                          std::max(35.0f, body.Bottom() - y - 4.0f)};
    ui.LabelIn({processors.x + 2.0f, processors.y, processors.w - 4.0f, 20.0f},
               "Processors", ui.theme().textDim);
    const std::vector<std::string> processorTypes = Input::Processors().Names();
    if (!processorTypes.empty()) {
        if (std::find(processorTypes.begin(), processorTypes.end(), m_actionProcessorType) == processorTypes.end())
            m_actionProcessorType = processorTypes.front();
        AddFeatureRow(ui, {processors.x, processors.y + 20.0f, processors.w,
                           std::max(35.0f, processors.h - 20.0f)}, "input.action.processors",
                     action->processors, m_actionProcessorType, processorTypes, m_selectedProcessor);
    }
}

void InputMappingEditor::DrawDebugger(Slate::Context& ui, const Slate::Rect& area) {
    using Slate::Rect;
    Rect body = ui.PanelWithTitle(area, "Input Debugger");
    const auto connected = m_devices.ConnectedDevices();
    std::ostringstream summary;
    summary << "Devices: " << connected.size()
            << "    Event queue: " << m_eventQueue.Size() << '/' << m_eventQueue.Capacity()
            << "    Peak: " << m_eventQueue.PeakSize()
            << "    Dropped: " << m_eventQueue.OverflowCount();
    ui.LabelIn({body.x + 6.0f, body.y + 2.0f, body.w - 12.0f, 20.0f},
               summary.str(), ui.theme().textDim);
    const f32 columnGap = 10.0f;
    const f32 columnW = std::max(120.0f, (body.w - columnGap - 14.0f) * 0.5f);
    const Rect left{body.x + 6.0f, body.y + 24.0f, columnW, body.Bottom() - body.y - 28.0f};
    const Rect right{left.Right() + columnGap, left.y, std::max(80.0f, body.Right() - left.Right() - columnGap - 6.0f), left.h};
    std::vector<std::string> deviceNames;
    for (const InputDevice* device : connected) {
        deviceNames.push_back("ID " + std::to_string(static_cast<u32>(device->Id())) + " - " +
                             device->LayoutName() + " - " + device->DisplayName());
    }
    if (!deviceNames.empty()) {
        m_debugDevice = std::clamp(m_debugDevice, 0, static_cast<int>(deviceNames.size()) - 1);
        m_debugDevice = ui.Combo(Slate::Context::ID("input.debug.device"),
                                 {left.x, left.y, left.w, 22.0f}, deviceNames, m_debugDevice);
        if (m_debugDevice < 0 || m_debugDevice >= static_cast<int>(deviceNames.size()))
            m_debugDevice = 0;
        const InputDevice* device = connected[static_cast<usize>(m_debugDevice)];
        ui.SearchBox(Slate::Context::ID("input.debug.controls.search"),
                     {left.x, left.y + 25.0f, left.w, 22.0f}, m_debugControlSearch,
                     "Filter controls");
        f32 y = left.y + 50.0f;
        const f32 rowHeight = 18.0f;
        for (const InputControl& control : device->Controls()) {
            if (!m_debugControlSearch.empty() &&
                Lower(control.displayName).find(Lower(m_debugControlSearch)) == std::string::npos &&
                Lower(control.name).find(Lower(m_debugControlSearch)) == std::string::npos) continue;
            if (y + rowHeight > left.Bottom()) break;
            ui.LabelIn({left.x + 2.0f, y, left.w * 0.55f, rowHeight},
                       control.displayName, ui.theme().text);
            ui.LabelIn({left.x + left.w * 0.56f, y, left.w * 0.43f, rowHeight},
                       ValueText(device->Read(control.index)), ui.theme().textDim);
            y += rowHeight;
        }
    } else {
        ui.LabelIn({left.x, left.y, left.w, 22.0f}, "No connected input devices.", ui.theme().textDim);
    }

    ui.LabelIn({right.x, right.y, right.w, 20.0f}, "Recent Events", ui.theme().textDim);
    const f32 lineH = 19.0f;
    f32 y = right.y + 21.0f;
    const usize start = m_recentEvents.size() > 4 ? m_recentEvents.size() - 4 : 0;
    for (usize i = start; i < m_recentEvents.size() && y + lineH <= right.Bottom(); ++i) {
        const auto& event = m_recentEvents[i];
        const InputDevice* device = m_devices.Find(event.device);
        std::string label = Input::ToString(event.type);
        if (device) {
            const InputControl* control = device->ControlAt(event.control);
            label += " / " + device->DisplayName();
            if (control) label += " / " + control->displayName;
            label += " = " + ValueText(event.value);
        }
        ui.LabelIn({right.x + 2.0f, y, right.w - 4.0f, lineH}, label, ui.theme().text);
        y += lineH;
    }
    if (m_liveTesting && m_runtime) {
        const ActionMap* map = m_asset->FindMap(m_selectedMap);
        const InputAction* action = map ? map->FindAction(m_selectedAction) : nullptr;
        if (action && y + lineH <= right.Bottom()) {
            const std::string value = ValueText(m_runtime->ReadValue(map->name, action->name));
            const std::string phase = PhaseText(m_runtime->GetPhase(map->name, action->name));
            const Input::DeviceId trigger = m_runtime->GetTriggeringDevice(map->name, action->name);
            const InputDevice* device = m_devices.Find(trigger);
            const std::string deviceName = device
                ? std::string(" / ") + device->LayoutName() + " #" +
                    std::to_string(static_cast<u32>(trigger))
                : " / no device";
            const f64 duration = m_runtime->GetDuration(map->name, action->name);
            ui.LabelIn({right.x + 2.0f, y, right.w - 4.0f, lineH},
                       map->name + "/" + action->name + ": " + value + "  [" + phase +
                           "] " + deviceName + "  " + std::to_string(duration) + "s",
                       ui.theme().accent);
        }
    }
}

}  // namespace Luma::InputEditor


