#include "AnimationBlueprintEditor.h"
#include "AnimationBlueprintEditorInternal.h"

#include <fstream>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <map>
#include <limits>
#include <sstream>

#include "Luma/Core/Log.h"
#include "Luma/Asset/LumaAnimation.h"
#include "Luma/Asset/LumaSkeletalMesh.h"
#include "Luma/Material/GraphAssets.h"
#include "Luma/Scene/AnimationGraph.h"
#include "Luma/Scene/AnimationSystem.h"
#include "RigRetarget.h"
#include "Luma/Slate/Icons.h"
#include "Luma/Slate/Menu.h"

namespace Luma {

AnimationBlueprintEditor::AnimationBlueprintEditor(std::string assetPath, std::filesystem::path file,
                                                   AssetRegistry* assets, Renderer* renderer)
    : m_assetPath(std::move(assetPath)), m_file(std::move(file)),
      m_contentBrowser("labg.content." + m_assetPath), m_document(LABGEditorDetail::ReadDocument(m_file)),
      m_model(m_document),
      m_controller(m_model), m_widget(m_controller, "labg." + m_assetPath) {
    m_contentBrowser.SetRegistry(assets);
    m_contentBrowser.SetRenderer(renderer);
    m_controller.onChanged = [this] {
        m_dirty = true;
        m_compiled = false;
        m_previewClip.clear();
    };
    m_model.onOpenNode = [this](GraphEditor::NodeId node) { return NavigateToOwnedGraph(node); };
    if (const auto* output = m_model.ActiveGraph().Find(m_model.ActiveGraph().OutputNode())) {
        const auto it = output->properties.find("skeletonAsset");
        if (it != output->properties.end()) m_skeletonAsset = it->second.AsString();
        auto stringSetting = [&](const char* key, std::string& target) {
            if (const auto setting = output->properties.find(key); setting != output->properties.end())
                target = setting->second.AsString();
        };
        auto boolSetting = [&](const char* key, bool& target) {
            if (const auto setting = output->properties.find(key); setting != output->properties.end())
                target = setting->second.AsBool();
        };
        stringSetting("previewMesh", m_previewMesh);
        stringSetting("previewAnimationBlueprint", m_previewAnimationBlueprint);
        stringSetting("linkedAnimGraphTag", m_linkedAnimGraphTag);
        stringSetting("previewProfileName", m_profileName);
        boolSetting("allowDifferentSkeletons", m_allowDifferentSkeletons);
        boolSetting("allowCustomAnimationBlueprint", m_allowCustomAnimationBlueprint);
        boolSetting("sharedPreviewProfile", m_sharedProfile);
        boolSetting("previewShowSky", m_previewShowSky);
        boolSetting("previewShowFloor", m_previewShowFloor);
        boolSetting("previewPostProcessing", m_previewPostProcessing);
        if (const auto setting = output->properties.find("applicationMethod"); setting != output->properties.end())
            m_applicationMethod = static_cast<int>(setting->second.AsInt());
        if (const auto setting = output->properties.find("previewController"); setting != output->properties.end())
            m_previewController = static_cast<int>(setting->second.AsInt());
        if (const auto setting = output->properties.find("previewLightingMode"); setting != output->properties.end())
            m_lightingMode = static_cast<int>(setting->second.AsInt());
        if (const auto setting = output->properties.find("additionalMeshes"); setting != output->properties.end()) {
            std::string packed = setting->second.AsString();
            for (usize start = 0; start < packed.size();) {
                const usize end = packed.find('\n', start);
                const std::string item = packed.substr(start, end == std::string::npos ? end : end - start);
                if (!item.empty()) m_additionalMeshes.push_back(item);
                if (end == std::string::npos) break;
                start = end + 1;
            }
        }
    }
    if (m_previewAnimationBlueprint.empty()) m_previewAnimationBlueprint = m_assetPath;
    m_previewSkeletonAsset = m_skeletonAsset;
    m_widget.SetWatermark("LUMA ANIMATION");
    m_dock.AddPanel("graph", "Anim Graph", [this](Slate::Context& ctx, const Slate::Rect& r) {
        DrawGraphPanel(ctx, r);
    });
    m_dock.AddPanel("preview", "Viewport", [this](Slate::Context& ctx, const Slate::Rect& r) {
        DrawPreview(ctx, r);
    });
    m_dock.AddPanel("details", "Details", [this](Slate::Context& ctx, const Slate::Rect& r) {
        DrawDetails(ctx, r);
    });
    m_dock.AddPanel("variables", "My Blueprint", [this](Slate::Context& ctx, const Slate::Rect& r) {
        DrawVariables(ctx, r);
    });
    m_dock.AddPanel("previewSettings", "Preview Settings", [this](Slate::Context& ctx, const Slate::Rect& r) {
        DrawPreviewSettings(ctx, r);
    });
    m_dock.AddPanel("content", "Content Browser", [this](Slate::Context& ctx, const Slate::Rect& r) {
        if (m_panelContext) m_contentBrowser.Draw(ctx, r, *m_panelContext);
    });
    m_dock.AddPanel("console", "Console", [this](Slate::Context& ctx, const Slate::Rect& r) {
        DrawConsole(ctx, r);
    });
    m_dock.DockRoot("graph");
    m_dock.DockWith("preview", "graph", Slate::DockDir::Left, 0.24f);
    m_dock.DockWith("details", "preview", Slate::DockDir::Down, 0.40f);
    m_dock.DockWith("variables", "details", Slate::DockDir::Center, 0.5f);
    m_dock.DockWith("previewSettings", "graph", Slate::DockDir::Right, 0.25f);
    m_dock.DockWith("content", "graph", Slate::DockDir::Down, 0.27f);
    m_dock.DockWith("console", "content", Slate::DockDir::Center, 0.5f);
    m_dock.FocusPanel("content");
}

std::string AnimationBlueprintEditor::Title() const {
    const auto slash = m_assetPath.find_last_of("/\\");
    std::string name = m_assetPath.substr(slash == std::string::npos ? 0 : slash + 1);
    if (name.ends_with(".labg")) name.resize(name.size() - 5);
    return name + (m_dirty ? "*" : "");
}

void AnimationBlueprintEditor::NavigateToGraph(u64 graphId) {
    auto* current = m_document.FindGraph(m_model.activeGraphId);
    auto* target = m_document.FindGraph(graphId);
    if (!target || target == current) return;
    if (current) {
        current->zoom = m_widget.View().Zoom();
        current->panX = m_widget.View().offset.x;
        current->panY = m_widget.View().offset.y;
    }
    m_model.activeGraphId = graphId;
    m_controller.ClearSelection();
    m_widget.View().offset = {target->panX, target->panY};
    int level = GraphEditor::ViewTransform::kDefaultLevel;
    f32 bestDistance = std::numeric_limits<f32>::max();
    for (int candidate = 0; candidate < 15; ++candidate) {
        const f32 distance = std::abs(GraphEditor::ViewTransform::kZoomLevels[candidate] - target->zoom);
        if (distance < bestDistance) { level = candidate; bestDistance = distance; }
    }
    m_widget.View().SetLevel(level);
}

bool AnimationBlueprintEditor::NavigateToOwnedGraph(GraphEditor::NodeId ownerNode) {
    auto* current = m_document.FindGraph(m_model.activeGraphId);
    if (!current) return false;
    AnimationBlueprintGraphKind childKind;
    const auto* owner = current->graph.Find(ownerNode);
    if (!owner) return false;
    if (owner->type == "StateMachine") childKind = AnimationBlueprintGraphKind::StateMachine;
    else if (owner->type == "AnimationState" && current->kind == AnimationBlueprintGraphKind::StateMachine)
        childKind = AnimationBlueprintGraphKind::StatePose;
    else if (owner->type == "Transition" && current->kind == AnimationBlueprintGraphKind::StateMachine)
        childKind = AnimationBlueprintGraphKind::TransitionRule;
    else return false;
    const auto* child = m_document.FindOwnedGraph(current->id, ownerNode, childKind);
    if (!child) return false;
    NavigateToGraph(child->id);
    m_dirty = true;
    return true;
}

void AnimationBlueprintEditor::DrawGraphPanel(Slate::Context& ui, const Slate::Rect& area) {
    constexpr f32 breadcrumbH = 25.0f;
    const Slate::Rect bar{area.x, area.y, area.w, breadcrumbH};
    ui.Panel(bar, ui.theme().surface2);
    std::vector<const AnimationBlueprintGraph*> chain;
    const AnimationBlueprintGraph* current = m_document.FindGraph(m_model.activeGraphId);
    while (current) {
        chain.push_back(current);
        if (current->parentId == 0) break;
        current = m_document.FindGraph(current->parentId);
    }
    std::reverse(chain.begin(), chain.end());
    f32 x = bar.x + 8.0f;
    for (usize i = 0; i < chain.size(); ++i) {
        const std::string label = chain[i]->name.empty() ? "Graph" : chain[i]->name;
        const f32 width = std::clamp(12.0f + static_cast<f32>(label.size()) * 7.0f, 54.0f, 220.0f);
        const Slate::Rect button{x, bar.y + 2.0f, width, 21.0f};
        if (ui.Button(Slate::Context::ID("labg.breadcrumb." + std::to_string(chain[i]->id)), button, label))
            NavigateToGraph(chain[i]->id);
        x += width + 7.0f;
        if (i + 1 < chain.size()) {
            ui.Label({x, bar.y + 3.0f}, ">", ui.theme().textDim);
            x += 14.0f;
        }
    }
    const Slate::Rect canvas{area.x, area.y + breadcrumbH, area.w, std::max(0.0f, area.h - breadcrumbH)};
    m_widget.Draw(ui, canvas);
}

bool AnimationBlueprintEditor::Save(std::string* error) {
    if (auto* active = m_document.FindGraph(m_model.activeGraphId)) {
        active->zoom = m_widget.View().Zoom();
        active->panX = m_widget.View().offset.x;
        active->panY = m_widget.View().offset.y;
    }
    std::string validation;
    if (!m_document.Validate(&validation)) {
        if (error) *error = validation;
        return false;
    }
    const std::string serialized = m_document.ToJsonText();
    if (serialized.empty()) {
        if (error) *error = "Animation Blueprint serialization failed.";
        return false;
    }
    std::ofstream out(m_file, std::ios::binary | std::ios::trunc);
    if (!out) {
        if (error) *error = "Could not open the animation blueprint for writing.";
        return false;
    }
    out << serialized;
    if (!out) {
        if (error) *error = "Could not write the animation blueprint.";
        return false;
    }
    m_dirty = false;
    return true;
}

void AnimationBlueprintEditor::Draw(Slate::Context& ui, const Slate::Rect& rect,
                                   Editor::Panels::PanelContext& panelContext) {
    m_panelContext = &panelContext;
    const float toolbar = 32.0f;
    const Slate::Rect bar{rect.x, rect.y, rect.w, toolbar};
    ui.Panel(bar, ui.theme().surface2);
    const Slate::Rect save{bar.x + 8.0f, bar.y + 3.0f, 28.0f, 26.0f};
    const Slate::Rect browse{save.Right() + 4.0f, save.y, save.w, save.h};
    const Slate::Rect compile{browse.Right() + 4.0f, save.y, save.w, save.h};
    auto iconButton = [&ui](u64 id, const Slate::Rect& button, TextureHandle texture,
                            std::string_view fallback) {
        if (!texture) return ui.Button(id, button, fallback);
        const bool clicked = ui.Button(id, button, "");
        constexpr f32 iconSize = 24.0f;
        ui.Image(texture, {button.x + (button.w - iconSize) * 0.5f,
                           button.y + (button.h - iconSize) * 0.5f,
                           iconSize, iconSize});
        return clicked;
    };
    if (iconButton(Slate::Context::ID("labg.save." + m_assetPath), save, m_saveIcon, "S")) {
        std::string error;
        if (!Save(&error)) LUMA_USER_ERROR("Animation", "Failed to save '{}': {}", m_assetPath, error);
    }
    ui.Tooltip(Slate::Context::ID("labg.save.tip." + m_assetPath), save, "Save Animation Blueprint");
    if (iconButton(Slate::Context::ID("labg.browse." + m_assetPath), browse, m_browseIcon, "B")) {
        if (panelContext.onBrowseToAsset) panelContext.onBrowseToAsset(m_assetPath);
    }
    ui.Tooltip(Slate::Context::ID("labg.browse.tip." + m_assetPath), browse, "Browse to this Animation Blueprint");
    if (iconButton(Slate::Context::ID("labg.compile." + m_assetPath), compile, m_compileIcon, "C"))
        Compile(ui);
    ui.Tooltip(Slate::Context::ID("labg.compile.tip." + m_assetPath), compile, "Compile and preview the default state");
    const Slate::Rect area{rect.x, rect.y + toolbar, rect.w, std::max(0.0f, rect.h - toolbar)};
    m_dock.Draw(ui, area);
    DrawBottomPanelToggle(ui, area);
    m_widget.DrawOverlays(ui);
}

void AnimationBlueprintEditor::SetBottomPanelVisible(bool visible) {
    if (visible == m_bottomPanelVisible) return;
    if (visible) {
        m_bottomPanelVisible = true;
        if (m_hasSavedBottomPanelLayout)
            m_dock.ApplyLayout(m_savedBottomPanelLayout,
                               {"graph", "preview", "details", "variables", "previewSettings", "content", "console"});
        m_dock.FocusPanel("content");
        return;
    }

    m_savedBottomPanelLayout = m_dock.SaveLayout();
    m_hasSavedBottomPanelLayout = true;
    m_bottomPanelVisible = false;
    m_dock.ApplyLayout(m_savedBottomPanelLayout, {"graph", "preview", "details", "variables", "previewSettings"});
}

void AnimationBlueprintEditor::DrawBottomPanelToggle(Slate::Context& ui, const Slate::Rect& area) {
    const Slate::Rect bottomPanel = m_bottomPanelVisible ? m_dock.PanelRect("content") : Slate::Rect{};
    const f32 centerX = area.x + area.w * 0.5f;
    const f32 edgeY = m_bottomPanelVisible && bottomPanel.h > 0.0f ? bottomPanel.y : area.Bottom();
    const Slate::Rect handle{centerX - 30.0f, edgeY - 7.0f, 60.0f, 14.0f};
    const bool hovered = handle.Contains(ui.mouse()) && !ui.inputBlocked() && !ui.AnyMenuOpen();
    const auto& theme = ui.theme();
    ui.PanelRoundedBordered(handle, hovered ? theme.surface3 : theme.surface2,
                            hovered ? theme.accent : theme.outline, 7.0f, 1.0f);
    const f32 cx = handle.x + handle.w * 0.5f;
    const f32 cy = handle.y + handle.h * 0.5f;
    const f32 direction = m_bottomPanelVisible ? 1.0f : -1.0f;
    const Slate::Color color = hovered ? theme.text : theme.textDim;
    for (f32 offset : {-3.0f, 3.0f}) {
        ui.drawList().AddLine({cx - 4.0f, cy + offset - 2.0f * direction},
                              {cx, cy + offset + 2.0f * direction}, color, 1.5f);
        ui.drawList().AddLine({cx, cy + offset + 2.0f * direction},
                              {cx + 4.0f, cy + offset - 2.0f * direction}, color, 1.5f);
    }
    if (hovered && ui.mousePressed(0)) SetBottomPanelVisible(!m_bottomPanelVisible);
    ui.Tooltip(Slate::Context::ID("labg.bottom-panel.toggle." + m_assetPath), handle,
               m_bottomPanelVisible ? "Hide Content Browser and Console"
                                    : "Show Content Browser and Console");
}

void AnimationBlueprintEditor::LogCompile(std::string message, bool error) {
    m_consoleLines.push_back(std::string(error ? "ERROR  " : "INFO   ") + std::move(message));
    if (m_consoleLines.size() > 300) m_consoleLines.erase(m_consoleLines.begin(), m_consoleLines.begin() + 50);
    m_consoleScroll = std::numeric_limits<f32>::max();
    if (error) LUMA_USER_ERROR("Animation", "{}", m_consoleLines.back());
    else LUMA_USER_INFO("Animation", "{}", m_consoleLines.back());
}

void AnimationBlueprintEditor::DrawConsole(Slate::Context& ui, const Slate::Rect& area) {
    const auto& theme = ui.theme();
    ui.Panel(area, theme.windowBg);
    const Slate::Rect body{area.x + 6.0f, area.y + 5.0f, std::max(0.0f, area.w - 16.0f),
                           std::max(0.0f, area.h - 10.0f)};
    constexpr f32 lineHeight = 19.0f;
    const f32 contentHeight = std::max(body.h, static_cast<f32>(m_consoleLines.size()) * lineHeight);
    m_consoleScroll = ui.VerticalScroll(Slate::Context::ID("labg.console.scroll." + m_assetPath),
                                        body, contentHeight, m_consoleScroll);
    ui.PushClip(body);
    for (usize i = 0; i < m_consoleLines.size(); ++i) {
        const f32 y = body.y + static_cast<f32>(i) * lineHeight - m_consoleScroll;
        const Slate::Color color = m_consoleLines[i].starts_with("ERROR") ? theme.error : theme.textDim;
        ui.LabelIn({body.x + 4.0f, y, body.w - 8.0f, lineHeight}, m_consoleLines[i], color);
    }
    ui.PopClip();
}

bool AnimationBlueprintEditor::Compile(Slate::Context& ui) {
    const auto fail = [this](std::string message) {
        m_compiled = false;
        m_previewClip.clear();
        m_previewRuntimeActive = false;
        m_previewRuntime.reset();
        m_previewRuntimePose.clear();
        LogCompile(std::move(message), true);
        SetBottomPanelVisible(true);
        m_dock.FocusPanel("console");
        return false;
    };
    if (m_skeletonAsset.empty()) return fail("The Animation Blueprint has no skeleton assigned.");
    if (!m_panelContext || !m_panelContext->assetRegistry || !m_panelContext->resolveAssetFile)
        return fail("Asset services are unavailable; cannot validate the skeleton and animation clip.");

    const auto* rootRecord = m_document.FindGraph(m_document.RootGraphId());
    if (!rootRecord) return fail("The Animation Blueprint root graph is missing.");
    const auto& rootGraph = rootRecord->graph;
    const auto* output = rootGraph.Find(rootGraph.OutputNode());
    const auto defaultSource = rootGraph.Source({rootGraph.OutputNode(), 0});
    if (!output || !defaultSource) return fail("Connect a pose-producing node to Output Pose.");
    const auto* state = rootGraph.Find(defaultSource->node);
    if (state && (state->type == "SequencePlayer" || state->type == "ReferencePose" ||
                  state->type == "AnimationState" || state->type == "StateMachine" ||
                  state->type == "BlendPoses" ||
                  state->type == "BlendSpace1D" || state->type == "BlendSpace2D")) {
        const auto skeletonFile = m_panelContext->resolveAssetFile(m_skeletonAsset);
        if (!skeletonFile) return fail("Skeleton asset is missing: " + m_skeletonAsset);
        const auto skeleton = LumaSkeletonIO::ReadSkeleton(*skeletonFile);
        if (!skeleton) return fail("Skeleton load failed: " + m_skeletonAsset);

        AnimationGraphCompileContext compileContext;
        compileContext.targetSkeleton = &*skeleton;
        compileContext.loadAnimation = [this](std::string_view path,
                                              AnimationClipSourceData& result,
                                              std::string* error) {
            const std::string assetPath(path);
            const auto file = m_panelContext->resolveAssetFile(assetPath);
            if (!file) {
                if (error) *error = "Animation clip asset is missing: " + assetPath;
                return false;
            }
            const auto* clipAsset = m_panelContext->assetRegistry->LookupByPath(*file);
            if (!clipAsset || clipAsset->type != AssetType::AnimationClip) {
                if (error) *error = "Selected asset is not an Animation Clip: " + assetPath;
                return false;
            }
            auto clip = LumaAnimationIO::ReadAnimation(*file, error);
            if (!clip) return false;
            result.clip = std::move(*clip);
            const AssetData* sourceAsset = m_panelContext->assetRegistry->LookupByMetadataGuid(
                result.clip.skeletonAsset);
            if (!sourceAsset) sourceAsset = m_panelContext->assetRegistry->Lookup(result.clip.skeletonAsset);
            if (!sourceAsset || sourceAsset->type != AssetType::Skeleton) {
                if (error) *error = "Animation source skeleton asset is missing: " + assetPath;
                return false;
            }
            const auto source = LumaSkeletonIO::ReadSkeleton(sourceAsset->packagePath);
            if (!source) {
                if (error) *error = "Animation source skeleton could not be read: " + assetPath;
                return false;
            }
            result.sourceSkeleton = *source;
            result.sourceSkeletonPath = sourceAsset->packagePath.string();
            return true;
        };
        // Cross-character playback: when name-based retargeting fails (a
        // differently-named source skeleton), route the clip through the Luma
        // rig via each skeleton's ".lrig" sidecar.
        compileContext.retargetThroughRig =
            [targetPkg = *skeletonFile, targetSkel = &*skeleton](
                const AnimationClipSourceData& src, LumaAnimationClipData& out,
                std::string* error) {
                return Editor::RetargetClipThroughRigSidecars(
                    targetPkg, *targetSkel, src.sourceSkeletonPath, src.sourceSkeleton, src.clip, out,
                    error);
            };

        CompiledAnimationGraph compiled;
        AnimationGraphDiagnostic diagnostic;
        if (!CompileAnimationBlueprintDocument(m_document, compileContext, compiled, &diagnostic))
            return fail(diagnostic.message.empty() ? "Animation graph compilation failed"
                                                    : diagnostic.message);
        const std::string previewClip = compiled.animationAssetPath;
        AnimationInstance previewInstance;
        std::string runtimeError;
        if (!previewInstance.Initialize(std::move(compiled), &runtimeError) ||
            !previewInstance.Evaluate(*skeleton, 0.0, m_previewRuntimePose, &runtimeError))
            return fail("Animation runtime initialization failed: " + runtimeError);
        m_previewClip = previewClip;
        m_previewSkeletonAsset = m_skeletonAsset;
        m_previewRuntimeSkeleton = *skeleton;
        m_previewRuntime = std::move(previewInstance);
        m_previewRuntimeActive = true;
        m_previewStartTime = ui.time();
        m_previewLastTime = ui.time();
        m_compiled = true;
        LogCompile(state->type == "StateMachine"
                       ? "Compiled successfully. State machine is playing in the viewport."
                       : m_previewClip.empty()
                       ? "Compiled successfully. Previewing the reference pose."
                       : state->type == "AnimationState"
                             ? "Compiled successfully. State machine starts with " + m_previewClip + "."
                             : state->type == "BlendPoses"
                                   ? "Compiled successfully. Evaluating and blending both connected poses."
                                   : state->type == "BlendSpace1D" || state->type == "BlendSpace2D"
                                         ? "Compiled successfully. Evaluating the Blend Space from its runtime parameters."
                                   : "Compiled successfully. Previewing Sequence Player using " + m_previewClip + ".");
        return true;
    }
    if (!state || state->type != "AnimationState")
        return fail("Output Pose must be connected to a supported pose node.");
    const auto clipProperty = state->properties.find("clip");
    if (clipProperty == state->properties.end() || clipProperty->second.AsString().empty())
        return fail("The default Animation State has no animation clip assigned.");
    const std::string clipPath = clipProperty->second.AsString();

    const auto skeletonFile = m_panelContext->resolveAssetFile(m_skeletonAsset);
    const auto clipFile = m_panelContext->resolveAssetFile(clipPath);
    if (!skeletonFile) return fail("Skeleton asset is missing: " + m_skeletonAsset);
    if (!clipFile) return fail("Animation clip asset is missing: " + clipPath);
    const auto* skeletonAsset = m_panelContext->assetRegistry->LookupByPath(*skeletonFile);
    const auto* clipAsset = m_panelContext->assetRegistry->LookupByPath(*clipFile);
    if (!skeletonAsset || skeletonAsset->type != AssetType::Skeleton)
        return fail("The assigned asset is not a Skeleton: " + m_skeletonAsset);
    if (!clipAsset || clipAsset->type != AssetType::AnimationClip)
        return fail("The selected asset is not an Animation Clip: " + clipPath);

    std::string error;
    const auto skeleton = LumaSkeletonIO::ReadSkeleton(*skeletonFile);
    if (!skeleton) return fail("Skeleton load failed: " + m_skeletonAsset);
    const auto animation = LumaAnimationIO::ReadAnimation(*clipFile, &error);
    if (!animation) return fail("Animation load failed: " + error);
    const AssetData* clipSkeleton = m_panelContext->assetRegistry->LookupByMetadataGuid(animation->skeletonAsset);
    if (!clipSkeleton) clipSkeleton = m_panelContext->assetRegistry->Lookup(animation->skeletonAsset);
    if (!clipSkeleton || clipSkeleton->type != AssetType::Skeleton)
        return fail("Animation source skeleton asset is missing: " + clipPath);
    if (clipSkeleton->packagePath != skeletonAsset->packagePath) {
        const auto sourceSkeleton = LumaSkeletonIO::ReadSkeleton(clipSkeleton->packagePath);
        LumaAnimationClipData retargeted;
        if (!sourceSkeleton ||
            !RetargetAnimationToSkeleton(*sourceSkeleton, *skeleton, *animation,
                                         retargeted, &error))
            return fail("Animation rig is incompatible with this blueprint: " +
                        (error.empty() ? std::string("source skeleton could not be loaded") : error));
    }

    for (const auto& candidate : rootGraph.Nodes()) {
        if (candidate.type != "Transition") continue;
        if (!rootGraph.Source({candidate.id, 0}) || !rootGraph.Source({candidate.id, 1}))
            return fail("Every State Transition needs both From State and To State connected.");
        const auto duration = candidate.properties.find("duration");
        if (duration != candidate.properties.end() &&
            (!std::isfinite(duration->second.AsFloat()) || duration->second.AsFloat() < 0.0 ||
             duration->second.AsFloat() > 60.0))
            return fail("A State Transition has an invalid blend duration.");
    }

    if (!m_previewAnimationBlueprint.empty() && m_previewAnimationBlueprint != m_assetPath) {
        std::string previewError;
        if (!LoadPreviewAnimationBlueprint(m_previewAnimationBlueprint, ui.time(), &previewError))
            return fail("Preview Animation Blueprint could not be loaded: " + previewError);
    } else {
        m_previewClip = clipPath;
        m_previewSkeletonAsset = m_skeletonAsset;
        m_previewStartTime = ui.time();
    }
    m_compiled = true;
    LogCompile("Compiled successfully. Previewing " +
               (m_previewAnimationBlueprint.empty() || m_previewAnimationBlueprint == m_assetPath
                    ? "default state using " + clipPath
                    : "selected Preview Animation Blueprint '" + m_previewAnimationBlueprint + "'") + ".");
    return true;
}


} // namespace Luma

