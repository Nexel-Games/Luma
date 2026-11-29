#include "AnimationBlueprintEditor.h"

#include <algorithm>
#include <cmath>
#include <string>

#include "Luma/Scene/AnimationGraph.h"
#include "Luma/Slate/Icons.h"

namespace Luma {
void AnimationBlueprintEditor::DrawFloating(Slate::Context&) {}

void AnimationBlueprintEditor::DrawVariables(Slate::Context& ui, const Slate::Rect& area) {
    const auto& theme = ui.theme();
    ui.Panel(area, theme.panelBg);
    ui.Heading({area.x + 10.0f, area.y + 8.0f, area.w - 20.0f, 22.0f},
               "Variables", theme.text);

    const Slate::Rect addBoolean{area.x + 8.0f, area.y + 34.0f,
                                 std::max(72.0f, (area.w - 22.0f) * 0.5f), 25.0f};
    const Slate::Rect addFloat{addBoolean.Right() + 6.0f, addBoolean.y,
                               std::max(62.0f, area.Right() - addBoolean.Right() - 14.0f), 25.0f};
    auto addVariable = [&](AnimationVariableType type, std::string base) {
        std::string name = std::move(base);
        for (u32 suffix = 1; m_document.FindVariable(name); ++suffix)
            name = (type == AnimationVariableType::Boolean ? "bNewVariable_" : "NewFloat_") +
                   std::to_string(suffix);
        m_controller.Transact("Add Animation Variable", [&] { m_document.AddVariable(name, type); });
        m_dirty = true;
    };
    if (ui.Button(Slate::Context::ID("labg.variables.add-bool." + m_assetPath),
                  addBoolean, "+ Boolean"))
        addVariable(AnimationVariableType::Boolean, "bNewVariable");
    if (ui.Button(Slate::Context::ID("labg.variables.add-float." + m_assetPath),
                  addFloat, "+ Float"))
        addVariable(AnimationVariableType::Float, "NewFloat");

    const Slate::Rect body{area.x + 4.0f, area.y + 65.0f, std::max(0.0f, area.w - 10.0f),
                           std::max(0.0f, area.h - 70.0f)};
    constexpr f32 rowHeight = 62.0f;
    const f32 contentHeight = std::max(body.h,
        static_cast<f32>(m_document.Variables().size()) * rowHeight + 4.0f);
    m_variableScroll = ui.VerticalScroll(
        Slate::Context::ID("labg.variables.scroll." + m_assetPath), body,
        contentHeight, m_variableScroll);
    ui.PushClip(body);
    f32 y = body.y + 2.0f - m_variableScroll;
    for (const auto& variable : m_document.Variables()) {
        const Slate::Rect row{body.x + 2.0f, y, std::max(0.0f, body.w - 10.0f), 56.0f};
        ui.PanelRoundedBordered(row, theme.surface2, theme.outline,
                                theme.radius.sm, theme.border.hairline);
        const Slate::Rect dragHandle{row.x + 4.0f, row.y + 5.0f, 20.0f, 46.0f};
        ui.LabelIn(dragHandle, "::", theme.textDim, Slate::Align::Center);
        Slate::DragPayload payload;
        payload.type = "labg/variable";
        payload.data = std::to_string(variable.id);
        payload.label = variable.name;
        ui.BeginDrag(Slate::Context::ID("labg.variable.drag." + std::to_string(variable.id)),
                     dragHandle, payload);
        ui.Tooltip(Slate::Context::ID("labg.variable.drag-tip." + std::to_string(variable.id)),
                   dragHandle,
                   "Drag into a transition rule graph to create a getter node. "
                   "Connect two states first; the new transition opens its rule graph automatically.");

        const Slate::Rect nameRect{dragHandle.Right() + 4.0f, row.y + 4.0f,
                                   std::max(0.0f, row.w - 34.0f), 24.0f};
        const std::string editKey = "variable:" + std::to_string(variable.id);
        std::string& editName = m_detailTextValues.try_emplace(editKey, variable.name).first->second;
        const auto edit = ui.EditableText(
            Slate::Context::ID("labg.variable.name." + std::to_string(variable.id)),
            nameRect, editName);
        if (edit.commit == Slate::TextCommit::OnEnter || edit.commit == Slate::TextCommit::OnFocusLost) {
            if (editName != variable.name) {
                std::string renameError;
                bool renamed = false;
                m_controller.Transact("Rename Animation Variable", [&] {
                    renamed = m_document.RenameVariable(variable.id, editName, &renameError);
                });
                if (renamed) m_dirty = true;
                else editName = variable.name;
            }
        }

        const Slate::Rect typeRect{nameRect.x, row.y + 31.0f, 64.0f, 20.0f};
        ui.LabelIn(typeRect,
                   variable.type == AnimationVariableType::Boolean ? "Boolean" : "Float",
                   variable.type == AnimationVariableType::Boolean
                       ? Slate::Color::RGB(220, 90, 90) : Slate::Color::RGB(156, 190, 102));
        const Slate::Rect valueRect{typeRect.Right() + 4.0f, typeRect.y,
                                    std::max(0.0f, row.Right() - typeRect.Right() - 9.0f), 20.0f};
        if (variable.type == AnimationVariableType::Boolean) {
            bool value = variable.defaultValue.AsBool();
            if (ui.Checkbox(Slate::Context::ID("labg.variable.default." + std::to_string(variable.id)),
                            valueRect, "Default", value)) {
                m_controller.Transact("Set Animation Variable Default", [&] {
                    m_document.SetVariableDefault(variable.id, MaterialGraph::PropertyValue(value));
                });
                m_dirty = true;
            }
        } else if (variable.type == AnimationVariableType::Float) {
            f32 value = static_cast<f32>(variable.defaultValue.AsFloat());
            Slate::SpinBoxOptions options;
            options.min = -100000.0;
            options.max = 100000.0;
            if (ui.SpinBox(Slate::Context::ID("labg.variable.default." + std::to_string(variable.id)),
                           valueRect, value, options).changed) {
                m_controller.Transact("Set Animation Variable Default", [&] {
                    m_document.SetVariableDefault(variable.id, MaterialGraph::PropertyValue(value));
                });
                m_dirty = true;
            }
        }
        y += rowHeight;
    }
    if (m_document.Variables().empty())
        ui.LabelIn(body.Inset(10.0f, 10.0f),
                   "Create a variable, then drag it into a transition rule or pose graph.",
                   theme.textDim, Slate::Align::Center);
    ui.PopClip();
}

void AnimationBlueprintEditor::DrawDetails(Slate::Context& ui, const Slate::Rect& area) {
    using namespace GraphEditor;
    const auto& theme = ui.theme();
    ui.Panel(area, theme.panelBg);
    const NodeId selected = m_controller.Sel().Nodes().empty() ? 0 : *m_controller.Sel().Nodes().rbegin();
    const MaterialGraph::Node* node = selected ? m_model.ActiveGraph().Find(selected) : nullptr;
    const auto* selectedGraph = m_document.FindGraph(m_model.activeGraphId);
    const bool insideStateMachine = selectedGraph && selectedGraph->kind == AnimationBlueprintGraphKind::StateMachine;
    if (!node) {
        ui.LabelIn(area.Inset(12.0f, 16.0f), "Select a node to inspect its properties", theme.textDim,
                   Slate::Align::Center);
        return;
    }
    const std::string type = node->type == "AnimationState" ? "Animation State" :
                             node->type == "SequencePlayer" ? "Sequence Player" :
                             node->type == "ReferencePose" ? "Reference Pose" :
                             node->type == "BlendSpace1D" ? "Blend Space 1D" :
                             node->type == "BlendSpace2D" ? "Blend Space 2D" :
                             node->type == "FloatParameter" ? "Float Parameter" :
                             node->type == "Transition" ? "State Transition" :
                             node->type == "BoolParameter" ? "Boolean Parameter" :
                             node->type == "MaterialOutput" ? "Animation Blueprint Output" : node->type;
    ui.Heading({area.x + 12.0f, area.y + 10.0f, area.w - 24.0f, 24.0f}, type, theme.text);
    const bool isBlendSpaceNode = node->type == "BlendSpace1D" || node->type == "BlendSpace2D";
    const bool isBlendSpace2D = node->type == "BlendSpace2D";
    const Slate::Rect detailsBody{area.x + 2.0f, area.y + 38.0f, std::max(0.0f, area.w - 8.0f),
                                  std::max(0.0f, area.h - 42.0f)};
    if (isBlendSpaceNode) {
        const f32 count = static_cast<f32>(std::clamp<i64>(
            node->properties.contains("sampleCount") ? node->properties.at("sampleCount").AsInt()
                                                       : (isBlendSpace2D ? 3 : 2),
            isBlendSpace2D ? 3 : 2, 64));
        const f32 rows = isBlendSpace2D ? 7.0f : 5.0f;
        const f32 perSample = isBlendSpace2D ? 127.0f : 93.0f;
        const f32 contentHeight = std::max(detailsBody.h, rows * 34.0f + count * perSample + 64.0f);
        m_nodeDetailsScroll = ui.VerticalScroll(
            Slate::Context::ID("labg.details.scroll." + m_assetPath + std::to_string(selected)),
            detailsBody, contentHeight, m_nodeDetailsScroll);
        ui.PushClip(detailsBody);
    }
    f32 y = isBlendSpaceNode ? detailsBody.y - m_nodeDetailsScroll : area.y + 42.0f;
    auto row = [&](std::string_view label) {
        Slate::Rect r{area.x + 8.0f, y, area.w - 16.0f, 28.0f};
        y += 34.0f;
        return ui.PropertyRow(r, label, std::min(112.0f, r.w * 0.42f));
    };
    auto editString = [&](std::string_view key, std::string_view label, std::string value) {
        const std::string stateKey = std::to_string(selected) + ":" + std::string(key);
        auto textIt = m_detailTextValues.try_emplace(stateKey, value).first;
        std::string& editValue = textIt->second;
        const auto field = row(label);
        const auto edit = ui.EditableText(Slate::Context::ID("labg.detail." + m_assetPath + "." + stateKey),
                                          field, editValue);
        if (edit.commit == Slate::TextCommit::OnEnter || edit.commit == Slate::TextCommit::OnFocusLost) {
            if (editValue != value && !editValue.empty()) {
                m_controller.Transact("Edit Animation Property", [&] {
                    m_model.ActiveGraph().Find(selected)->properties[std::string(key)] =
                        MaterialGraph::PropertyValue(editValue);
                    if (key == "name") {
                        const auto* ownerGraph = m_document.FindGraph(m_model.activeGraphId);
                        const auto* ownerNode = m_model.ActiveGraph().Find(selected);
                        if (ownerGraph && ownerNode) {
                            std::optional<AnimationBlueprintGraphKind> childKind;
                            if (ownerNode->type == "StateMachine") childKind = AnimationBlueprintGraphKind::StateMachine;
                            else if (ownerNode->type == "AnimationState" && ownerGraph->kind == AnimationBlueprintGraphKind::StateMachine)
                                childKind = AnimationBlueprintGraphKind::StatePose;
                            else if (ownerNode->type == "Transition" && ownerGraph->kind == AnimationBlueprintGraphKind::StateMachine)
                                childKind = AnimationBlueprintGraphKind::TransitionRule;
                            if (childKind) {
                                auto* owned = m_document.FindOwnedGraph(ownerGraph->id, selected, *childKind);
                                if (owned) owned->name = editValue;
                            }
                        }
                    }
                });
                m_dirty = true;
            }
        }
    };
    auto animationPicker = [&](const std::string& key, std::string_view label, std::string value) {
        std::string displayValue = value;
        if (!displayValue.empty()) {
            const usize slash = displayValue.find_last_of("/\\");
            if (slash != std::string::npos) displayValue.erase(0, slash + 1);
            const usize dot = displayValue.find_last_of('.');
            if (dot != std::string::npos) displayValue.resize(dot);
        }
        const std::string pickerKey = "labg.animation-clip." + m_assetPath + "." +
                                      std::to_string(selected) + "." + key;
        Slate::Rect line{area.x + 8.0f, y, area.w - 16.0f, 58.0f};
        y += 62.0f;
        const f32 labelWidth = std::min(112.0f, line.w * 0.42f);
        const Slate::Rect field = ui.PropertyRow(line, label, labelWidth, line.h);
        ui.Panel({field.x - 7.0f, line.y, 1.0f, line.h}, theme.propertyDivider);
        const Slate::Rect thumb{field.x + 2.0f, field.y + 2.0f, 52.0f, 52.0f};
        const Slate::Rect slot{thumb.Right() + 5.0f, field.y + 2.0f,
                               std::max(0.0f, field.Right() - thumb.Right() - 7.0f), 52.0f};
        const TextureHandle currentThumb = m_panelContext && m_panelContext->assetThumbnail && !value.empty()
            ? m_panelContext->assetThumbnail(value) : TextureHandle{0};
        ui.PanelRoundedBordered(thumb, theme.surface2, theme.outline, theme.radius.sm, theme.border.hairline);
        if (currentThumb) ui.Image(currentThumb, thumb.Inset(2.0f, 2.0f));
        else Slate::DrawIcon(ui, {thumb.x + 13.0f, thumb.y + 13.0f, 26.0f, 26.0f},
                             Slate::Icon::AnimationClip, theme.textDim);
        const bool open = ui.IsMenuOpen(Slate::Context::ID(pickerKey));
        if (ui.Button(Slate::Context::ID(pickerKey), slot, "")) {
            const auto paths = m_panelContext && m_panelContext->listAnimations
                ? m_panelContext->listAnimations() : std::vector<std::string>{};
            const auto browseAsset = m_panelContext ? m_panelContext->onBrowseToAsset
                : std::function<void(const std::string&)>{};
            Slate::MenuBuilder menu;
            menu.BeginSection("Current Asset");
            menu.AddEntry("Copy", Slate::Icon::Duplicate,
                [&ui, value] { if (!value.empty()) ui.SetClipboardText(value); },
                {.tooltip = "Copy the selected animation asset.", .enabled = !value.empty()});
            const std::string paste = ui.ClipboardText();
            const bool canPaste = std::find(paths.begin(), paths.end(), paste) != paths.end();
            menu.AddEntry("Paste", Slate::Icon::Plus,
                [this, selected, key, paste] {
                    m_controller.Transact("Assign Animation Clip", [&] {
                        if (auto* target = m_model.ActiveGraph().Find(selected))
                            target->properties[key] = MaterialGraph::PropertyValue(paste);
                    });
                    m_dirty = true;
                }, {.tooltip = "Assign the animation asset from the clipboard.", .enabled = canPaste});
            menu.AddEntry("Clear", Slate::Icon::Trash,
                [this, selected, key] {
                    m_controller.Transact("Clear Animation Clip", [&] {
                        if (auto* target = m_model.ActiveGraph().Find(selected))
                            target->properties[key] = MaterialGraph::PropertyValue("");
                    });
                    m_dirty = true;
                }, {.tooltip = "Clear the animation assignment.", .enabled = !value.empty()});
            menu.EndSection();
            menu.BeginSection("Animation Clips");
            for (const auto& path : paths) {
                const TextureHandle thumbnail = m_panelContext && m_panelContext->assetThumbnail
                    ? m_panelContext->assetThumbnail(path) : TextureHandle{0};
                auto icon = thumbnail ? Slate::MenuIcon::Texture(thumbnail, Slate::Icon::AnimationClip)
                                     : Slate::MenuIcon(Slate::Icon::AnimationClip);
                const usize slash = path.find_last_of("/\\");
                std::string display = path.substr(slash == std::string::npos ? 0 : slash + 1);
                const usize dot = display.find_last_of('.');
                if (dot != std::string::npos) display.resize(dot);
                Slate::MenuEntryOptions options;
                options.checked = value == path;
                options.tooltip = path;
                menu.AddEntry(display, std::move(icon), [this, selected, key, path] {
                    m_controller.Transact("Assign Animation Clip", [&] {
                        if (auto* target = m_model.ActiveGraph().Find(selected))
                            target->properties[key] = MaterialGraph::PropertyValue(path);
                    });
                    m_dirty = true;
                }, std::move(options));
            }
            menu.EndSection();
            Slate::MenuOptions options;
            options.searchable = true;
            options.searchHint = "Search Animation Clips";
            options.iconSize = 48.0f;
            options.maxHeight = ui.displayHeight() * 0.50f;
            options.searchActionIcon = Slate::Icon::Browse;
            options.searchActionTooltip = "Browse to Animation Asset";
            options.searchAction = [browseAsset, value] { if (browseAsset && !value.empty()) browseAsset(value); };
            ui.OpenMenuBelow(Slate::Context::ID(pickerKey), slot, menu.Build(), options);
        }
        ui.PanelRoundedBordered(slot, theme.fieldBg,
                                open ? theme.focusRing : theme.outline,
                                theme.radius.sm, theme.border.hairline);
        const f32 textWidth = std::max(0.0f, slot.w - 40.0f);
        std::string fitted = value.empty() ? "Select Animation" : displayValue;
        while (!fitted.empty() && ui.uiFont().Measure(fitted).x > textWidth)
            fitted.pop_back();
        if (fitted != displayValue && !value.empty() && fitted.size() > 3) {
            fitted.resize(fitted.size() - 3);
            fitted += "...";
        }
        ui.LabelIn({slot.x + 3.0f, slot.y, textWidth + 12.0f, slot.h}, fitted, theme.text);
        Slate::DrawIcon(ui, {slot.Right() - 21.0f, slot.y + 18.0f, 16.0f, 16.0f},
                        open ? Slate::Icon::ChevronUp : Slate::Icon::ChevronDown, theme.textDim);
        ui.Tooltip(Slate::Context::ID(pickerKey) ^ 0x5130ull, slot,
                   value.empty() ? "Choose an Animation Clip" : value);
    };
    if (node->type == "StateMachine") {
        const auto name = node->properties.find("name");
        editString("name", "Machine Name", name == node->properties.end() ? "State Machine" : name->second.AsString());
        ui.LabelIn({area.x + 12.0f, y + 4.0f, area.w - 24.0f, 36.0f},
                   "Double-click to edit the owned state machine graph.", theme.textDim);
    } else if (node->type == "StateMachineEntry") {
        ui.LabelIn({area.x + 12.0f, y + 4.0f, area.w - 24.0f, 36.0f},
                   "Connect Entry to one state to choose the initial state.", theme.textDim);
    } else if (node->type == "AnimationState") {
        const auto name = node->properties.find("name");
        editString("name", "State Name", name == node->properties.end() ? "Animation State" : name->second.AsString());
        if (insideStateMachine) {
            bool reset = !node->properties.contains("alwaysResetOnEntry") || node->properties.at("alwaysResetOnEntry").AsBool();
            const Slate::Rect resetRow = row("Always Reset on Entry");
            const Slate::Rect resetBox{resetRow.x + resetRow.w - 22.0f, resetRow.y, 22.0f, resetRow.h};
            if (ui.Checkbox(Slate::Context::ID("labg.state-reset." + m_assetPath + std::to_string(selected)),
                            resetBox, "", reset)) {
                m_controller.Transact("Set State Reset Behavior", [&] {
                    m_model.ActiveGraph().Find(selected)->properties["alwaysResetOnEntry"] = MaterialGraph::PropertyValue(reset);
                });
                m_dirty = true;
            }
            ui.LabelIn({area.x + 12.0f, y + 4.0f, area.w - 24.0f, 36.0f},
                       "Double-click to edit this state's animation pose graph.", theme.textDim);
        } else {
        const auto it = node->properties.find("clip");
        animationPicker("clip", "Animation Clip", it == node->properties.end() ? "" : it->second.AsString());
        const auto rate = node->properties.find("playRate");
        f32 stateRate = rate == node->properties.end() ? 1.0f : static_cast<f32>(rate->second.AsFloat());
        Slate::SpinBoxOptions stateRateOptions;
        stateRateOptions.min = 0.0;
        stateRateOptions.max = 100.0;
        if (ui.SpinBox(Slate::Context::ID("labg.state-rate." + m_assetPath + std::to_string(selected)),
                       row("Play Rate"), stateRate, stateRateOptions).changed) {
            m_controller.Transact("Edit Animation State Rate", [&] {
                m_model.ActiveGraph().Find(selected)->properties["playRate"] = MaterialGraph::PropertyValue(stateRate);
            });
            m_dirty = true;
        }
        bool stateLooping = !node->properties.contains("looping") || node->properties.at("looping").AsBool();
        const Slate::Rect stateLoopRow = row("Looping");
        const Slate::Rect stateLoopBox{stateLoopRow.x + stateLoopRow.w - 22.0f,
                                       stateLoopRow.y, 22.0f, stateLoopRow.h};
        if (ui.Checkbox(Slate::Context::ID("labg.state-looping." + m_assetPath + std::to_string(selected)),
                        stateLoopBox, "", stateLooping)) {
            m_controller.Transact("Toggle Animation State Looping", [&] {
                m_model.ActiveGraph().Find(selected)->properties["looping"] = MaterialGraph::PropertyValue(stateLooping);
            });
            m_dirty = true;
        }
        ui.LabelIn({area.x + 12.0f, y + 4.0f, area.w - 24.0f, 36.0f},
                   "Choose an animation clip for this state.", theme.textDim);
        }
    } else if (node->type == "SequencePlayer" || node->type == "SequenceEvaluator") {
        const bool evaluator = node->type == "SequenceEvaluator";
        const auto clip = node->properties.find("clip");
        animationPicker("clip", "Animation Clip", clip == node->properties.end() ? "" : clip->second.AsString());
        if (evaluator) {
            f32 time = node->properties.contains("explicitTime")
                ? static_cast<f32>(node->properties.at("explicitTime").AsFloat()) : 0.0f;
            Slate::SpinBoxOptions timeOptions; timeOptions.min = 0.0; timeOptions.max = 3600.0; timeOptions.suffix = " s";
            if (ui.SpinBox(Slate::Context::ID("labg.evaluator-time." + m_assetPath + std::to_string(selected)),
                           row("Explicit Time"), time, timeOptions).changed) {
                m_controller.Transact("Edit Sequence Evaluator Time", [&] {
                    m_model.ActiveGraph().Find(selected)->properties["explicitTime"] = MaterialGraph::PropertyValue(time);
                });
                m_dirty = true;
            }
        } else {
            const auto rate = node->properties.find("playRate");
            f32 playRate = rate == node->properties.end() ? 1.0f : static_cast<f32>(rate->second.AsFloat());
            Slate::SpinBoxOptions rateOptions;
            rateOptions.min = 0.0;
            rateOptions.max = 100.0;
            if (ui.SpinBox(Slate::Context::ID("labg.play-rate." + m_assetPath + std::to_string(selected)),
                           row("Play Rate"), playRate, rateOptions).changed) {
                m_controller.Transact("Edit Sequence Player Rate", [&] {
                    m_model.ActiveGraph().Find(selected)->properties["playRate"] = MaterialGraph::PropertyValue(playRate);
                });
                m_dirty = true;
            }
        }
        bool looping = !node->properties.contains("looping") || node->properties.at("looping").AsBool();
        const Slate::Rect loopRow = row("Looping");
        const Slate::Rect loopBox{loopRow.x + loopRow.w - 22.0f, loopRow.y, 22.0f, loopRow.h};
        if (ui.Checkbox(Slate::Context::ID("labg.looping." + m_assetPath + std::to_string(selected)),
                        loopBox, "", looping)) {
            m_controller.Transact("Toggle Sequence Player Looping", [&] {
                m_model.ActiveGraph().Find(selected)->properties["looping"] = MaterialGraph::PropertyValue(looping);
            });
            m_dirty = true;
        }
    } else if (node->type == "ReferencePose") {
        ui.LabelIn({area.x + 12.0f, y + 4.0f, area.w - 24.0f, 40.0f},
                   "Outputs the bind pose from this Animation Blueprint's target skeleton.", theme.textDim);
    } else if (node->type == "BlendPoses") {
        f32 alpha = node->properties.contains("alpha")
                        ? static_cast<f32>(node->properties.at("alpha").AsFloat())
                        : 0.5f;
        Slate::SpinBoxOptions alphaOptions;
        alphaOptions.min = 0.0;
        alphaOptions.max = 1.0;
        if (ui.SpinBox(Slate::Context::ID("labg.blend-alpha." + m_assetPath + std::to_string(selected)),
                       row("Alpha"), alpha, alphaOptions).changed) {
            m_controller.Transact("Edit Pose Blend Alpha", [&] {
                m_model.ActiveGraph().Find(selected)->properties["alpha"] = MaterialGraph::PropertyValue(alpha);
            });
            m_dirty = true;
        }
        ui.LabelIn({area.x + 12.0f, y + 4.0f, area.w - 24.0f, 36.0f},
                   "Blend two Sequence Player, Sequence Evaluator, or Reference Pose inputs.", theme.textDim);
    } else if (node->type == "BlendListByBool") {
        editString("parameter", "Boolean Parameter",
                   node->properties.contains("parameter") ? node->properties.at("parameter").AsString() : "");
        f32 duration = node->properties.contains("blendTime")
            ? static_cast<f32>(node->properties.at("blendTime").AsFloat()) : 0.2f;
        Slate::SpinBoxOptions durationOptions; durationOptions.min = 0.0; durationOptions.max = 60.0; durationOptions.suffix = " s";
        if (ui.SpinBox(Slate::Context::ID("labg.bool-blend-time." + m_assetPath + std::to_string(selected)),
                       row("Blend Time"), duration, durationOptions).changed) {
            m_controller.Transact("Edit Bool Blend Time", [&] {
                m_model.ActiveGraph().Find(selected)->properties["blendTime"] = MaterialGraph::PropertyValue(duration);
            });
            m_dirty = true;
        }
        bool defaultValue = node->properties.contains("defaultValue") && node->properties.at("defaultValue").AsBool();
        const Slate::Rect defaultRow = row("Default Value");
        const Slate::Rect defaultBox{defaultRow.x + defaultRow.w - 22.0f, defaultRow.y, 22.0f, defaultRow.h};
        if (ui.Checkbox(Slate::Context::ID("labg.bool-blend-default." + m_assetPath + std::to_string(selected)),
                        defaultBox, "", defaultValue)) {
            m_controller.Transact("Set Bool Blend Default", [&] {
                m_model.ActiveGraph().Find(selected)->properties["defaultValue"] = MaterialGraph::PropertyValue(defaultValue);
            });
            m_dirty = true;
        }
        ui.LabelIn({area.x + 12.0f, y + 4.0f, area.w - 24.0f, 36.0f},
                   "Blend False Pose to True Pose using a Boolean Parameter, with a runtime cross-fade.", theme.textDim);
    } else if (node->type == "BlendSpace1D" || node->type == "BlendSpace2D") {
        const bool twoDimensional = isBlendSpace2D;
        auto editFloat = [&](const std::string& key, std::string_view label, f32 fallback,
                             f32 minimum, f32 maximum) {
            f32 value = node->properties.contains(key)
                            ? static_cast<f32>(node->properties.at(key).AsFloat()) : fallback;
            Slate::SpinBoxOptions options; options.min = minimum; options.max = maximum;
            if (ui.SpinBox(Slate::Context::ID("labg.blend-space." + m_assetPath +
                                               std::to_string(selected) + key),
                           row(label), value, options).changed) {
                m_controller.Transact("Edit Blend Space Setting", [&] {
                    m_model.ActiveGraph().Find(selected)->properties[key] = MaterialGraph::PropertyValue(value);
                });
                m_dirty = true;
            }
        };
        editString("parameterX", "X Parameter",
                   node->properties.contains("parameterX") ? node->properties.at("parameterX").AsString() : "Speed");
        editFloat("defaultX", "Default X", 0.0f, -100000.0f, 100000.0f);
        if (twoDimensional) {
            editString("parameterY", "Y Parameter",
                       node->properties.contains("parameterY") ? node->properties.at("parameterY").AsString() : "Direction");
            editFloat("defaultY", "Default Y", 0.0f, -100000.0f, 100000.0f);
        }
        editFloat("playRate", "Play Rate", 1.0f, 0.0f, 100.0f);
        bool looping = !node->properties.contains("looping") || node->properties.at("looping").AsBool();
        const Slate::Rect loopRow = row("Looping");
        const Slate::Rect loopBox{loopRow.x + loopRow.w - 22.0f, loopRow.y, 22.0f, loopRow.h};
        if (ui.Checkbox(Slate::Context::ID("labg.blend-space-loop." + m_assetPath + std::to_string(selected)),
                        loopBox, "", looping)) {
            m_controller.Transact("Toggle Blend Space Looping", [&] {
                m_model.ActiveGraph().Find(selected)->properties["looping"] = MaterialGraph::PropertyValue(looping);
            });
            m_dirty = true;
        }
        const i64 minimumSamples = twoDimensional ? 3 : 2;
        i64 sampleCount = std::clamp<i64>(node->properties.contains("sampleCount")
                                              ? node->properties.at("sampleCount").AsInt() : minimumSamples,
                                          minimumSamples, 64);
        f32 sampleCountValue = static_cast<f32>(sampleCount);
        Slate::SpinBoxOptions countOptions; countOptions.min = static_cast<f64>(minimumSamples); countOptions.max = 64.0;
        if (ui.SpinBox(Slate::Context::ID("labg.blend-space-count." + m_assetPath + std::to_string(selected)),
                       row("Sample Count"), sampleCountValue, countOptions).changed) {
            const i64 nextCount = static_cast<i64>(sampleCountValue);
            m_controller.Transact("Resize Blend Space Samples", [&] {
                auto* edited = m_model.ActiveGraph().Find(selected);
                for (i64 index = sampleCount; index < nextCount; ++index) {
                    const std::string suffix = std::to_string(index);
                    edited->properties["sample_" + suffix + "_clip"] = MaterialGraph::PropertyValue("");
                    edited->properties["sample_" + suffix + "_x"] = MaterialGraph::PropertyValue(static_cast<f32>(index));
                    edited->properties["sample_" + suffix + "_y"] = MaterialGraph::PropertyValue(0.0f);
                }
                for (i64 index = nextCount; index < sampleCount; ++index) {
                    const std::string suffix = std::to_string(index);
                    edited->properties.erase("sample_" + suffix + "_clip");
                    edited->properties.erase("sample_" + suffix + "_x");
                    edited->properties.erase("sample_" + suffix + "_y");
                }
                edited->properties["sampleCount"] = MaterialGraph::PropertyValue(static_cast<int>(nextCount));
            });
            m_dirty = true;
        }
        for (i64 index = 0; index < sampleCount; ++index) {
            const std::string suffix = std::to_string(index);
            ui.Heading({area.x + 10.0f, y + 2.0f, area.w - 20.0f, 22.0f},
                       "Sample " + std::to_string(index + 1), theme.text);
            y += 25.0f;
            const std::string clipKey = "sample_" + suffix + "_clip";
            const auto clipIt = node->properties.find(clipKey);
            animationPicker(clipKey, "Animation Clip", clipIt == node->properties.end() ? "" : clipIt->second.AsString());
            editFloat("sample_" + suffix + "_x", "X", static_cast<f32>(index), -100000.0f, 100000.0f);
            if (twoDimensional)
                editFloat("sample_" + suffix + "_y", "Y", 0.0f, -100000.0f, 100000.0f);
        }
        ui.LabelIn({area.x + 12.0f, y + 4.0f, area.w - 24.0f, 36.0f},
                   twoDimensional
                       ? "Samples use Delaunay triangles; coordinates outside the hull clamp to its boundary."
                       : "Samples interpolate linearly between sorted X coordinates and clamp at the ends.",
                   theme.textDim);
    } else if (node->type == "FloatParameter") {
        const auto variableId = node->properties.find("variableId");
        const auto* declaredVariable = variableId == node->properties.end() ? nullptr :
            m_document.FindVariable(static_cast<u64>(variableId->second.AsInt()));
        if (declaredVariable) {
            ui.LabelIn({area.x + 12.0f, y + 4.0f, area.w - 24.0f, 22.0f},
                       "Variable: " + declaredVariable->name, theme.text);
            y += 26.0f;
            ui.LabelIn({area.x + 12.0f, y, area.w - 24.0f, 36.0f},
                       "Rename or change the default in My Blueprint.", theme.textDim);
            return;
        }
        const auto name = node->properties.find("name");
        editString("name", "Parameter", name == node->properties.end() ? "Speed" : name->second.AsString());
        f32 value = node->properties.contains("defaultValue")
                        ? static_cast<f32>(node->properties.at("defaultValue").AsFloat()) : 0.0f;
        Slate::SpinBoxOptions valueOptions; valueOptions.min = -100000.0; valueOptions.max = 100000.0;
        if (ui.SpinBox(Slate::Context::ID("labg.float-param-default." + m_assetPath + std::to_string(selected)),
                       row("Default Value"), value, valueOptions).changed) {
            m_controller.Transact("Edit Float Parameter Default", [&] {
                m_model.ActiveGraph().Find(selected)->properties["defaultValue"] = MaterialGraph::PropertyValue(value);
            });
            m_dirty = true;
        }
        ui.LabelIn({area.x + 12.0f, y + 4.0f, area.w - 24.0f, 36.0f},
                   "Set this value on AnimationInstance at runtime to drive blend spaces.", theme.textDim);
    } else if (node->type == "Transition") {
        const auto it = node->properties.find("duration");
        f32 duration = it == node->properties.end() ? 0.2f : static_cast<f32>(it->second.AsFloat());
        Slate::SpinBoxOptions options; options.min = 0.0; options.max = 60.0; options.suffix = " s";
        if (ui.SpinBox(Slate::Context::ID("labg.duration." + m_assetPath + std::to_string(selected)), row("Blend Duration"), duration, options).changed) {
            m_controller.Transact("Edit Blend Duration", [&] {
                m_model.ActiveGraph().Find(selected)->properties["duration"] = MaterialGraph::PropertyValue(duration);
            });
            m_dirty = true;
        }
        f32 priority = node->properties.contains("priority")
                           ? static_cast<f32>(node->properties.at("priority").AsInt())
                           : 0.0f;
        Slate::SpinBoxOptions priorityOptions;
        priorityOptions.min = -1000.0;
        priorityOptions.max = 1000.0;
        if (ui.SpinBox(Slate::Context::ID("labg.priority." + m_assetPath + std::to_string(selected)),
                       row("Priority"), priority, priorityOptions).changed) {
            m_controller.Transact("Edit Transition Priority", [&] {
                m_model.ActiveGraph().Find(selected)->properties["priority"] = MaterialGraph::PropertyValue(priority);
            });
            m_dirty = true;
        }
        bool automatic = node->properties.contains("automatic") && node->properties.at("automatic").AsBool();
        const Slate::Rect automaticRow = row("Automatic Rule");
        const Slate::Rect automaticBox{automaticRow.x + automaticRow.w - 22.0f,
                                       automaticRow.y, 22.0f, automaticRow.h};
        if (ui.Checkbox(Slate::Context::ID("labg.automatic." + m_assetPath + std::to_string(selected)),
                        automaticBox, "", automatic)) {
            m_controller.Transact("Toggle Automatic Transition Rule", [&] {
                m_model.ActiveGraph().Find(selected)->properties["automatic"] = MaterialGraph::PropertyValue(automatic);
            });
            m_dirty = true;
        }
        const auto from = m_model.ActiveGraph().Source({selected, 0});
        const auto to = m_model.ActiveGraph().Source({selected, 1});
        ui.LabelIn({area.x + 12.0f, y + 4.0f, area.w - 24.0f, 20.0f},
                   "From: " + (from ? std::to_string(from->node) : std::string("Unconnected")), theme.textDim);
        y += 22.0f;
        ui.LabelIn({area.x + 12.0f, y + 2.0f, area.w - 24.0f, 20.0f},
                   "To: " + (to ? std::to_string(to->node) : std::string("Unconnected")), theme.textDim);
    } else if (node->type == "BoolParameter") {
        const auto variableId = node->properties.find("variableId");
        const auto* declaredVariable = variableId == node->properties.end() ? nullptr :
            m_document.FindVariable(static_cast<u64>(variableId->second.AsInt()));
        if (declaredVariable) {
            ui.LabelIn({area.x + 12.0f, y + 4.0f, area.w - 24.0f, 22.0f},
                       "Variable: " + declaredVariable->name, theme.text);
            y += 26.0f;
            ui.LabelIn({area.x + 12.0f, y, area.w - 24.0f, 36.0f},
                       "Rename or change the default in My Blueprint.", theme.textDim);
            return;
        }
        const auto it = node->properties.find("name");
        editString("name", "Parameter", it == node->properties.end() ? "bParameter" : it->second.AsString());
        ui.LabelIn({area.x + 12.0f, y + 4.0f, area.w - 24.0f, 24.0f}, "Type: Boolean", theme.textDim);
    } else if (node->type == "MaterialOutput") {
        ui.LabelIn({area.x + 12.0f, y, area.w - 24.0f, 20.0f}, "Skeleton", theme.textDim);
        ui.LabelIn({area.x + 12.0f, y + 22.0f, area.w - 24.0f, 42.0f},
                   m_skeletonAsset.empty() ? "Not assigned" : m_skeletonAsset, theme.text);
    }
    if (isBlendSpaceNode) ui.PopClip();
}


} // namespace Luma

