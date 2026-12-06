#include "AnimationBlueprintEditor.h"
#include "AnimationBlueprintEditorInternal.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>

#include "Luma/Asset/LumaAnimation.h"
#include "Luma/Asset/LumaSkeletalMesh.h"
#include "Luma/Scene/AnimationGraph.h"
#include "Luma/Scene/AnimationSystem.h"
#include "RigRetarget.h"
#include "Luma/Slate/Icons.h"
#include "Luma/Slate/Menu.h"

namespace Luma {
void AnimationBlueprintEditor::DrawPreviewSettings(Slate::Context& ui, const Slate::Rect& area) {
    const auto& theme = ui.theme();
    ui.Panel(area, theme.panelBg);
    if (area.w < 40.0f || area.h < 48.0f) return;

    const f32 inset = 8.0f;
    const Slate::Rect search{area.x + inset, area.y + 7.0f, area.w - inset * 2.0f, 26.0f};
    ui.SearchBox(Slate::Context::ID("labg.preview-settings.search." + m_assetPath), search,
                 m_previewSettingsSearch, "Search Preview Settings");

    const Slate::Rect body{area.x + inset, search.Bottom() + 5.0f,
                           std::max(0.0f, area.w - inset * 2.0f),
                           std::max(0.0f, area.Bottom() - search.Bottom() - 12.0f)};

    const std::string query = [&] {
        std::string value = m_previewSettingsSearch;
        std::transform(value.begin(), value.end(), value.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return value;
    }();
    auto matches = [&](std::string_view label) {
        if (query.empty()) return true;
        std::string value(label);
        std::transform(value.begin(), value.end(), value.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return value.find(query) != std::string::npos;
    };

    const std::vector<std::string> controllerOptions{"Default", "Preview Controller"};
    const std::vector<std::string> applicationOptions{"Linked Layers", "Use Animation Blueprint"};
    const std::vector<std::string> lightingOptions{"Studio", "Scene"};
    const std::vector<std::string> meshOptions = [&] {
        std::vector<std::string> values{"Skeleton Default"};
        if (m_panelContext && m_panelContext->listMeshes && m_panelContext->isSkeletalMesh) {
            for (const std::string& path : m_panelContext->listMeshes())
                if (m_panelContext->isSkeletalMesh(path)) values.push_back(path);
        }
        return values;
    }();

    const Slate::Rect content{body.x, body.y, std::max(0.0f, body.w - 10.0f), body.h};
    f32 contentHeight = 9.0f * 29.0f;
    auto countSection = [&](bool open, std::initializer_list<std::pair<std::string_view, f32>> rows) {
        for (const auto& [label, height] : rows)
            if (open && matches(label)) contentHeight += height;
    };
    countSection(m_animationSettingsOpen, {{"Preview Controller", 32.0f}});
    countSection(m_meshSettingsOpen, {{"Preview Mesh (Animation Blueprint)", 72.0f}, {"Apply To Asset", 32.0f}});
    countSection(m_blueprintSettingsOpen, {{"Preview Animation Blueprint", 72.0f},
                                           {"Application Method", 32.0f}, {"Linked Anim Graph Tag", 32.0f}});
    countSection(m_additionalMeshesOpen, {{"Allow Different Skeletons", 32.0f},
                                          {"Allow Custom Anim BP", 32.0f}});
    if (m_additionalMeshesOpen && meshOptions.size() > 1) {
        if (matches("Additional Mesh")) contentHeight += 72.0f;
        if (matches("Add Mesh")) contentHeight += 32.0f;
        contentHeight += static_cast<f32>(m_additionalMeshes.size()) * 30.0f;
    }
    countSection(m_profileSettingsOpen, {{"Profile Name", 32.0f}, {"Shared Profile", 32.0f},
                                         {"Profile Info", 39.0f}});
    countSection(m_lightingSettingsOpen, {{"Lighting Rig", 32.0f}});
    countSection(m_environmentSettingsOpen, {{"Show Sky", 32.0f}, {"Show Floor", 32.0f}});
    countSection(m_postProcessingSettingsOpen, {{"Enable Post Processing", 32.0f}});
    countSection(m_editingSettingsOpen, {{"Reset View", 32.0f}});
    m_previewSettingsScroll = ui.VerticalScroll(
        Slate::Context::ID("labg.preview-settings.scroll." + m_assetPath), body,
        std::max(body.h, contentHeight), m_previewSettingsScroll);
    ui.PushClip(body);

    f32 y = body.y - m_previewSettingsScroll;
    auto section = [&](std::string_view label, bool& open) {
        const Slate::Rect header{content.x, y, content.w, 25.0f};
        const bool clicked = ui.CollapsingHeader(
            Slate::Context::ID("labg.preview-settings.section." + m_assetPath + "." + std::string(label)),
            header, label, open);
        (void)clicked;
        y += 29.0f;
        return open;
    };
    auto row = [&](std::string_view label, f32 height = 28.0f) {
        const Slate::Rect line{content.x, y, content.w, height};
        y += height + 4.0f;
        const Slate::Rect field = ui.PropertyRow(line, label,
                                                  std::min(184.0f, line.w * 0.47f));
        ui.Panel({field.x - 7.0f, line.y, 1.0f, line.h}, theme.propertyDivider);
        return field;
    };
    auto dropdown = [&](std::string_view label, std::string_view id,
                        const std::vector<std::string>& items, int& selected) {
        if (!matches(label) || items.empty()) return false;
        const Slate::Rect field = row(label);
        const int next = ui.Combo(
            Slate::Context::ID("labg.preview-settings." + m_assetPath + "." + std::string(id)),
            field, items, selected);
        if (next >= 0 && next < static_cast<int>(items.size()) && next != selected) {
            selected = next;
            return true;
        }
        return false;
    };
    auto checkbox = [&](std::string_view label, std::string_view id, bool& value) {
        if (!matches(label)) return false;
        const Slate::Rect field = row(label);
        const Slate::Rect box{field.x + field.w - 22.0f, field.y, 22.0f, field.h};
        return ui.Checkbox(
            Slate::Context::ID("labg.preview-settings." + m_assetPath + "." + std::string(id)),
            box, "", value);
    };
    auto textField = [&](std::string_view label, std::string_view id, std::string& value) {
        if (!matches(label)) return false;
        const Slate::Rect field = row(label);
        return ui.EditableText(
            Slate::Context::ID("labg.preview-settings." + m_assetPath + "." + std::string(id)),
            field, value).changed;
    };
    auto button = [&](std::string_view label, std::string_view id) {
        if (!matches(label)) return false;
        const Slate::Rect buttonRect{content.x + 4.0f, y, content.w - 8.0f, 27.0f};
        y += 32.0f;
        return ui.Button(
            Slate::Context::ID("labg.preview-settings." + m_assetPath + "." + std::string(id)),
            buttonRect, label);
    };

    auto shortAssetName = [](std::string_view path) {
        const usize slash = path.find_last_of("/\\");
        std::string name(path.substr(slash == std::string_view::npos ? 0 : slash + 1));
        const usize dot = name.find_last_of('.');
        if (dot != std::string::npos) name.resize(dot);
        return name;
    };
    auto thumbnailPathForAsset = [](const std::string& path, bool animationBlueprint,
                                    const std::function<std::optional<std::filesystem::path>(const std::string&)>& resolver,
                                    const std::function<std::string(const std::string&)>& previewMeshForSkeleton) {
        if (animationBlueprint && resolver) {
            if (const auto file = resolver(path)) {
                const AnimationBlueprintDocument document = LABGEditorDetail::ReadDocument(*file);
                const auto* root = document.FindGraph(document.RootGraphId());
                if (!root) return path;
                const MaterialGraph::Graph& graph = root->graph;
                const auto* output = graph.Find(graph.OutputNode());
                if (output) {
                    std::string meshPath;
                    if (const auto mesh = output->properties.find("previewMesh");
                        mesh != output->properties.end()) meshPath = mesh->second.AsString();
                    if (meshPath.empty()) {
                        if (const auto skeleton = output->properties.find("skeletonAsset");
                            skeleton != output->properties.end() && previewMeshForSkeleton)
                            meshPath = previewMeshForSkeleton(skeleton->second.AsString());
                    }
                    if (!meshPath.empty()) return meshPath;
                }
            }
        }
        return path;
    };
    auto assetPicker = [&](std::string_view label, std::string_view id,
                           const std::vector<std::string>& items, std::string& selected,
                           std::string_view sentinel, Slate::Icon fallback) {
        if (!matches(label) || items.empty()) return;
        const Slate::Rect line{content.x, y, content.w, 68.0f};
        y += 72.0f;
        const f32 labelWidth = std::min(150.0f, content.w * 0.40f);
        const Slate::Rect field = ui.PropertyRow(line, label, labelWidth, 64.0f);
        ui.Panel({field.x - 7.0f, line.y, 1.0f, line.h}, theme.propertyDivider);
        const std::string picked = selected.empty() ? std::string(sentinel) : selected;
        const auto found = std::find(items.begin(), items.end(), picked);
        const usize selectedIndex = found == items.end() ? 0u : static_cast<usize>(found - items.begin());
        const f32 thumbSize = std::min(60.0f, field.h - 4.0f);
        const Slate::Rect preview{field.x + 1.0f, field.y + 1.0f, thumbSize, thumbSize};
        const Slate::Rect picker{preview.Right() + 4.0f, field.y, std::max(0.0f, field.Right() - preview.Right() - 4.0f), field.h};
        const u64 pickerId = Slate::Context::ID("labg.preview-settings." + m_assetPath + "." + std::string(id));
        const bool open = ui.IsMenuOpen(pickerId);
        ui.PanelRoundedBordered(preview, theme.surface2, open ? theme.focusRing : theme.outline,
                                theme.radius.sm, theme.border.hairline);
        const bool isBlueprintPicker = id == "animation-blueprint";
        const auto thumbnailProvider = m_panelContext ? m_panelContext->assetThumbnail
            : std::function<TextureHandle(const std::string&)>{};
        const auto resolver = m_panelContext ? m_panelContext->resolveAssetFile
            : std::function<std::optional<std::filesystem::path>(const std::string&)>{};
        const auto previewMeshForSkeleton = m_panelContext ? m_panelContext->previewMeshForSkeleton
            : std::function<std::string(const std::string&)>{};
        if (selectedIndex < items.size() && items[selectedIndex] != sentinel && thumbnailProvider) {
            const std::string thumbnailPath = thumbnailPathForAsset(items[selectedIndex], isBlueprintPicker,
                                                                    resolver, previewMeshForSkeleton);
            if (const TextureHandle thumbnail = thumbnailProvider(thumbnailPath))
                ui.Image(thumbnail, preview.Inset(2.0f, 2.0f));
            else
                Slate::DrawIcon(ui, preview.Inset(3.0f, 3.0f), fallback, theme.textDim);
        } else {
            Slate::DrawIcon(ui, preview.Inset(3.0f, 3.0f), fallback, theme.textDim);
        }
        const std::string displayName = selectedIndex < items.size() && items[selectedIndex] != sentinel
            ? shortAssetName(items[selectedIndex]) : std::string(sentinel);
        if (ui.Button(pickerId, picker, "")) {
            const auto openAsset = m_panelContext ? m_panelContext->onOpenAsset
                                                  : std::function<void(const std::string&)>{};
            const auto browseAsset = m_panelContext ? m_panelContext->onBrowseToAsset
                                                    : std::function<void(const std::string&)>{};
            Slate::Context* const context = &ui;
            const bool loadsPreviewBlueprint = id == "animation-blueprint";
            Slate::MenuBuilder menu;
            menu.BeginSection("Current Asset");
            const bool hasCurrentAsset = selectedIndex < items.size() && items[selectedIndex] != sentinel;
            menu.AddEntry("Edit", Slate::Icon::Browse,
                          [openAsset, picked] { if (openAsset && picked != "None" && picked != "Skeleton Default" && picked != "Select Mesh") openAsset(picked); },
                          {.tooltip = "Open the selected asset.", .enabled = hasCurrentAsset});
            menu.AddEntry("Copy", Slate::Icon::Duplicate,
                          [context, picked] { if (picked != "None" && picked != "Skeleton Default" && picked != "Select Mesh") context->SetClipboardText(picked); },
                          {.tooltip = "Copy the selected asset reference.", .enabled = hasCurrentAsset});
            const std::string clipboardAsset = ui.ClipboardText();
            const bool canPaste = std::find(items.begin(), items.end(), clipboardAsset) != items.end() &&
                                  clipboardAsset != sentinel;
            menu.AddEntry("Paste", Slate::Icon::Plus,
                          [this, target = &selected, clipboardAsset, loadsPreviewBlueprint] {
                              *target = clipboardAsset;
                              m_previewSettingsPendingCommit = true;
                              if (loadsPreviewBlueprint) m_previewBlueprintLoadPending = true;
                              m_dirty = true;
                          },
                          {.tooltip = "Assign the compatible asset reference from the clipboard.", .enabled = canPaste});
            menu.AddEntry("Clear", Slate::Icon::Trash,
                          [this, target = &selected, loadsPreviewBlueprint] {
                              target->clear();
                              m_previewSettingsPendingCommit = true;
                              if (loadsPreviewBlueprint) m_previewBlueprintLoadPending = true;
                              m_dirty = true;
                          },
                          {.tooltip = "Clear the selected asset.", .enabled = hasCurrentAsset});
            menu.EndSection();

            menu.BeginSection("Browse");
            for (const std::string& path : items) {
                const bool isSentinel = path == sentinel;
                const std::string thumbnailPath = isSentinel ? std::string{}
                    : thumbnailPathForAsset(path, isBlueprintPicker, resolver, previewMeshForSkeleton);
                Slate::MenuIcon icon = isSentinel
                    ? Slate::MenuIcon(fallback)
                    : Slate::MenuIcon::Thumbnail([thumbnailProvider, thumbnailPath] {
                          return thumbnailProvider ? thumbnailProvider(thumbnailPath) : TextureHandle{0};
                      }, fallback);
                Slate::MenuEntryOptions options;
                options.checked = path == picked;
                options.tooltip = isSentinel ? std::string(sentinel) : path;
                menu.AddEntry(isSentinel ? std::string(sentinel) : shortAssetName(path),
                              std::move(icon), [this, target = &selected, path, isSentinel,
                                                loadsPreviewBlueprint] {
                                  *target = isSentinel ? std::string{} : path;
                                  m_previewSettingsPendingCommit = true;
                                  if (loadsPreviewBlueprint) m_previewBlueprintLoadPending = true;
                                  m_dirty = true;
                              }, std::move(options));
            }
            menu.EndSection();
            Slate::MenuOptions options;
            options.searchable = true;
            options.searchHint = "Search Assets";
            options.iconSize = 44.0f;
            options.maxHeight = ui.displayHeight() * 0.45f;
            options.searchActionIcon = Slate::Icon::Browse;
            options.searchActionTooltip = "Browse to Asset";
            options.searchAction = [browseAsset, picked, hasCurrentAsset] {
                if (hasCurrentAsset && browseAsset) browseAsset(picked);
            };
            ui.OpenMenuBelow(pickerId, picker, menu.Build(), options);
        }
        ui.PanelRoundedBordered(picker, theme.fieldBg,
                                open ? theme.focusRing : theme.outline,
                                theme.radius.sm, theme.border.hairline);
        const f32 textWidth = std::max(0.0f, picker.w - 40.0f);
        std::string fitted = displayName;
        while (!fitted.empty() && ui.uiFont().Measure(fitted).x > textWidth)
            fitted.pop_back();
        if (fitted != displayName && fitted.size() > 3) {
            fitted.resize(fitted.size() - 3);
            fitted += "...";
        }
        ui.LabelIn({picker.x + 3.0f, picker.y, textWidth + 12.0f, picker.h}, fitted, theme.text);
        Slate::DrawIcon(ui, {picker.Right() - 21.0f, picker.y + 6.0f, 16.0f, 16.0f},
                        open ? Slate::Icon::ChevronUp : Slate::Icon::ChevronDown, theme.textDim);
        ui.Tooltip(pickerId ^ 0x7710ull, picker,
                   selected.empty() ? std::string(sentinel) : selected);
    };

    bool changed = m_previewSettingsPendingCommit;
    m_previewSettingsPendingCommit = false;
    if (m_previewBlueprintLoadPending) {
        m_previewBlueprintLoadPending = false;
        if (m_previewAnimationBlueprint.empty()) {
            m_previewSkeletonAsset = m_skeletonAsset;
            m_previewClip.clear();
            m_compiled = false;
        } else {
            std::string error;
            if (!LoadPreviewAnimationBlueprint(m_previewAnimationBlueprint, ui.time(), &error)) {
                m_previewSkeletonAsset = m_skeletonAsset;
                m_previewClip.clear();
                m_compiled = false;
                LogCompile("Preview Animation Blueprint could not be loaded: " + error, true);
            }
        }
    }
    if (section("Animation", m_animationSettingsOpen))
        changed |= dropdown("Preview Controller", "controller", controllerOptions, m_previewController);

    if (section("Mesh", m_meshSettingsOpen)) {
        assetPicker("Preview Mesh (Animation Blueprint)", "mesh", meshOptions,
                    m_previewMesh, "Skeleton Default", Slate::Icon::SkeletalMesh);
        if (button("Apply To Asset", "apply-mesh")) {
            auto* root = m_document.FindGraph(m_document.RootGraphId());
            auto* output = root ? root->graph.Find(root->graph.OutputNode()) : nullptr;
            if (output) output->properties["previewMesh"] = MaterialGraph::PropertyValue(m_previewMesh);
            m_dirty = true;
            std::string error;
            if (Save(&error)) LogCompile("Applied preview mesh settings to " + m_assetPath + ".");
            else LogCompile("Could not apply preview settings: " + error, true);
        }
    }

    if (section("Animation Blueprint", m_blueprintSettingsOpen)) {
        std::vector<std::string> blueprints;
        if (m_panelContext && m_panelContext->listAnimationBlueprints)
            blueprints = m_panelContext->listAnimationBlueprints();
        blueprints.insert(blueprints.begin(), "None");
        if (std::find(blueprints.begin(), blueprints.end(), m_assetPath) == blueprints.end())
            blueprints.push_back(m_assetPath);
        assetPicker("Preview Animation Blueprint", "animation-blueprint", blueprints,
                    m_previewAnimationBlueprint, "None", Slate::Icon::AnimationClip);
        changed |= dropdown("Application Method", "application-method", applicationOptions,
                           m_applicationMethod);
        changed |= textField("Linked Anim Graph Tag", "linked-tag", m_linkedAnimGraphTag);
    }

    if (section("Additional Meshes", m_additionalMeshesOpen)) {
        changed |= checkbox("Allow Different Skeletons", "different-skeletons", m_allowDifferentSkeletons);
        changed |= checkbox("Allow Custom Anim BP", "custom-animation-blueprint",
                            m_allowCustomAnimationBlueprint);
        std::vector<std::string> addOptions{"Select Mesh"};
        addOptions.insert(addOptions.end(), meshOptions.begin() + 1, meshOptions.end());
        if (m_additionalMeshCandidate.empty() && addOptions.size() > 1)
            m_additionalMeshCandidate = addOptions[1];
        if (matches("Additional Mesh")) {
            assetPicker("Additional Mesh", "additional-candidate", addOptions,
                        m_additionalMeshCandidate, "Select Mesh", Slate::Icon::SkeletalMesh);
        }
        if (addOptions.size() > 1) {
            if (button("Add Mesh", "add-mesh")) {
                if (!m_additionalMeshCandidate.empty() &&
                    std::find(m_additionalMeshes.begin(), m_additionalMeshes.end(), m_additionalMeshCandidate) ==
                    m_additionalMeshes.end()) {
                    m_additionalMeshes.push_back(m_additionalMeshCandidate);
                    changed = true;
                }
            }
        }
        for (usize i = 0; i < m_additionalMeshes.size(); ++i) {
            const Slate::Rect line{content.x, y, content.w, 27.0f};
            y += 30.0f;
            const Slate::Rect thumb{line.x + 2.0f, line.y + 2.0f, 23.0f, 23.0f};
            ui.PanelRoundedBordered(thumb, theme.surface2, theme.outline,
                                    theme.radius.sm, theme.border.hairline);
            if (m_panelContext && m_panelContext->assetThumbnail) {
                if (const TextureHandle texture = m_panelContext->assetThumbnail(m_additionalMeshes[i]))
                    ui.Image(texture, thumb.Inset(2.0f, 2.0f));
            }
            const std::string itemName = shortAssetName(m_additionalMeshes[i]);
            ui.LabelIn({thumb.Right() + 6.0f, line.y, line.w - 82.0f, line.h}, itemName, theme.textDim);
            ui.Tooltip(Slate::Context::ID("labg.preview-settings.additional-mesh.tip." + m_assetPath +
                                          std::to_string(i)), thumb, m_additionalMeshes[i]);
            const Slate::Rect remove{line.Right() - 28.0f, line.y + 1.0f, 26.0f, 25.0f};
            if (ui.Button(Slate::Context::ID("labg.preview-settings.remove-mesh." + m_assetPath +
                                               std::to_string(i)), remove, "×")) {
                m_additionalMeshes.erase(m_additionalMeshes.begin() + static_cast<isize>(i));
                changed = true;
                break;
            }
        }
    }

    if (section("Settings", m_profileSettingsOpen)) {
        changed |= textField("Profile Name", "profile-name", m_profileName);
        changed |= checkbox("Shared Profile", "shared-profile", m_sharedProfile);
        if (matches("Profile Info")) {
            const Slate::Rect note{content.x + 6.0f, y, content.w - 12.0f, 36.0f};
            y += 39.0f;
            ui.LabelIn(note, "Preview settings are stored with this Animation Blueprint.", theme.textDim);
        }
    }

    if (section("Lighting", m_lightingSettingsOpen))
        changed |= dropdown("Lighting Rig", "lighting", lightingOptions, m_lightingMode);
    if (section("Environment", m_environmentSettingsOpen)) {
        changed |= checkbox("Show Sky", "show-sky", m_previewShowSky);
        changed |= checkbox("Show Floor", "show-floor", m_previewShowFloor);
    }
    if (section("Post Processing", m_postProcessingSettingsOpen))
        changed |= checkbox("Enable Post Processing", "post-processing", m_previewPostProcessing);
    if (section("Editing", m_editingSettingsOpen) && button("Reset View", "reset-view")) {
        m_previewYaw = 0.6f;
        m_previewPitch = 0.2f;
        m_previewZoom = 1.0f;
        m_previewPanX = 0.0f;
        m_previewPanY = 0.0f;
    }

    ui.PopClip();
    if (changed) {
        auto* root = m_document.FindGraph(m_document.RootGraphId());
        if (auto* output = root ? root->graph.Find(root->graph.OutputNode()) : nullptr) {
            output->properties["previewMesh"] = MaterialGraph::PropertyValue(m_previewMesh);
            output->properties["previewAnimationBlueprint"] =
                MaterialGraph::PropertyValue(m_previewAnimationBlueprint);
            output->properties["linkedAnimGraphTag"] = MaterialGraph::PropertyValue(m_linkedAnimGraphTag);
            output->properties["previewProfileName"] = MaterialGraph::PropertyValue(m_profileName);
            output->properties["allowDifferentSkeletons"] =
                MaterialGraph::PropertyValue(m_allowDifferentSkeletons);
            output->properties["allowCustomAnimationBlueprint"] =
                MaterialGraph::PropertyValue(m_allowCustomAnimationBlueprint);
            output->properties["sharedPreviewProfile"] = MaterialGraph::PropertyValue(m_sharedProfile);
            output->properties["previewShowSky"] = MaterialGraph::PropertyValue(m_previewShowSky);
            output->properties["previewShowFloor"] = MaterialGraph::PropertyValue(m_previewShowFloor);
            output->properties["previewPostProcessing"] = MaterialGraph::PropertyValue(m_previewPostProcessing);
            output->properties["applicationMethod"] = MaterialGraph::PropertyValue(m_applicationMethod);
            output->properties["previewController"] = MaterialGraph::PropertyValue(m_previewController);
            output->properties["previewLightingMode"] = MaterialGraph::PropertyValue(m_lightingMode);
            std::string packed;
            for (const std::string& mesh : m_additionalMeshes) {
                if (!packed.empty()) packed.push_back('\n');
                packed += mesh;
            }
            output->properties["additionalMeshes"] = MaterialGraph::PropertyValue(std::move(packed));
        }
        m_dirty = true;
    }
}

bool AnimationBlueprintEditor::LoadPreviewAnimationBlueprint(std::string_view assetPath,
                                                              f64 currentTime,
                                                              std::string* error) {
    const auto fail = [error](std::string message) {
        if (error) *error = std::move(message);
        return false;
    };
    if (!m_panelContext || !m_panelContext->assetRegistry || !m_panelContext->resolveAssetFile)
        return fail("Asset services are unavailable.");
    const auto blueprintFile = m_panelContext->resolveAssetFile(std::string(assetPath));
    if (!blueprintFile) return fail("Animation Blueprint asset is missing: " + std::string(assetPath));
    if (blueprintFile->extension() != ".labg")
        return fail("The selected asset is not an Animation Blueprint.");

    const AnimationBlueprintDocument document = LABGEditorDetail::ReadDocument(*blueprintFile);
    const auto* root = document.FindGraph(document.RootGraphId());
    if (!root) return fail("The selected blueprint has no root graph.");
    const MaterialGraph::Graph& graph = root->graph;
    const auto* output = graph.Find(graph.OutputNode());
    if (!output) return fail("The selected blueprint has no output node.");
    const auto skeletonSetting = output->properties.find("skeletonAsset");
    if (skeletonSetting == output->properties.end() || skeletonSetting->second.AsString().empty())
        return fail("The selected blueprint has no skeleton assigned.");
    const std::string skeletonPath = skeletonSetting->second.AsString();
    const auto source = graph.Source({graph.OutputNode(), 0});
    if (!source) return fail("The selected blueprint has no default animation state connected.");
    const auto* state = graph.Find(source->node);
    if (!state || state->type != "AnimationState")
        return fail("The selected blueprint default output is not an Animation State.");
    const auto clipSetting = state->properties.find("clip");
    if (clipSetting == state->properties.end() || clipSetting->second.AsString().empty())
        return fail("The selected blueprint default state has no animation clip.");
    const std::string clipPath = clipSetting->second.AsString();

    const auto skeletonFile = m_panelContext->resolveAssetFile(skeletonPath);
    const auto clipFile = m_panelContext->resolveAssetFile(clipPath);
    if (!skeletonFile) return fail("Skeleton asset is missing: " + skeletonPath);
    if (!clipFile) return fail("Animation clip asset is missing: " + clipPath);
    const AssetData* skeletonAsset = m_panelContext->assetRegistry->LookupByPath(*skeletonFile);
    const AssetData* clipAsset = m_panelContext->assetRegistry->LookupByPath(*clipFile);
    if (!skeletonAsset || skeletonAsset->type != AssetType::Skeleton)
        return fail("The selected blueprint skeleton asset is invalid.");
    if (!clipAsset || clipAsset->type != AssetType::AnimationClip)
        return fail("The selected default asset is not an Animation Clip.");

    std::string validationError;
    const auto skeleton = LumaSkeletonIO::ReadSkeleton(*skeletonFile);
    if (!skeleton) return fail("Could not read the selected blueprint skeleton.");
    const auto animation = LumaAnimationIO::ReadAnimation(*clipFile, &validationError);
    if (!animation) return fail("Could not read the selected blueprint animation: " + validationError);
    const AssetData* clipSkeleton = m_panelContext->assetRegistry->LookupByMetadataGuid(animation->skeletonAsset);
    if (!clipSkeleton) clipSkeleton = m_panelContext->assetRegistry->Lookup(animation->skeletonAsset);
    if (!clipSkeleton || clipSkeleton->type != AssetType::Skeleton)
        return fail("The selected animation's source skeleton asset is missing.");
    if (clipSkeleton->packagePath != skeletonAsset->packagePath) {
        const auto sourceSkeleton = LumaSkeletonIO::ReadSkeleton(clipSkeleton->packagePath);
        LumaAnimationClipData retargeted;
        // Accept the clip if it retargets by bone name, or — for a differently
        // named source skeleton — through the shared Luma rig.
        const bool compatible =
            sourceSkeleton &&
            (RetargetAnimationToSkeleton(*sourceSkeleton, *skeleton, *animation, retargeted,
                                         &validationError) ||
             Editor::RetargetClipThroughRigSidecars(*skeletonFile, *skeleton,
                                                     clipSkeleton->packagePath, *sourceSkeleton,
                                                     *animation, retargeted, &validationError));
        if (!compatible)
            return fail("The selected animation rig is incompatible with this blueprint: " +
                        (validationError.empty() ? std::string("source skeleton could not be loaded")
                                                 : validationError));
    }

    if (m_previewSkeletonAsset != skeletonPath) m_previewMesh.clear();
    m_previewSkeletonAsset = skeletonPath;
    m_previewClip = clipPath;
    m_previewRuntimeActive = false;
    m_previewRuntime.reset();
    m_previewRuntimePose.clear();
    m_previewStartTime = currentTime;
    m_compiled = true;
    LogCompile("Previewing '" + std::string(assetPath) + "' with " + clipPath + ".");
    return true;
}

void AnimationBlueprintEditor::DrawPreview(Slate::Context& ui, const Slate::Rect& area) {
    const auto& theme = ui.theme();
    ui.Panel(area, theme.windowBg);
    if (area.w < 8.0f || area.h < 8.0f) return;
    if (ui.mousePressed(0) && area.Contains(ui.mouse())) m_previewOrbiting = true;
    if (!ui.isMouseDown(0)) m_previewOrbiting = false;
    if ((ui.mousePressed(1) || ui.mousePressed(2)) && area.Contains(ui.mouse())) m_previewPanning = true;
    if (!ui.isMouseDown(1) && !ui.isMouseDown(2)) m_previewPanning = false;
    if (m_previewOrbiting) {
        m_previewYaw -= ui.mouseDelta().x * 0.01f;
        m_previewPitch = std::clamp(m_previewPitch + ui.mouseDelta().y * 0.01f, -1.35f, 1.35f);
        ui.RequestCursor(CursorShape::Hand);
    }
    if (m_previewPanning) {
        const f32 scale = 2.0f / std::max(1.0f, area.h) * m_previewZoom;
        m_previewPanX -= ui.mouseDelta().x * scale;
        m_previewPanY += ui.mouseDelta().y * scale;
        ui.RequestCursor(CursorShape::Hand);
    }
    if (area.Contains(ui.mouse()) && !ui.inputBlocked() && ui.scrollDelta() != 0.0f)
        m_previewZoom = std::clamp(m_previewZoom * std::exp(-ui.scrollDelta() * 0.12f), 0.2f, 8.0f);
    // Render above the visible panel size for a sharper downsampled viewport.
    const u32 renderWidth = std::min(2048u, std::max(1u, static_cast<u32>(area.w * 2.0f)));
    const u32 renderHeight = std::min(2048u, std::max(1u, static_cast<u32>(area.h * 2.0f)));
    if (m_previewRuntimeActive && m_previewRuntime) {
        const f64 now = ui.time();
        const f64 delta = std::clamp(now - m_previewLastTime, 0.0, 0.1);
        m_previewLastTime = now;
        std::string error;
        if (!m_previewRuntime->Evaluate(m_previewRuntimeSkeleton, delta,
                                        m_previewRuntimePose, &error)) {
            LogCompile("Preview evaluation failed: " + error, true);
            m_previewRuntimeActive = false;
        }
    }
    const TextureHandle image = m_panelContext && m_panelContext->renderSkeletalMeshPreview &&
                                        !m_previewSkeletonAsset.empty()
        ? (m_previewRuntimeActive && m_panelContext->renderSkeletalPosePreview
             ? m_panelContext->renderSkeletalPosePreview(m_previewSkeletonAsset, m_previewMesh,
                                                         m_previewRuntimePose,
                                                         m_previewYaw, m_previewPitch,
                                                         m_previewZoom, m_previewPanX, m_previewPanY,
                                                         renderWidth, renderHeight,
                                                         m_previewShowSky, m_previewShowFloor,
                                                         m_previewPostProcessing, m_lightingMode)
             : m_panelContext->renderSkeletalMeshPreview(m_previewSkeletonAsset, m_previewMesh, m_previewClip,
                                                     m_previewClip.empty() ? 0.0 : std::max(0.0, static_cast<f64>(ui.time()) - m_previewStartTime),
                                                     m_previewYaw, m_previewPitch,
                                                     m_previewZoom, m_previewPanX, m_previewPanY,
                                                     renderWidth, renderHeight,
                                                     m_previewShowSky, m_previewShowFloor,
                                                     m_previewPostProcessing, m_lightingMode))
        : 0;
    if (image) ui.Image(image, area);
    else ui.LabelIn(area, m_previewSkeletonAsset.empty() ? "Assign a skeleton to preview its character"
                                                   : "No preview mesh is assigned to this skeleton",
                    theme.textDim, Slate::Align::Center);
    const Slate::Vec2 origin{area.Right() - 42.0f, area.Bottom() - 42.0f};
    const f32 screenRight[3] = {std::cos(m_previewYaw), 0.0f, -std::sin(m_previewYaw)};
    const f32 screenUp[3] = {-std::sin(m_previewPitch) * std::sin(m_previewYaw),
                             std::cos(m_previewPitch),
                             -std::sin(m_previewPitch) * std::cos(m_previewYaw)};
    constexpr f32 axes[3][3] = {{1,0,0},{0,1,0},{0,0,1}};
    const Slate::Color colors[3] = {Slate::Color::RGB(235, 72, 62), Slate::Color::RGB(73, 208, 112),
                                    Slate::Color::RGB(74, 144, 238)};
    constexpr const char* labels[3] = {"X", "Y", "Z"};
    ui.PanelRounded({origin.x - 35.0f, origin.y - 35.0f, 70.0f, 70.0f},
                    Slate::Color::RGBA(10, 13, 18, 180), 35.0f);
    for (int i = 0; i < 3; ++i) {
        const f32 sx = axes[i][0] * screenRight[0] + axes[i][1] * screenRight[1] + axes[i][2] * screenRight[2];
        const f32 sy = axes[i][0] * screenUp[0] + axes[i][1] * screenUp[1] + axes[i][2] * screenUp[2];
        const Slate::Vec2 end{origin.x + sx * 24.0f, origin.y - sy * 24.0f};
        ui.drawList().AddLine(origin, end, colors[i], 2.5f);
        ui.LabelIn({end.x - 7.0f, end.y - 9.0f, 15.0f, 18.0f}, labels[i], colors[i], Slate::Align::Center, true);
    }
    ui.Tooltip(Slate::Context::ID("labg.preview." + m_assetPath), area,
               "Viewport\nLeft-drag: orbit\nRight- or middle-drag: pan\nWheel: zoom");
}


} // namespace Luma

