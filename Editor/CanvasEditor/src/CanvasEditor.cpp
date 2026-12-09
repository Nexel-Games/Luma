#include "Luma/CanvasEditor/CanvasEditor.h"

#include <algorithm>
#include <cmath>
#include <cctype>

#include "Luma/Slate/Theme.h"
#include "Luma/Slate/Icons.h"
#include "Luma/UI/UIElementTypeRegistry.h"

namespace Luma::CanvasEditor {
namespace {
std::string AssetLabel(const std::string& value) {
    return std::filesystem::path(value).filename().string();
}

Slate::Icon ElementIcon(std::string_view type) {
    if (type == "Text") return Slate::Icon::Font;
    if (type == "Image") return Slate::Icon::Image;
    if (type == "Container") return Slate::Icon::Folder;
    return Slate::Icon::File;
}

bool IsLocked(const UI::CanvasElementDefinition& element) {
    const auto* locked = element.preservedFields.Find("editorLocked");
    return locked && locked->AsBool();
}

void DrawAnchorDiagram(Slate::Context& ui, Slate::Rect bounds, Math::Vec2 min, Math::Vec2 max,
                       Slate::Color color) {
    auto position = [&](Math::Vec2 anchor) {
        return Slate::Vec2{bounds.x + bounds.w * anchor.x, bounds.y + bounds.h * anchor.y};
    };
    const auto a = position(min), b = position(max);
    ui.drawList().AddRectOutline(bounds, ui.theme().textDim.WithAlpha(130));
    if (a.x != b.x && a.y != b.y) {
        ui.PanelBordered({a.x, a.y, b.x - a.x, b.y - a.y}, color.WithAlpha(38), color);
    } else if (a.x != b.x || a.y != b.y) {
        ui.drawList().AddLine(a, b, color, 2.0f);
    }
    for (const auto p : {a, b})
        ui.PanelRounded({p.x - 2.5f, p.y - 2.5f, 5, 5}, color, 1.5f);
}
}

CanvasEditor::CanvasEditor(CanvasDocument document, CanvasEditorServices services)
    : m_document(std::move(document)), m_services(std::move(services)) {
    m_dock.AddPanel("surface", "Design Surface", [this](auto& ui, const auto& rect) { DrawDesignSurface(ui, rect); });
    m_dock.AddPanel("hierarchy", "Hierarchy", [this](auto& ui, const auto& rect) { DrawHierarchy(ui, rect); });
    m_dock.AddPanel("library", "Element Library", [this](auto& ui, const auto& rect) { DrawLibrary(ui, rect); });
    m_dock.AddPanel("details", "Details", [this](auto& ui, const auto& rect) { DrawInspector(ui, rect); });
    m_dock.AddPanel("timeline", "Animation Timeline", [this](auto& ui, const auto& rect) { DrawTimeline(ui, rect); });
    m_dock.DockRoot("surface");
    m_dock.DockWith("hierarchy", "surface", Slate::DockDir::Left, .2f);
    m_dock.DockWith("library", "hierarchy", Slate::DockDir::Down, .46f);
    m_dock.DockWith("details", "surface", Slate::DockDir::Right, .27f);
    m_dock.DockWith("timeline", "surface", Slate::DockDir::Down, .22f);
}

std::unique_ptr<CanvasEditor> CanvasEditor::Open(const std::filesystem::path& path,
                                                 CanvasEditorServices services,
                                                 std::string* error) {
    auto document = CanvasDocument::Open(path, error);
    if (!document) return {};
    return std::unique_ptr<CanvasEditor>(new CanvasEditor(std::move(*document), std::move(services)));
}

std::unique_ptr<CanvasEditor> CanvasEditor::Create(std::string name,
                                                   CanvasEditorServices services) {
    return std::unique_ptr<CanvasEditor>(
        new CanvasEditor(CanvasDocument::Create(std::move(name)), std::move(services)));
}

std::string CanvasEditor::Title() const {
    const auto name = m_document.Path().empty() ? m_document.Asset().name
                                                : m_document.Path().stem().string();
    return name + (m_document.IsDirty() ? " *" : "") + " - Canvas";
}

bool CanvasEditor::Save(std::string* error) {
    FinishTextEdit(true);
    const bool firstSave = m_document.Path().empty();
    bool saved = false;
    if (!firstSave) saved = m_document.Save(error);
    else if (m_services.requestSavePath) {
        const auto path = m_services.requestSavePath();
        if (!path) {
            if (error) *error = "Save cancelled";
            return false;
        }
        saved = m_document.SaveAs(*path, error);
    } else if (error) *error = "No save-path service is available";
    if (saved && firstSave && m_services.assetAssigned) m_services.assetAssigned(m_document.Path());
    return saved;
}

bool CanvasEditor::IsDirty() const {
    if (m_document.IsDirty()) return true;
    if (!m_textDraft) return false;
    const auto& draft = *m_textDraft;
    if (draft.target == TextTarget::AssetName)
        return !draft.value.empty() && draft.value != m_document.Asset().name;
    const auto* element = m_document.Asset().FindElement(draft.element);
    if (!element) return false;
    return draft.target == TextTarget::Name ? !draft.value.empty() && draft.value != element->name :
                                             draft.value != element->text.content;
}

void CanvasEditor::Draw(Slate::Context& ui, const Slate::Rect& area) {
    m_area = area;
    m_stageVisible = false;
    if (area.w < 250 || area.h < 170) return;
    const auto& theme = ui.theme();
    const float toolbarH = 40.0f;
    ui.Panel(area, theme.surface1);
    Slate::Rect toolbar{area.x, area.y, area.w, toolbarH};
    ui.Panel(toolbar, theme.surface2);
    float x = toolbar.x + 8.0f;
    auto button = [&](std::string_view label, Slate::Icon icon, bool enabled, auto action, f32 rotation = 0.0f) {
        const auto id = Slate::Context::ID(std::string("canvas.") + std::string(label));
        const Slate::Rect rect{x, toolbar.y + 6, 30, 28};
        if (enabled && ui.Button(id, rect, "")) action();
        Slate::DrawIcon(ui, rect.Inset(6, 5), icon, enabled ? theme.text : theme.textDisabled, rotation);
        ui.Tooltip(id, rect, label);
        x += 35.0f;
    };
    auto save = [&] { std::string error; m_status = Save(&error) ? "Saved" : error; };
    auto undo = [&] { if (m_document.Undo()) { m_selection.clear(); m_status = "Undid change"; } };
    auto redo = [&] { if (m_document.Redo()) { m_selection.clear(); m_status = "Redid change"; } };
    auto remove = [&] {
        if (m_document.RemoveElement(m_document.Selection())) {
            m_selection.clear();
            m_status = "Deleted element";
        }
    };
    if (!ui.textFieldFocused() && !ui.AnyMenuOpen()) {
        const auto selected = m_document.Selection();
        if (ui.ctrlDown()) {
            if (ui.keyPressed(83)) save();
            if (ui.keyPressed(90)) { if (ui.shiftDown()) redo(); else undo(); }
            if (ui.keyPressed(89)) redo();
            if (ui.keyPressed(68) && m_document.Duplicate(selected).IsValid()) m_selection.clear();
            if (ui.keyPressed(67) || ui.keyPressed(88)) {
                const auto data = m_document.Copy(selected);
                if (!data.empty()) {
                    ui.SetClipboardText(data);
                    if (ui.keyPressed(88)) remove();
                }
            }
            if (ui.keyPressed(86) && m_document.Paste(ui.ClipboardText(), selected).IsValid())
                m_selection.clear();
        }
        if (ui.keyDelete()) remove();
    }
    button("Save (Ctrl+S)", Slate::Icon::Save, true, save);
    x += 5;
    button("Undo (Ctrl+Z)", Slate::Icon::ArrowLeft, m_document.CanUndo(), undo);
    button("Redo (Ctrl+Y)", Slate::Icon::ArrowLeft, m_document.CanRedo(), redo, 3.14159265f);
    x += 5;
    button("Delete Element", Slate::Icon::Trash, m_document.Selection() != m_document.Asset().rootId, remove);
    const auto validation = m_document.Validate();
    const std::string validationText = validation.IsValid() ? "Valid" :
        std::to_string(validation.issues.size()) + " issue(s)";
    if (area.w >= 455) {
        ui.LabelIn({x + 4, toolbar.y, 95, toolbar.h}, validationText,
                   validation.IsValid() ? theme.textDim : theme.warning);
        ui.LabelIn({x + 104, toolbar.y, toolbar.Right() - x - 112, toolbar.h}, m_status,
                   theme.textDim, Slate::Align::Right);
    }

    if (m_animationPlaying) {
        const auto now = std::chrono::steady_clock::now();
        m_playhead += std::clamp(std::chrono::duration<f32>(now - m_animationClock).count(), 0.0f, .1f);
        m_animationClock = now;
        f32 duration = 0;
        for (const auto& track : m_document.Asset().animationTracks)
            if (!track.keys.empty()) duration = std::max(duration, track.keys.back().time);
        if (m_playhead >= duration) { m_playhead = duration; m_animationPlaying = false; }
    }
    m_dock.Draw(ui, {area.x, area.y + toolbarH, area.w, area.h - toolbarH});
    if (m_textDraft && !ui.IsFieldFocused(m_textDraft->widget)) FinishTextEdit(true);
    DrawAnchorPicker(ui);
    DrawColorDialog(ui);
}

void CanvasEditor::DrawHierarchy(Slate::Context& ui, const Slate::Rect& area) {
    const auto& theme = ui.theme();
    ui.PanelBordered(area, theme.surface1, theme.outline);
    ui.HeaderSeparator({area.x, area.y, area.w, 6.0f});
    const auto& asset = m_document.Asset();
    std::unordered_map<UI::ElementId, std::vector<const UI::CanvasElementDefinition*>> children;
    for (const auto& element : asset.elements) children[element.parent].push_back(&element);
    for (auto& item : children)
        std::stable_sort(item.second.begin(), item.second.end(), [](auto* a, auto* b) {
            return a->siblingIndex < b->siblingIndex;
        });
    const Slate::Rect list{area.x, area.y + 6, area.w, std::max(0.0f, area.h - 6)};
    m_treeScroll = ui.VerticalScroll(Slate::Context::ID("canvas.tree.scroll"), list,
                                    static_cast<f32>(asset.elements.size()) * 26, m_treeScroll);
    ui.PushClip(list);
    float y = list.y - m_treeScroll;
    auto row = [&](auto&& self, const UI::CanvasElementDefinition& element, f32 depth) -> void {
        const f32 inset = std::min(depth * 14.0f + 8.0f, list.w * 0.5f);
        const Slate::Rect box{list.x + inset, y, list.w - inset - 8, 25};
        const u64 id = Slate::Context::ID("canvas.tree." + std::to_string(element.id.high) +
                                         ":" + std::to_string(element.id.low));
        if (box.Bottom() > list.y && box.y < list.Bottom()) {
            const auto label = IsLocked(element) ? element.name + " (Locked)" : element.name;
            if (ui.Selectable(id, box, label, element.id == m_document.Selection())) {
                m_document.Select(element.id);
                m_selection.clear();
            }
            if (element.id != asset.rootId)
                ui.BeginDrag(id ^ 1, box, {"canvas/reparent", std::to_string(element.id.high) + ":" +
                            std::to_string(element.id.low), element.name});
            if (const auto* drop = ui.AcceptDrop(box, "canvas/reparent")) {
                for (const auto& source : asset.elements)
                    if (drop->data == std::to_string(source.id.high) + ":" + std::to_string(source.id.low))
                        m_document.Reparent(source.id, element.id);
            }
            if (box.Contains(ui.mouse()) && list.Contains(ui.mouse()) && ui.mousePressed(1)) {
                const auto elementId = element.id;
                Slate::MenuBuilder menu;
                menu.AddEntry("Duplicate", Slate::Icon::None, [this, elementId] { m_document.Duplicate(elementId); });
                menu.AddEntry("Move Up", Slate::Icon::None, [this, elementId] { m_document.Reorder(elementId, -1); });
                menu.AddEntry("Move Down", Slate::Icon::None, [this, elementId] { m_document.Reorder(elementId, 1); });
                menu.AddEntry("Delete", Slate::Icon::None, [this, elementId] { m_document.RemoveElement(elementId); });
                ui.OpenMenu(id ^ 2, ui.mouse(), menu.Build());
            }
        }
        y += 26;
        if (auto it = children.find(element.id); it != children.end())
            for (auto* child : it->second) self(self, *child, depth + 1);
    };
    if (const auto* root = asset.FindElement(asset.rootId)) row(row, *root, 0);
    ui.PopClip();
}

void CanvasEditor::DrawLibrary(Slate::Context& ui, const Slate::Rect& area) {
    const auto& theme = ui.theme();
    ui.PanelBordered(area, theme.surface1, theme.outline);
    ui.SearchBox(Slate::Context::ID("canvas.library.search"), {area.x + 8, area.y + 6, area.w - 16, 24},
                 m_librarySearch, "Search elements");
    ui.HeaderSeparator({area.x, area.y, area.w, 34.0f});
    auto lower = [](std::string value) {
        std::transform(value.begin(), value.end(), value.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return value;
    };
    auto types = UI::ElementTypes().All();
    const auto query = lower(m_librarySearch);
    std::erase_if(types, [&](const auto* type) {
        return type->id == "RootCanvas" ||
               lower(type->displayName + " " + type->category).find(query) == std::string::npos;
    });
    const Slate::Rect list{area.x + 8, area.y + 35, area.w - 16, std::max(0.0f, area.h - 39)};
    m_libraryScroll = ui.VerticalScroll(Slate::Context::ID("canvas.library.scroll"), list,
                                       static_cast<f32>(types.size()) * 28, m_libraryScroll);
    ui.PushClip(list);
    float y = list.y - m_libraryScroll;
    for (const auto* type : types) {
        const Slate::Rect item{list.x, y, list.w - 8, 25};
        const auto id = Slate::Context::ID("canvas.add." + type->id);
        if (item.Bottom() > list.y && item.y < list.Bottom()) {
            if (ui.IconTextButton(id, item, ElementIcon(type->id), type->displayName, theme.textDim)) {
                const auto& asset = m_document.Asset();
                const auto* selected = asset.FindElement(m_document.Selection());
                UI::ElementId parent = asset.rootId;
                if (selected && (selected->type == "Container" || selected->type == "Panel"))
                    parent = selected->id;
                const f32 inset = 32.0f + static_cast<f32>((asset.elements.size() - 1) % 8) * 24.0f;
                m_document.AddElement(type->id, parent, {}, {inset, inset});
                m_selection.clear();
            }
            ui.BeginDrag(id ^ 1, item, {"canvas/element", type->id, type->displayName});
        }
        y += 28;
    }
    ui.PopClip();
}

void CanvasEditor::DrawDesignSurface(Slate::Context& ui, const Slate::Rect& area) {
    ui.Panel(area, ui.theme().surface0);
    if (area.w < 190 || area.h < 140) return;
    m_stageVisible = true;
    // Brand mark, faint, bottom-right (behind the stage), matching the other
    // editor windows.
    if (m_services.watermarkFont) {
        const std::string_view mark = "LUMA CANVAS";
        const Slate::Vec2 sz = m_services.watermarkFont->Measure(mark);
        ui.drawList().PushClip(area);
        ui.drawList().AddText(*m_services.watermarkFont,
                              {area.Right() - sz.x - 28.0f, area.Bottom() - sz.y - 18.0f}, mark,
                              Slate::Color::RGBA(255, 255, 255, 26));
        ui.drawList().PopClip();
    }
    const auto& theme = ui.theme();
    const auto& asset = m_document.Asset();
    const auto id = Slate::Context::ID("canvas.surface");
    ui.Panel({area.x, area.y, area.w, 35}, theme.surface1);
    const auto cameras = m_services.cameras ? m_services.cameras() : std::vector<CanvasEditorServices::Camera>{};
    const auto currentCamera = std::find_if(cameras.begin(), cameras.end(),
                                            [&](const auto& camera) { return m_camera == camera.id; });
    const Slate::Rect previewSlot{area.x + 8, area.y + 4, 142, 26};
    if (ui.Button(id, previewSlot, "")) {
        auto choose = [this](int mode, std::optional<u32> camera = {}) {
            m_previewMode = mode;
            m_camera = camera;
            m_previewRevision = 0;
            m_pressedButton = {};
        };
        Slate::MenuBuilder menu;
        menu.BeginSection("Preview");
        menu.AddEntry("Canvas Only", Slate::Icon::Image, [choose] { choose(0); }, {.checked = m_previewMode == 0});
        menu.AddEntry("Active Camera", Slate::Icon::Camera, [choose] { choose(1); }, {.checked = m_previewMode == 1});
        menu.AddEntry("Interactive Preview", Slate::Icon::Play, [choose] { choose(3); }, {.checked = m_previewMode == 3});
        if (!cameras.empty()) menu.BeginSection("Scene Cameras");
        for (const auto& camera : cameras) {
            const bool selected = m_previewMode == 2 && m_camera == camera.id;
            const auto icon = selected && m_cameraTexture
                ? Slate::MenuIcon::Thumbnail([this] { return m_cameraTexture; }, Slate::Icon::Camera)
                : Slate::MenuIcon(Slate::Icon::Camera);
            menu.AddEntry(camera.name, icon, [choose, camera] { choose(2, camera.id); }, {.checked = selected});
        }
        Slate::MenuOptions options;
        options.searchable = true;
        options.searchHint = "Find a preview or camera";
        options.iconSize = 29;
        options.minWidth = previewSlot.w;
        ui.OpenMenuBelow(id, previewSlot, menu.Build(), options);
    }
    const Slate::Rect previewImage{previewSlot.x + 5, previewSlot.y + 4, 22, 18};
    if (WantsCamera() && m_cameraTexture) ui.Image(m_cameraTexture, previewImage);
    else Slate::DrawIcon(ui, previewImage, m_previewMode == 3 ? Slate::Icon::Play :
                        m_previewMode != 0 ? Slate::Icon::Camera : Slate::Icon::Image, theme.textDim);
    const Slate::Rect previewLabel{previewImage.Right() + 5, previewSlot.y, previewSlot.w - 52, previewSlot.h};
    ui.PushClip(previewLabel);
    ui.LabelIn(previewLabel, m_previewMode == 2 ? (currentCamera != cameras.end() ? currentCamera->name : "Camera missing") :
               m_previewMode == 1 ? "Active Camera" : m_previewMode == 3 ? "Interactive" : "Canvas Only", theme.text);
    ui.PopClip();
    Slate::DrawIcon(ui, {previewSlot.Right() - 17, previewSlot.y + 8, 11, 11}, Slate::Icon::ChevronDown, theme.textDim);
    ui.Tooltip(id, previewSlot, "Preview mode and scene camera");
    const bool interactive = m_previewMode == 3;
    const bool previewing = interactive || m_animationPreview;
    const Slate::Rect fitButton{previewSlot.Right() + 6, previewSlot.y, 29, previewSlot.h};
    if (ui.Button(id ^ 1, fitButton, "")) {
        Slate::MenuBuilder fit;
        fit.AddEntry("Fit Canvas", Slate::Icon::Image, [this] { m_fitRequest = 1; });
        fit.AddEntry("Fit Selection", Slate::Icon::Focus, [this] { m_fitRequest = 2; });
        ui.OpenMenuBelow(id ^ 1, fitButton, fit.Build());
    }
    Slate::DrawIcon(ui, fitButton.Inset(5, 4), Slate::Icon::Focus, theme.text);
    ui.Tooltip(id ^ 1, fitButton, "Fit canvas or selection");
    auto toggle = [&](u64 wid, f32 x, bool& enabled, Slate::Icon icon, std::string_view tooltip) {
        const Slate::Rect button{x, previewSlot.y, 28, previewSlot.h};
        if (ui.Button(wid, button, "")) enabled = !enabled;
        if (enabled) ui.drawList().AddRectOutlineRounded(button, theme.accent, 1.0f, theme.radius.sm);
        Slate::DrawIcon(ui, button.Inset(6, 5), icon, enabled ? theme.accent : theme.textDim);
        ui.Tooltip(wid, button, tooltip);
    };
    if (area.w >= 250) {
        toggle(id ^ 2, fitButton.Right() + 5, m_snap, Slate::Icon::Grip, "Snap to grid");
        toggle(id ^ 3, fitButton.Right() + 38, m_guides, m_guides ? Slate::Icon::Eye : Slate::Icon::EyeOff, "Show guides");
    }
    const int fitMode = std::exchange(m_fitRequest, 0);
    const f32 bar = 35.0f;
    const Slate::Rect stage{area.x, area.y + bar, area.w, area.h - bar - 25};
    if (m_previewRevision != m_document.Revision()) {
        if (m_preview) m_layout.Forget(m_preview->Elements());
        m_preview = UI::CanvasInstance::Create(std::make_shared<UI::CanvasAsset>(asset));
        m_previewRevision = m_document.Revision();
        m_sampledTime.reset();
        m_gesture = Gesture::None;
    }
    if (!m_preview) {
        ui.LabelIn(stage, "Resolve the Canvas validation errors to preview the layout.",
                   theme.warning, Slate::Align::Center);
        return;
    }
    auto& registry = m_preview->Elements();
    const auto size = asset.referenceResolution;
    const UI::LayoutContext layout{size, size};
    if (m_animationPreview && m_sampledTime != m_playhead) {
        m_preview->SampleAnimation(m_playhead);
        m_sampledTime = m_playhead;
    }
    m_layout.Update(registry, layout);
    const auto mouse = ui.mouse();
    const f32 fit = std::min((stage.w - 40) / size.x, (stage.h - 28) / size.y);
    const Slate::Vec2 center{stage.x + stage.w * .5f, stage.y + stage.h * .5f};
    if (fitMode == 1) { m_zoom = 1; m_pan = {}; }
    if (fitMode == 2) {
        if (const auto* selected = registry.Resolve(registry.FindById(m_document.Selection()))) {
            const auto r = selected->computedRect;
            m_zoom = std::clamp(std::min((stage.w - 80) / std::max(1.0f, r.width),
                                        (stage.h - 60) / std::max(1.0f, r.height)) / fit, .2f, 12.0f);
            m_pan = {(size.x * .5f - r.x - r.width * .5f) * fit * m_zoom,
                     (size.y * .5f - r.y - r.height * .5f) * fit * m_zoom};
        }
    }
    if (stage.Contains(mouse) && ui.mousePressed(2)) m_panning = true;
    if (!ui.isMouseDown(2)) m_panning = false;
    if (m_panning) {
        m_pan.x += ui.mouseDelta().x;
        m_pan.y += ui.mouseDelta().y;
    }
    if (stage.Contains(mouse) && ui.scrollDelta() != 0 && m_gesture == Gesture::None) {
        const f32 zoom = std::clamp(m_zoom * std::pow(1.15f, ui.scrollDelta()), .2f, 12.0f);
        const f32 ratio = zoom / m_zoom;
        m_pan.x = mouse.x - center.x + (center.x + m_pan.x - mouse.x) * ratio;
        m_pan.y = mouse.y - center.y + (center.y + m_pan.y - mouse.y) * ratio;
        m_zoom = zoom;
    }
    const f32 scale = fit * m_zoom;
    const Slate::Rect canvas{center.x + m_pan.x - size.x * scale * .5f,
                             center.y + m_pan.y - size.y * scale * .5f,
                             size.x * scale, size.y * scale};
    auto screen = [&](const UI::Rect& r) {
        return Slate::Rect{canvas.x + r.x * scale, canvas.y + r.y * scale,
                           r.width * scale, r.height * scale};
    };
    auto find = [&](UI::ElementId element) { return registry.Resolve(registry.FindById(element)); };
    auto resize = [](Slate::Rect r) { return Slate::Rect{r.Right() - 5, r.Bottom() - 5, 10, 10}; };
    auto rotate = [](Slate::Rect r) { return Slate::Rect{r.x + r.w * .5f - 5, r.y - 21, 10, 10}; };
    auto isFree = [&](const UI::Element& e) {
        const auto* parent = registry.Resolve(e.parent);
        const auto* definition = asset.FindElement(e.id);
        return parent && definition && !IsLocked(*definition) && (parent->layout.type == UI::LayoutType::None ||
                          parent->layout.type == UI::LayoutType::Overlay);
    };
    std::vector<UI::ElementId> visible;
    auto visit = [&](auto&& self, UI::ElementHandle handle) -> void {
        const auto* e = registry.Resolve(handle);
        if (!e || !e->visible || !e->enabled) return;
        if (handle != registry.Root()) visible.push_back(e->id);
        for (const auto child : e->children) self(self, child);
    };
    visit(visit, registry.Root());
    if (!previewing && stage.Contains(mouse) && ui.mousePressed(1)) {
        struct AlignItem { UI::ElementId id; UI::Rect bounds; };
        std::vector<AlignItem> items;
        for (const auto elementId : m_selection) {
            const auto* element = find(elementId);
            if (element && isFree(*element)) items.push_back({elementId, element->computedRect});
        }
        Slate::MenuBuilder menu;
        if (items.size() >= 2) {
            auto addAlignment = [&](std::string_view label, bool vertical, int edge) {
                menu.AddEntry(std::string(label), Slate::Icon::None, [this, items, vertical, edge]() mutable {
                    auto start = [&](const AlignItem& item) { return vertical ? item.bounds.y : item.bounds.x; };
                    auto extent = [&](const AlignItem& item) { return vertical ? item.bounds.height : item.bounds.width; };
                    std::stable_sort(items.begin(), items.end(), [&](const auto& a, const auto& b) {
                        return start(a) < start(b);
                    });
                    const f32 low = start(items.front());
                    f32 high = low;
                    f32 total = 0;
                    for (const auto& item : items) {
                        high = std::max(high, start(item) + extent(item));
                        total += extent(item);
                    }
                    const f32 spacing = (high - low - total) / static_cast<f32>(items.size() - 1);
                    f32 cursor = low;
                    m_document.EditAsset([&](auto& edited) {
                        for (const auto& item : items) {
                            auto* element = edited.FindElement(item.id);
                            if (!element) continue;
                            const f32 length = extent(item);
                            const f32 target = edge == 0 ? low : edge == 1 ? (low + high - length) * .5f :
                                               edge == 2 ? high - length : cursor;
                            const f32 delta = target - start(item);
                            auto& transform = element->rectTransform;
                            if (vertical) { transform.offsetMin.y += delta; transform.offsetMax.y += delta; }
                            else { transform.offsetMin.x += delta; transform.offsetMax.x += delta; }
                            cursor += length + spacing;
                        }
                    });
                });
            };
            menu.BeginSection("Align Selection");
            addAlignment("Align Left", false, 0);
            addAlignment("Align Horizontal Centers", false, 1);
            addAlignment("Align Right", false, 2);
            addAlignment("Align Top", true, 0);
            addAlignment("Align Vertical Centers", true, 1);
            addAlignment("Align Bottom", true, 2);
            if (items.size() >= 3) {
                menu.BeginSection("Distribute Selection");
                addAlignment("Distribute Horizontally", false, 3);
                addAlignment("Distribute Vertically", true, 3);
            }
        }
        const auto selected = m_document.Selection();
        if (selected != asset.rootId) {
            menu.BeginSection("Element");
            menu.AddEntry("Duplicate", Slate::Icon::None, [this, selected] {
                if (m_document.Duplicate(selected).IsValid()) m_selection.clear();
            });
        }
        auto entries = menu.Build();
        if (!entries.empty()) ui.OpenMenu(id ^ 9, mouse, std::move(entries));
    }
    if (!previewing && canvas.Contains(mouse) && stage.Contains(mouse)) {
        if (const auto* drop = ui.AcceptDrop(stage, "canvas/element")) {
            m_document.AddElement(drop->data, asset.rootId, {},
                                  {(mouse.x - canvas.x) / scale, (mouse.y - canvas.y) / scale});
            m_selection.clear();
        }
    }
    if (!previewing && stage.Contains(mouse) && ui.mousePressed(0) && !ui.IsDraggingAnything()) {
        m_start = mouse;
        m_dragScale = scale;
        auto* selected = find(m_document.Selection());
        const auto shown = std::find(visible.begin(), visible.end(), m_document.Selection()) != visible.end();
        if (shown && isFree(*selected) && resize(screen(selected->computedRect)).Contains(mouse))
            m_gesture = Gesture::Resize;
        else if (shown && isFree(*selected) && rotate(screen(selected->computedRect)).Contains(mouse))
            m_gesture = Gesture::Rotate;
        else {
            const auto picked = std::find_if(visible.rbegin(), visible.rend(), [&](auto elementId) {
                const auto* e = find(elementId);
                if (!canvas.Contains(mouse) || IsLocked(*asset.FindElement(elementId)) ||
                    !screen(e->computedRect).Contains(mouse)) return false;
                for (auto* parent = registry.Resolve(e->parent); parent; parent = registry.Resolve(parent->parent))
                    if (parent->visual.clipChildren && !screen(parent->computedRect).Contains(mouse)) return false;
                return true;
            });
            if (picked == visible.rend()) {
                m_selection.clear();
                m_document.Select(asset.rootId);
                m_gesture = Gesture::Marquee;
            } else if (ui.ctrlDown()) {
                if (m_selection.empty() && shown) m_selection.push_back(m_document.Selection());
                if (!std::erase(m_selection, *picked)) m_selection.push_back(*picked);
                m_document.Select(m_selection.empty() ? asset.rootId : m_selection.back());
            } else {
                if (std::find(m_selection.begin(), m_selection.end(), *picked) == m_selection.end())
                    m_selection = {*picked};
                m_document.Select(*picked);
                if (isFree(*find(*picked))) m_gesture = Gesture::Move;
            }
        }
        selected = find(m_document.Selection());
        m_dragId = selected->id;
        m_dragRect = selected->computedRect;
    }
    const Slate::Rect marquee{std::min(mouse.x, m_start.x), std::min(mouse.y, m_start.y),
                              std::abs(mouse.x - m_start.x), std::abs(mouse.y - m_start.y)};
    if (m_gesture != Gesture::None && (ui.keyEscape() || (!ui.isMouseDown(0) && !ui.mouseReleased(0)))) {
        m_gesture = Gesture::None;
        m_previewRevision = 0;
    }
    if (m_gesture == Gesture::Marquee && ui.mouseReleased(0)) {
        if (marquee.w > 2 && marquee.h > 2) {
            for (auto elementId : visible) {
                if (IsLocked(*asset.FindElement(elementId))) continue;
                const auto box = screen(find(elementId)->computedRect);
                if (box.x < marquee.Right() && box.Right() > marquee.x &&
                    box.y < marquee.Bottom() && box.Bottom() > marquee.y) m_selection.push_back(elementId);
            }
            if (!m_selection.empty()) m_document.Select(m_selection.back());
        }
        m_gesture = Gesture::None;
    }
    if (m_gesture == Gesture::Move || m_gesture == Gesture::Resize || m_gesture == Gesture::Rotate) {
        const auto gesture = m_gesture;
        auto snap = [&](f32 value) { return m_snap ? std::round(value / 10) * 10 : value; };
        const Math::Vec2 delta{snap((mouse.x - m_start.x) / m_dragScale),
                               snap((mouse.y - m_start.y) / m_dragScale)};
        const auto ids = gesture == Gesture::Move ? m_selection : std::vector{m_dragId};
        struct Change { UI::ElementId id; UI::RectTransform transform; Math::Vec2 size; };
        std::vector<Change> changes;
        for (auto elementId : ids) {
            auto* e = find(elementId);
            const auto* source = asset.FindElement(elementId);
            if (!e || !source || !isFree(*e)) continue;
            auto transform = source->rectTransform;
            auto preferred = source->layout.preferredSize;
            if (gesture == Gesture::Move) {
                bool parentMoves = false;
                for (auto* parent = registry.Resolve(e->parent); parent; parent = registry.Resolve(parent->parent))
                    if (isFree(*parent) && std::find(ids.begin(), ids.end(), parent->id) != ids.end())
                        parentMoves = true;
                if (parentMoves) continue;
                transform.offsetMin = {transform.offsetMin.x + delta.x, transform.offsetMin.y + delta.y};
                transform.offsetMax = {transform.offsetMax.x + delta.x, transform.offsetMax.y + delta.y};
            } else if (gesture == Gesture::Resize) {
                auto axis = [](f32 d, f32 s, f32 pivot, bool stretch, f32& extent, f32& lo, f32& hi) {
                    if (stretch) { hi += d; return; }
                    const f32 next = std::max(1.0f, extent + d / std::max(.01f, s));
                    lo += (next - extent) * s * pivot;
                    extent = next;
                };
                axis(delta.x, transform.scale.x, transform.pivot.x, transform.anchorMin.x != transform.anchorMax.x,
                     preferred.x, transform.offsetMin.x, transform.offsetMax.x);
                axis(delta.y, transform.scale.y, transform.pivot.y, transform.anchorMin.y != transform.anchorMax.y,
                     preferred.y, transform.offsetMin.y, transform.offsetMax.y);
            } else {
                const auto r = screen(m_dragRect);
                const f32 x = r.x + r.w * transform.pivot.x, y = r.y + r.h * transform.pivot.y;
                transform.rotationDegrees += (std::atan2(mouse.y - y, mouse.x - x) -
                    std::atan2(m_start.y - y, m_start.x - x)) * 57.2957795f;
                if (m_snap) transform.rotationDegrees = std::round(transform.rotationDegrees / 15) * 15;
            }
            e->rectTransform = transform;
            e->layout.preferredSize = preferred;
            registry.InvalidateLayout(registry.FindById(elementId));
            changes.push_back({elementId, transform, preferred});
        }
        m_layout.Update(registry, layout);
        if (ui.mouseReleased(0)) {
            if (!changes.empty() && (marquee.w > 1 || marquee.h > 1))
                m_document.EditAsset([&](auto& edited) {
                    for (const auto& change : changes) {
                        auto* e = edited.FindElement(change.id);
                        e->rectTransform = change.transform;
                        e->layout.preferredSize = change.size;
                    }
                });
            else m_previewRevision = 0;
            m_gesture = Gesture::None;
        }
    }
    if (interactive) {
        UI::ElementId hovered{};
        if (stage.Contains(mouse) && canvas.Contains(mouse)) {
            for (auto it = visible.rbegin(); it != visible.rend(); ++it) {
                const auto* e = find(*it);
                if (e->type == "Button" && screen(e->computedRect).Contains(mouse)) {
                    hovered = *it;
                    break;
                }
            }
        }
        if (hovered.IsValid()) ui.RequestCursor(CursorShape::Hand);
        if (ui.mousePressed(0)) m_pressedButton = hovered;
        if (ui.mouseReleased(0)) {
            if (hovered.IsValid() && hovered == m_pressedButton) m_status = "Activated " + find(hovered)->name;
            m_pressedButton = {};
        }
        for (const auto elementId : visible) {
            auto* e = find(elementId);
            if (e->type != "Button") continue;
            e->visual.opacity = asset.FindElement(elementId)->visual.opacity;
            if (elementId == hovered) e->visual.opacity *= elementId == m_pressedButton ? .55f : .8f;
        }
    }
    ui.PushClip(stage);
    const auto background = m_customBackground ? m_previewBackground :
                            m_background == 1 ? Slate::Color{16, 16, 16, 255} :
                            m_background == 2 ? Slate::Color{220, 220, 220, 255} : theme.surface2;
    ui.PanelBordered(canvas, background, theme.outline);
    if (WantsCamera() && m_cameraTexture) {
        const f32 w = std::min(canvas.w, canvas.h * m_cameraAspect), h = w / m_cameraAspect;
        ui.Image(m_cameraTexture, {canvas.x + (canvas.w - w) * .5f, canvas.y + (canvas.h - h) * .5f, w, h});
    }
    const auto* fonts = m_services.fonts ? m_services.fonts() : nullptr;
    const auto& rendered = m_previewRenderer.Build(*m_preview, size.x, size.y, m_services.texture, fonts);
    ui.drawList().AppendSurface(rendered, {canvas.x, canvas.y}, scale);
    if (!previewing) {
        ui.PushClip(canvas);
        for (const auto elementId : visible) {
            const auto* e = find(elementId);
            if (e->visual.type != UI::VisualType::Image || !e->visual.textureAsset.empty()) continue;
            const auto box = screen(e->computedRect);
            ui.PanelBordered(box, theme.surface4.WithAlpha(130), theme.outline);
            if (box.w >= 30 && box.h >= 30)
                Slate::DrawIcon(ui, {box.x + (box.w - 22) / 2, box.y + (box.h - 22) / 2, 22, 22},
                                Slate::Icon::Image, theme.textDim);
        }
        ui.PopClip();
    }
    if (m_guides && !previewing) {
        // Ruler ticks only. The canvas outline (PanelBordered above) is the real
        // bound; a 5%-inset box here just read as a false, misleading boundary.
        const f32 tick = 100 * scale;
        if (tick >= 8) {
            for (f32 x = canvas.x; x <= canvas.Right(); x += tick)
                ui.drawList().AddLine({x, canvas.y - 5}, {x, canvas.y}, theme.textDim);
            for (f32 y = canvas.y; y <= canvas.Bottom(); y += tick)
                ui.drawList().AddLine({canvas.x - 5, y}, {canvas.x, y}, theme.textDim);
        }
    }
    if (!previewing) for (auto elementId : visible) {
        const auto* e = find(elementId);
        const bool selected = elementId == m_document.Selection();
        if (!selected && std::find(m_selection.begin(), m_selection.end(), elementId) == m_selection.end())
            continue;
        const auto r = screen(e->computedRect);
        ui.drawList().AddRectOutline(r, theme.accent, 1.5f);
        if (selected && isFree(*e)) {
            const auto grip = rotate(r);
            ui.drawList().AddLine({grip.x + 5, grip.Bottom()}, {r.x + r.w * .5f, r.y}, theme.accent);
            ui.Panel(grip, theme.accent);
            ui.Panel(resize(r), theme.accent);
            if (m_guides) {
                const auto* parent = registry.Resolve(e->parent);
                const auto parentBounds = screen(parent->computedRect);
                const auto& transform = e->rectTransform;
                const auto guide = theme.textDim.WithAlpha(180);
                DrawAnchorDiagram(ui, parentBounds, transform.anchorMin, transform.anchorMax, guide);
                const Slate::Vec2 pivot{r.x + r.w * transform.pivot.x, r.y + r.h * transform.pivot.y};
                ui.drawList().AddLine({pivot.x - 5, pivot.y}, {pivot.x + 5, pivot.y}, theme.accent);
                ui.drawList().AddLine({pivot.x, pivot.y - 5}, {pivot.x, pivot.y + 5}, theme.accent);
            }
        }
    }
    if (m_gesture == Gesture::Marquee) ui.PanelBordered(marquee, theme.accent.WithAlpha(30), theme.accent);
    ui.PopClip();
    std::string status = std::to_string(static_cast<int>(size.x)) + " × " +
                         std::to_string(static_cast<int>(size.y)) + "  |  " +
                         std::to_string(static_cast<int>(scale * 100)) + "%";
    if (m_previewMode == 1 || m_previewMode == 2)
        status += WantsCamera() && m_cameraTexture ? "  |  " + m_cameraName : "  |  No camera available";
    if (interactive) status += "  |  Interactive Preview";
    if (m_animationPreview) status += "  |  Animation Preview";
    ui.LabelIn({area.x + 8, stage.Bottom(), area.w - 16, 24}, status, theme.textDim);
}

void CanvasEditor::DrawAnchorPicker(Slate::Context& ui) {
    if (!m_anchorPicker.IsValid()) return;
    const auto* element = m_document.Asset().FindElement(m_anchorPicker);
    if (!element) { m_anchorPicker = {}; return; }
    const auto id = Slate::Context::ID("canvas.anchor.picker");
    const auto bounds = ui.BeginModal(id, "Anchor Presets", {380, 365});
    const auto& theme = ui.theme();
    const auto transform = element->rectTransform;
    ui.LabelIn({bounds.x, bounds.y, bounds.w, 23}, "Anchor the element relative to its parent.", theme.textDim);
    static constexpr const char* horizontal[]{"Left", "Center", "Right", "Stretch"};
    static constexpr const char* vertical[]{"Top", "Middle", "Bottom", "Stretch"};
    bool done = ui.ModalDismissed(id);
    const f32 cellW = (bounds.w - 62) / 4, cellH = 45;
    for (int column = 0; column < 4; ++column)
        ui.LabelIn({bounds.x + 62 + cellW * column, bounds.y + 27, cellW, 20}, horizontal[column],
                   theme.textDim, Slate::Align::Center);
    for (int row = 0; row < 4; ++row) {
        const f32 y = bounds.y + 52 + row * cellH;
        ui.LabelIn({bounds.x, y, 60, cellH - 4}, vertical[row], theme.textDim);
        for (int column = 0; column < 4; ++column) {
            const Slate::Rect cell{bounds.x + 62 + cellW * column, y, cellW - 5, cellH - 4};
            const Math::Vec2 min{column == 3 ? 0.0f : column * .5f, row == 3 ? 0.0f : row * .5f};
            const Math::Vec2 max{column == 3 ? 1.0f : min.x, row == 3 ? 1.0f : min.y};
            const u64 cellId = id ^ static_cast<u64>(16 + row * 4 + column);
            if (!done && ui.Button(cellId, cell, "")) {
                m_document.SetAnchors(m_anchorPicker, min, max);
                done = true;
            }
            const bool active = transform.anchorMin.x == min.x && transform.anchorMin.y == min.y &&
                                transform.anchorMax.x == max.x && transform.anchorMax.y == max.y;
            if (active) ui.drawList().AddRectOutlineRounded(cell, theme.accent, 1.0f, theme.radius.sm);
            DrawAnchorDiagram(ui, cell.Inset(17, 10), min, max, active ? theme.accent : theme.text);
            ui.Tooltip(cellId, cell, std::string(horizontal[column]) + " / " + vertical[row]);
        }
    }
    const f32 y = bounds.y + 236;
    static const std::vector<std::string> pivotPositions{
        "Custom", "Top Left", "Top", "Top Right", "Left", "Center", "Right", "Bottom Left", "Bottom", "Bottom Right"};
    ui.LabelIn({bounds.x, y, 60, 24}, "Pivot", theme.textDim);
    const int pivot = ui.Combo(id ^ 37, {bounds.x + 62, y, bounds.w - 62, 24}, pivotPositions, 0);
    if (!done && pivot > 0) {
        const Math::Vec2 position{((pivot - 1) % 3) * .5f, ((pivot - 1) / 3) * .5f};
        m_document.SetAnchors(m_anchorPicker, transform.anchorMin, transform.anchorMax, position);
        done = true;
    }
    if (done) { m_anchorPicker = {}; ui.CloseModal(); }
    ui.EndModal();
}

void CanvasEditor::ColorSwatch(Slate::Context& ui, u64 id, Slate::Rect rect, ColorTarget target,
                               UI::ElementId element, UI::Color current) {
    const Slate::Color color{current.r, current.g, current.b, current.a};
    if (ui.Button(id, rect, "Edit Color")) {
        m_colorPicker.SetColor(color);
        m_colorTarget = target;
        m_colorElement = element;
    }
    const Slate::Rect swatch{rect.x + 5, rect.y + 4, 22, rect.h - 8};
    ui.PanelBordered(swatch, ui.theme().surface0, ui.theme().outline);
    ui.Panel(swatch.Inset(2, 2), color);
}

void CanvasEditor::DrawColorDialog(Slate::Context& ui) {
    if (!m_colorTarget) return;
    const auto target = *m_colorTarget;
    const auto id = Slate::Context::ID("canvas.color.dialog");
    constexpr const char* titles[]{"Element Tint", "Progress Track Color", "Text Color",
                                   "Canvas Fill Color", "Preview Background Color"};
    const auto content = ui.BeginModal(id, titles[static_cast<usize>(target)], {330, 340});
    const Slate::Rect picker{content.x, content.y, content.w, Slate::ColorPicker::kHeight};
    m_colorPicker.Draw(ui, picker);
    auto color = m_colorPicker.color();
    const f32 y = picker.Bottom() + 6;
    ui.LabelIn({content.x, y, 55, 22}, "Alpha", ui.theme().textDim);
    f32 alpha = static_cast<f32>(color.a) / 255;
    if (ui.Slider(id ^ 1, {content.x + 55, y, content.w - 55, 22}, alpha, 0, 1)) {
        color.a = static_cast<u8>(std::round(alpha * 255));
        m_colorPicker.SetColor(color);
    }
    constexpr f32 h = Slate::Context::kModalButtonH;
    const f32 footer = content.Bottom() + ui.theme().space.lg +
                       (Slate::Context::kModalFooterH - h) * .5f;
    const bool dismissed = ui.ModalDismissed(id);
    const bool cancelled = ui.Button(id ^ 2, {content.Right() - 178, footer, 84, h}, "Cancel") || dismissed;
    if (!cancelled && ui.PrimaryButton(id ^ 3, {content.Right() - 84, footer, 84, h}, "Apply")) {
        if (target == ColorTarget::Preview) {
            m_previewBackground = color;
            m_customBackground = true;
        } else {
            const auto* current = m_document.Asset().FindElement(m_colorElement);
            const UI::Color value{color.r, color.g, color.b, color.a};
            if (current) {
                auto property = [target](auto& element) -> auto& {
                    if (target == ColorTarget::Text) return element.text.color;
                    if (target == ColorTarget::Outline) return element.text.outlineColor;
                    if (target == ColorTarget::Shadow) return element.text.shadowColor;
                    if (target == ColorTarget::Background) return element.text.backgroundColor;
                    if (target == ColorTarget::Track) return element.visual.secondaryColor;
                    return element.visual.color;
                };
                const bool enableFill = target == ColorTarget::Canvas && color.a > 0 &&
                                        current->visual.type == UI::VisualType::None;
                if (property(*current) != value || enableFill) {
                    m_document.EditElement(m_colorElement, [&](auto& element) {
                        property(element) = value;
                        if (enableFill) element.visual.type = UI::VisualType::Rectangle;
                    });
                }
            }
        }
        m_colorTarget.reset();
        ui.CloseModal();
    } else if (cancelled) {
        m_colorTarget.reset();
        ui.CloseModal();
    }
    ui.EndModal();
}

void CanvasEditor::DrawTimeline(Slate::Context& ui, const Slate::Rect& area) {
    ui.Panel(area, ui.theme().surface1);
    if (area.w < 220 || area.h < 58) return;
    ui.HeaderSeparator({area.x, area.y, area.w, 34.0f});
    const auto id = Slate::Context::ID("canvas.timeline");
    const auto& asset = m_document.Asset();
    const auto selected = m_document.Selection();
    const auto* element = asset.FindElement(selected);
    const auto track = std::find_if(asset.animationTracks.begin(), asset.animationTracks.end(),
                                   [&](const auto& item) { return item.element == selected; });
    f32 duration = 0;
    for (const auto& item : asset.animationTracks)
        if (!item.keys.empty()) duration = std::max(duration, item.keys.back().time);
    const f32 right = area.Right() - 10;
    if (duration > 0 && ui.Button(id ^ 1, {area.x + 8, area.y + 5, 62, 24},
                                  m_animationPlaying ? "Pause" : "Play")) {
        m_animationPlaying = !m_animationPlaying;
        if (m_animationPlaying) {
            if (m_playhead >= duration) m_playhead = 0;
            m_animationPreview = true;
            m_animationClock = std::chrono::steady_clock::now();
        }
    }
    if (m_animationPreview && ui.Button(id ^ 2, {area.x + 76, area.y + 5, 54, 24}, "Reset")) {
        m_animationPlaying = false;
        m_animationPreview = false;
        m_playhead = 0;
        m_previewRevision = 0;
    }
    const auto quantizedTime = std::round(m_playhead * 100.0f) / 100.0f;
    const bool existingKey = track != asset.animationTracks.end() &&
        std::any_of(track->keys.begin(), track->keys.end(),
                    [&](const auto& item) { return item.time == quantizedTime; });
    if (!existingKey && element && selected != asset.rootId && !m_animationPlaying &&
        ui.Button(id ^ 3, {right - 93, area.y + 5, 93, 24}, "Set Key")) {
        m_playhead = quantizedTime;
        const UI::CanvasKeyframe key{m_playhead, {}, element->rectTransform.rotationDegrees, element->visual.opacity};
        m_document.EditAsset([&](auto& edited) {
            auto target = std::find_if(edited.animationTracks.begin(), edited.animationTracks.end(),
                                       [&](const auto& item) { return item.element == selected; });
            if (target == edited.animationTracks.end()) {
                edited.animationTracks.push_back({selected, {key}});
            } else {
                const auto insertion = std::lower_bound(target->keys.begin(), target->keys.end(), key.time,
                                                        [](const auto& item, f32 t) { return item.time < t; });
                if (insertion == target->keys.end() || insertion->time != key.time) target->keys.insert(insertion, key);
            }
        });
        m_animationPreview = true;
        return;
    }
    const f32 range = std::max(5.0f, std::ceil(duration) + 1.0f);
    const Slate::Rect timebar{area.x + 10, area.y + 36, area.w - 20, 18};
    if (ui.Slider(id ^ 4, timebar, m_playhead, 0, range)) {
        m_animationPreview = true;
        m_animationPlaying = false;
    }
    if (area.h < 85) return;
    const auto& theme = ui.theme();
    const f32 timeY = timebar.Bottom() + 3;
    ui.LabelIn({area.x + 10, timeY, 64, 21}, std::to_string(static_cast<int>(m_playhead * 100) / 100.0f).substr(0, 4) + " s",
               theme.textDim);
    if (track == asset.animationTracks.end()) {
        ui.LabelIn({area.x + 76, timeY, area.w - 86, 21}, "Set a key for the selected element to animate it.", theme.textDim);
        return;
    }
    for (const auto& key : track->keys) {
        const f32 x = timebar.x + timebar.w * key.time / range;
        const Slate::Rect marker{x - 4, timebar.y - 3, 8, 8};
        ui.Panel(marker, theme.accent);
        if (marker.Contains(ui.mouse()) && ui.mousePressed(0)) {
            m_playhead = key.time;
            m_animationPreview = true;
            m_animationPlaying = false;
        }
    }
    const auto key = std::find_if(track->keys.begin(), track->keys.end(),
                                  [&](const auto& item) { return std::abs(item.time - m_playhead) < .005f; });
    if (key == track->keys.end() || area.h < 105 || m_animationPlaying) return;
    const usize keyIndex = static_cast<usize>(key - track->keys.begin());
    const usize trackIndex = static_cast<usize>(track - asset.animationTracks.begin());
    auto edit = [&](std::string_view label, f32 value, int column, auto set, bool opacity = false) {
        const f32 w = (area.w - 20) / 5;
        const f32 x = area.x + 10 + w * column;
        ui.LabelIn({x, timeY + 22, w - 5, 17}, label, theme.textDim);
        const auto fieldId = Slate::Context::ID("canvas.key." + std::string(label));
        const f32 original = value;
        if (m_numericId == fieldId) value = m_numericValue;
        Slate::SpinBoxOptions options;
        options.speed = opacity ? .01 : .25;
        if (opacity) { options.min = 0; options.max = 1; }
        const auto change = ui.SpinBox(fieldId, {x, timeY + 39, w - 6, 20}, value, options);
        if (change.dragStarted) m_numericId = fieldId;
        if (m_numericId == fieldId) m_numericValue = value;
        if (change.committed || change.dragEnded || (change.changed && m_numericId != fieldId)) {
            m_numericId = 0;
            if (value != original)
                m_document.EditAsset([&](auto& edited) { set(edited.animationTracks[trackIndex].keys[keyIndex], value); });
        }
    };
    if (area.h >= timeY - area.y + 61) {
        edit("Offset X", key->offset.x, 0, [](auto& frame, f32 v) { frame.offset.x = v; });
        edit("Offset Y", key->offset.y, 1, [](auto& frame, f32 v) { frame.offset.y = v; });
        edit("Rotation", key->rotation, 2, [](auto& frame, f32 v) { frame.rotation = v; });
        edit("Opacity", key->opacity, 3, [](auto& frame, f32 v) { frame.opacity = v; }, true);
    }
    if (ui.Button(id ^ 6, {right - 93, timeY, 93, 21}, "Remove Key")) {
        m_document.EditAsset([&](auto& edited) {
            auto& keys = edited.animationTracks[trackIndex].keys;
            keys.erase(keys.begin() + keyIndex);
            if (keys.empty()) edited.animationTracks.erase(edited.animationTracks.begin() + trackIndex);
        });
    }
}

void CanvasEditor::FinishTextEdit(bool apply) {
    if (!m_textDraft) return;
    auto draft = std::move(*m_textDraft);
    m_textDraft.reset();
    if (!apply) return;
    const auto& asset = m_document.Asset();
    if (draft.target == TextTarget::AssetName) {
        if (!draft.value.empty() && draft.value != asset.name)
            m_document.EditAsset([&](auto& edited) { edited.name = draft.value; });
        return;
    }
    const auto* element = asset.FindElement(draft.element);
    if (!element) return;
    if (draft.target == TextTarget::Name) {
        if (!draft.value.empty() && draft.value != element->name)
            m_document.EditElement(draft.element, [&](auto& edited) { edited.name = draft.value; });
    } else if (draft.value != element->text.content) {
        m_document.EditElement(draft.element, [&](auto& edited) { edited.text.content = draft.value; });
    }
}

void CanvasEditor::ResourceSlot(Slate::Context& ui, u64 id, Slate::Rect rect, bool font,
                                UI::ElementId element, const std::string& value) {
    const auto& theme = ui.theme();
    const auto glyph = font ? Slate::Icon::Font : Slate::Icon::Image;
    const bool open = ui.IsMenuOpen(id);
    auto drawFont = [this](Slate::Context& context, const Slate::Rect& box, const std::string& path) {
        const auto* fonts = m_services.fonts ? m_services.fonts() : nullptr;
        if (fonts) {
            UI::TextComponent sample;
            sample.content = "Aa";
            sample.fontAsset = path;
            sample.fontSize = 22;
            sample.horizontalAlignment = UI::HorizontalTextAlignment::Center;
            sample.verticalAlignment = UI::VerticalTextAlignment::Center;
            UI::TextLayouter layouter;
            const auto& preview = layouter.Layout(sample, {box.x, box.y, box.w, box.h}, *fonts);
            if (!preview.glyphs.empty()) {
                for (const auto& item : preview.glyphs) {
                    const auto& g = item.glyph;
                    context.ImageUV(g.texture, {item.x, item.y, g.width, g.height},
                                    {g.uv.x, g.uv.y, g.uv.width, g.uv.height}, context.theme().text);
                }
                return;
            }
        }
        Slate::DrawIcon(context, box.Inset(5, 5), Slate::Icon::Font, context.theme().textDim);
    };
    auto assign = [this, element, font](const std::string& path) {
        const auto* current = m_document.Asset().FindElement(element);
        if (!current || (font ? current->text.fontAsset : current->visual.textureAsset) == path) return;
        m_document.EditElement(element, [&](auto& edited) {
            if (font) edited.text.fontAsset = path;
            else edited.visual.textureAsset = path;
        });
    };

    const Slate::Rect tile{rect.x, rect.y, rect.h, rect.h};
    const Slate::Rect field{tile.Right() + 6, rect.y, std::max(0.0f, rect.Right() - tile.Right() - 6), rect.h * .62f};
    if (ui.Button(id, field, "") || ui.Button(id ^ 1, tile, "")) {
        Slate::MenuBuilder menu;
        menu.BeginSection(font ? "Project Fonts" : "Project Textures");
        Slate::MenuEntryOptions reset;
        reset.checked = value.empty();
        menu.AddEntry(font ? "Default Font" : "None", Slate::Icon::Close, [assign] { assign({}); }, reset);
        if (m_services.resources) {
            for (const auto& resource : m_services.resources(font)) {
                Slate::MenuIcon icon{glyph};
                if (font) {
                    icon.preview = [drawFont, path = resource.path](auto& ctx, const auto& box) {
                        drawFont(ctx, box, path);
                    };
                } else if (m_services.thumbnail) {
                    icon = Slate::MenuIcon::Thumbnail([resolve = m_services.thumbnail, path = resource.path] {
                        return resolve(path);
                    }, glyph);
                }
                Slate::MenuEntryOptions option;
                option.checked = value == resource.path;
                menu.AddEntry(resource.name, std::move(icon), [assign, path = resource.path] { assign(path); }, option);
            }
        }
        Slate::MenuOptions options;
        options.searchable = true;
        options.searchHint = font ? "Search fonts" : "Search textures";
        options.iconSize = 34;
        options.minWidth = rect.w;
        options.maxHeight = ui.displayHeight() * .48f;
        ui.OpenMenuBelow(id, {rect.x, field.y, rect.w, field.h}, menu.Build(), options);
    }
    ui.PanelRoundedBordered(tile, theme.fieldBg, open ? theme.accent : theme.outline, theme.radius.sm);
    const auto thumbnail = !font && !value.empty() && m_services.thumbnail ? m_services.thumbnail(value) : 0;
    if (thumbnail) ui.Image(thumbnail, tile.Inset(2, 2));
    else if (font) drawFont(ui, tile.Inset(4, 4), value);
    else Slate::DrawIcon(ui, tile.Inset(10, 10), glyph, theme.textDim);
    ui.PanelRoundedBordered(field, theme.fieldBg, open ? theme.accent : theme.outline, theme.radius.sm);
    const Slate::Rect label{field.x + 8, field.y, std::max(0.0f, field.w - 31), field.h};
    ui.PushClip(label);
    ui.LabelIn(label, value.empty() ? (font ? "Default Font" : "Select Texture") : AssetLabel(value), theme.text);
    ui.PopClip();
    Slate::DrawIcon(ui, {field.Right() - 21, field.y + (field.h - 13) / 2, 13, 13},
                    open ? Slate::Icon::ChevronUp : Slate::Icon::ChevronDown, theme.textDim);
    ui.LabelIn({field.x + 3, field.Bottom(), field.w - 5, rect.h - field.h},
               font ? "Font" : "Texture", theme.textDim);
}

void CanvasEditor::DrawInspector(Slate::Context& ui, const Slate::Rect& area) {
    const auto& theme = ui.theme();
    ui.PanelBordered(area, theme.surface1, theme.outline);
    if (area.w < 110 || area.h < 80) return;
    const auto id = Slate::Context::ID("canvas.details");
    const int page = ui.Combo(id, {area.x + 8, area.y + 5, area.w - 16, 26},
                             {"Element Details", "Canvas Settings", "Bindings", "Validation"}, m_detailsPage);
    if (page != m_detailsPage) { m_detailsPage = page; m_detailsScroll = 0; }
    ui.HeaderSeparator({area.x, area.y, area.w, 38.0f});
    const auto& asset = m_document.Asset();
    const auto selected = m_document.Selection();
    const std::string key = "canvas.field." + std::to_string(selected.high) + "." + std::to_string(selected.low);
    const Slate::Rect body{area.x + 6, area.y + 39, area.w - 12, area.h - 43};
    // Row-grid hairlines bleed to the panel edges like the main Inspector
    // (panelLeft..panelRight), so clip the full panel width, not the inset body.
    ui.PushClip({area.x, body.y, area.w, body.h});
    f32 y = body.y - m_detailsScroll;
    auto heading = [&](std::string_view label) {
        y += 7;
        // Inspector-style section header: accent label over a near-black divider
        // line, instead of a flat grey strip (which read as dead / washed out).
        ui.Heading({body.x + 4, y, body.w - 13, 22}, label, theme.accent);
        ui.Panel({body.x, y + 24, body.w - 9, 1.0f}, theme.propertyDivider);
        y += 32;
    };
    auto row = [&](std::string_view label) {
        const f32 rowTop = y;
        const f32 labelW = std::min(102.0f, body.w * .46f);
        // Keep the label clear of the column divider, which sits 6 px left of the
        // field in the label/value gap. The field has an opaque background, so the
        // divider must stay out from under it to remain visible.
        ui.LabelIn({body.x + 4, y, labelW - 12, 24}, label, theme.textDim);
        const Slate::Rect field{body.x + labelW, y, body.w - labelW - 10, 24};
        // Band spans the whole panel (area), so the hairline reaches both edges
        // exactly as the Inspector's PropertyRowGrid does; the column divider sits
        // in the gap just left of the field, not beneath it.
        ui.PropertyRowGrid({area.x, rowTop, area.w, 31.0f}, body.x + labelW - 6.0f);
        y += 31;
        return field;
    };
    auto textField = [&](std::string_view label, const std::string& original, TextTarget target) {
        const auto field = row(label);
        if (field.y < body.y || field.Bottom() > body.Bottom()) return;
        const auto wid = Slate::Context::ID(key + std::string(label));
        auto value = m_textDraft && m_textDraft->widget == wid ? m_textDraft->value : original;
        const auto result = ui.EditableText(wid, field, value);
        if (result.changed || ui.IsFieldFocused(wid)) {
            if (m_textDraft && m_textDraft->widget != wid) FinishTextEdit(true);
            m_textDraft = TextDraft{wid, selected, target, std::move(value)};
        }
        if (m_textDraft && m_textDraft->widget == wid && result.commit != Slate::TextCommit::None)
            FinishTextEdit(result.commit != Slate::TextCommit::OnCleared);
    };
    auto number = [&](std::string_view label, f32 original, auto apply,
                      std::optional<f64> min = {}, std::optional<f64> max = {}, f64 speed = .25) {
        const auto field = row(label);
        if (field.y < body.y || field.Bottom() > body.Bottom()) return;
        const auto fieldId = Slate::Context::ID(key + std::string(label));
        auto value = m_numericId == fieldId ? m_numericValue : original;
        Slate::SpinBoxOptions options;
        options.min = min;
        options.max = max;
        options.speed = speed;
        const auto result = ui.SpinBox(fieldId, field, value, options);
        if (result.dragStarted) m_numericId = fieldId;
        if (m_numericId == fieldId) m_numericValue = value;
        if (result.committed || result.dragEnded || (result.changed && m_numericId != fieldId)) {
            m_numericId = 0;
            if (original != value) apply(value);
        }
    };
    auto combo = [&](std::string_view label, std::vector<std::string> items, int current, auto apply) {
        const auto rect = row(label);
        if (rect.y < body.y || rect.Bottom() > body.Bottom()) return;
        const int result = ui.Combo(Slate::Context::ID(key + std::string(label)), rect, items, current);
        if (result != current) apply(result);
    };
    auto slider = [&](std::string_view label, f32 original, auto apply) {
        const auto field = row(label);
        if (field.y < body.y || field.Bottom() > body.Bottom()) return;
        const auto fieldId = Slate::Context::ID(key + std::string(label));
        f32 value = m_numericId == fieldId ? m_numericValue : original;
        if (ui.Slider(fieldId, field, value, 0, 1)) {
            m_numericId = fieldId;
            m_numericValue = value;
        }
        if (m_numericId == fieldId && !ui.isMouseDown(0)) {
            m_numericId = 0;
            if (value != original) apply(value);
        }
    };
    if (page == 1) {
        heading("Canvas");
        combo("Preview style", {"Editor", "Dark", "Light", "Custom"}, m_customBackground ? 3 : m_background,
              [&](int v) {
                  m_customBackground = v == 3;
                  if (!m_customBackground) m_background = v;
              });
        const auto previewColor = row("Preview color");
        if (previewColor.y >= body.y && previewColor.Bottom() <= body.Bottom())
            ColorSwatch(ui, id ^ 74, previewColor, ColorTarget::Preview, {},
                        {m_previewBackground.r, m_previewBackground.g, m_previewBackground.b, m_previewBackground.a});
        if (const auto* root = asset.FindElement(asset.rootId)) {
            const auto canvasColor = row("Canvas fill");
            auto value = root->visual.color;
            if (root->visual.type == UI::VisualType::None) value.a = 0;
            if (canvasColor.y >= body.y && canvasColor.Bottom() <= body.Bottom())
                ColorSwatch(ui, id ^ 75, canvasColor, ColorTarget::Canvas, root->id, value);
        }
        const auto size = asset.referenceResolution;
        const Math::Vec2 sizes[]{{}, {1920, 1080}, {1280, 720}, {1080, 1920}, {1024, 1024}};
        int resolution = 0;
        for (int i = 1; i < 5; ++i) if (size.x == sizes[i].x && size.y == sizes[i].y) resolution = i;
        combo("Resolution", {"Custom", "1920 × 1080", "1280 × 720", "1080 × 1920", "1024 × 1024"}, resolution,
              [&](int v) {
                  m_customResolution = v == 0;
                  if (v > 0) m_document.EditAsset([&](auto& a) { a.referenceResolution = sizes[v]; });
              });
        textField("Asset name", asset.name, TextTarget::AssetName);
        if (m_customResolution || resolution == 0) {
            number("Width", asset.referenceResolution.x, [&](f32 v) {
            m_document.EditAsset([&](auto& a) { a.referenceResolution.x = v; });
        }, 1, 16384, 1);
            number("Height", asset.referenceResolution.y, [&](f32 v) {
            m_document.EditAsset([&](auto& a) { a.referenceResolution.y = v; });
            }, 1, 16384, 1);
        }
    } else if (page == 2) {
        heading("Exposed Elements");
        for (const auto& binding : asset.bindings) {
            const auto bindingId = binding.id;
            const auto* target = asset.FindElement(binding.element);
            const auto rect = row(target ? target->name : "Missing element");
            if (rect.y < body.y || rect.Bottom() > body.Bottom()) continue;
            auto alias = binding.alias;
            const auto wid = Slate::Context::ID("canvas.binding." + std::to_string(bindingId.low));
            const auto edit = ui.EditableText(wid, {rect.x, rect.y, rect.w - 30, rect.h}, alias);
            if ((edit.commit == Slate::TextCommit::OnEnter || edit.commit == Slate::TextCommit::OnFocusLost) &&
                alias != binding.alias && !alias.empty() &&
                std::none_of(asset.bindings.begin(), asset.bindings.end(), [&](const auto& b) { return b.alias == alias; }))
                m_document.EditAsset([&](auto& a) {
                    for (auto& b : a.bindings) if (b.id == bindingId) b.alias = alias;
                });
            if (ui.Button(wid ^ 1, {rect.Right() - 26, rect.y, 26, rect.h}, "×")) {
                m_document.EditAsset([&](auto& a) { std::erase_if(a.bindings, [&](const auto& b) { return b.id == bindingId; }); });
                break;
            }
        }
        const auto* element = asset.FindElement(selected);
        if (element && y >= body.y && y + 26 <= body.Bottom() &&
            ui.Button(id ^ 20, {body.x + 4, y, body.w - 14, 26}, "Expose Selected Element")) {
            const auto targetName = element->name.empty() ? element->type : element->name;
            m_document.EditAsset([&](auto& a) {
                UI::CanvasBindingDefinition b;
                b.id = selected;
                b.alias = targetName;
                auto used = [&](const auto& candidate) { return a.FindBinding(candidate) != nullptr; };
                while (used(b.id)) ++b.id.low;
                for (u32 suffix = 2; std::any_of(a.bindings.begin(), a.bindings.end(),
                         [&](const auto& other) { return other.alias == b.alias; }); ++suffix)
                    b.alias = targetName + std::to_string(suffix);
                b.element = selected;
                b.expectedType = element->type;
                a.bindings.push_back(std::move(b));
            });
        }
        y += 32;
    } else if (page == 3) {
        heading("Asset Validation");
        const auto validation = asset.Validate();
        if (validation.IsValid()) heading("No asset errors");
        for (const auto& issue : validation.issues) {
            ui.LabelIn({body.x + 4, y, body.w - 8, 24}, issue.code, theme.warning);
            ui.LabelIn({body.x + 4, y + 24, body.w - 8, 24}, issue.message, theme.textDim);
            y += 50;
        }
        if (m_previewRenderer.Metrics().missingResources)
            heading("Preview has missing resources");
    } else if (const auto* element = asset.FindElement(selected)) {
        const auto edit = [&](auto fn) { m_document.EditElement(selected, fn); };
        const Slate::Rect identity{body.x, y + 2, body.w - 9, 42};
        ui.PanelRounded(identity, theme.surface2, theme.radius.md);
        Slate::DrawIcon(ui, {identity.x + 9, identity.y + 11, 20, 20}, ElementIcon(element->type), theme.accent);
        ui.Heading({identity.x + 40, identity.y, identity.w - 45, identity.h}, element->type, theme.text);
        y += 51;
        textField("Name", element->name, TextTarget::Name);
        auto check = [&](std::string_view label, bool value, auto apply) {
            const auto r = row(label);
            if (r.y < body.y || r.Bottom() > body.Bottom()) return;
            if (ui.Checkbox(Slate::Context::ID(key + std::string(label)), {r.x, r.y + 3, 18, 18}, "", value))
                apply(value);
        };
        auto color = [&](std::string_view label, ColorTarget target, UI::Color value) {
            const auto field = row(label);
            if (field.y >= body.y && field.Bottom() <= body.Bottom())
                ColorSwatch(ui, Slate::Context::ID(key + std::string(label)), field, target, selected, value);
        };
        auto resource = [&](bool font, const std::string& value) {
            const Slate::Rect field{body.x + 3, y, body.w - 16, 49};
            y += 55;
            if (field.y >= body.y && field.Bottom() <= body.Bottom())
                ResourceSlot(ui, id ^ (font ? 81u : 82u), field, font, selected, value);
        };
        const bool hasText = element->type == "Text" || element->type == "Button" || !element->text.content.empty();
        if (hasText) {
            heading("Typography");
            textField("Text", element->text.content, TextTarget::Content);
            resource(true, element->text.fontAsset);
            color("Text color", ColorTarget::Text, element->text.color);
            constexpr f32 fontSizes[]{0, 24, 32, 48, 64, 96};
            int sizePreset = 0;
            for (int i = 1; i < 6; ++i) if (fontSizes[i] == element->text.fontSize) sizePreset = i;
            combo("Text style", {"Custom", "Caption · 24", "Body · 32", "Title · 48", "Headline · 64", "Display · 96"},
                  sizePreset, [&](int i) {
                      if (i > 0) edit([&](auto& e) { e.text.fontSize = fontSizes[i]; });
                  });
            number("Font size", element->text.fontSize, [&](f32 v) { edit([&](auto& e) { e.text.fontSize = v; }); }, 1, 512, 1);
            combo("Alignment", {"Left", "Center", "Right"}, static_cast<int>(element->text.horizontalAlignment),
                  [&](int v) { edit([&](auto& e) { e.text.horizontalAlignment = static_cast<UI::HorizontalTextAlignment>(v); }); });
            heading("Text Effects");
            check("Outline", element->text.outlineEnabled,
                  [&](bool v) { edit([&](auto& e) { e.text.outlineEnabled = v; }); });
            if (element->text.outlineEnabled) {
                color("Outline color", ColorTarget::Outline, element->text.outlineColor);
                number("Outline width", element->text.outlineWidth,
                       [&](f32 v) { edit([&](auto& e) { e.text.outlineWidth = v; }); }, 0, 4, .1);
            }
            check("Shadow", element->text.shadowEnabled,
                  [&](bool v) { edit([&](auto& e) { e.text.shadowEnabled = v; }); });
            if (element->text.shadowEnabled) {
                color("Shadow color", ColorTarget::Shadow, element->text.shadowColor);
                number("Shadow X", element->text.shadowOffset.x,
                       [&](f32 v) { edit([&](auto& e) { e.text.shadowOffset.x = v; }); }, -16, 16, .1);
                number("Shadow Y", element->text.shadowOffset.y,
                       [&](f32 v) { edit([&](auto& e) { e.text.shadowOffset.y = v; }); }, -16, 16, .1);
                number("Shadow softness", element->text.shadowSoftness,
                       [&](f32 v) { edit([&](auto& e) { e.text.shadowSoftness = v; }); }, 0, 8, .1);
            }
            check("Background", element->text.backgroundEnabled,
                  [&](bool v) { edit([&](auto& e) { e.text.backgroundEnabled = v; }); });
            if (element->text.backgroundEnabled) {
                color("Background color", ColorTarget::Background, element->text.backgroundColor);
                number("BG pad left", element->text.backgroundPadding.left,
                       [&](f32 v) { edit([&](auto& e) { e.text.backgroundPadding.left = v; }); }, 0, 64, .5);
                number("BG pad top", element->text.backgroundPadding.top,
                       [&](f32 v) { edit([&](auto& e) { e.text.backgroundPadding.top = v; }); }, 0, 64, .5);
                number("BG pad right", element->text.backgroundPadding.right,
                       [&](f32 v) { edit([&](auto& e) { e.text.backgroundPadding.right = v; }); }, 0, 64, .5);
                number("BG pad bottom", element->text.backgroundPadding.bottom,
                       [&](f32 v) { edit([&](auto& e) { e.text.backgroundPadding.bottom = v; }); }, 0, 64, .5);
            }
        }
        if (element->visual.type != UI::VisualType::None) {
            heading(element->visual.type == UI::VisualType::Image ? "Image" : "Appearance");
            if (element->visual.type == UI::VisualType::Image) resource(false, element->visual.textureAsset);
            color(element->visual.type == UI::VisualType::Image ? "Tint" : "Fill color", ColorTarget::Tint, element->visual.color);
            slider("Opacity", element->visual.opacity, [&](f32 v) { edit([&](auto& e) { e.visual.opacity = v; }); });
            if (element->visual.type == UI::VisualType::Shape)
                combo("Shape", {"Rectangle", "Ellipse"}, static_cast<int>(element->visual.shape),
                      [&](int v) { edit([&](auto& e) { e.visual.shape = static_cast<UI::ShapeType>(v); }); });
            if (element->visual.type == UI::VisualType::ProgressBar) {
                color("Track color", ColorTarget::Track, element->visual.secondaryColor);
                slider("Progress", element->visual.progress, [&](f32 v) { edit([&](auto& e) { e.visual.progress = v; }); });
                combo("Fill", {"Left to Right", "Right to Left", "Top to Bottom", "Bottom to Top"},
                      static_cast<int>(element->visual.fillDirection),
                      [&](int v) { edit([&](auto& e) { e.visual.fillDirection = static_cast<UI::FillDirection>(v); }); });
            }
        }
        auto transform = [&](std::string_view label, auto get, std::optional<f64> min = {},
                             std::optional<f64> max = {}) {
            number(label, get(element->rectTransform), [&](f32 v) {
                edit([&](auto& e) { get(e.rectTransform) = v; });
            }, min, max, min && max ? .01 : .25);
        };
        const auto* parent = asset.FindElement(element->parent);
        const bool freePlacement = parent && (parent->layout.type == UI::LayoutType::None ||
                                              parent->layout.type == UI::LayoutType::Overlay);
        if (freePlacement) {
            heading("Placement");
            const auto field = row("Anchors");
            if (field.y >= body.y && field.Bottom() <= body.Bottom()) {
                if (ui.Button(id ^ 51, field, "Presets")) m_anchorPicker = selected;
                DrawAnchorDiagram(ui, {field.x + 8, field.y + 5, 22, 14},
                                  element->rectTransform.anchorMin, element->rectTransform.anchorMax, theme.accent);
            }
        }
        const bool container = selected == asset.rootId || element->type == "Panel" || element->type == "Container" ||
            std::any_of(asset.elements.begin(), asset.elements.end(), [&](const auto& e) { return e.parent == selected; });
        if (container) {
            heading("Child Layout");
            combo("Arrange", {"Free", "Overlay", "Horizontal", "Vertical", "Grid", "Wrap"},
                  static_cast<int>(element->layout.type), [&](int v) { edit([&](auto& e) { e.layout.type = static_cast<UI::LayoutType>(v); }); });
        }
        heading("Visibility");
        check("Visible", element->visible, [&](bool v) { edit([&](auto& e) { e.visible = v; }); });
        if (selected != asset.rootId)
            check("Lock selection", IsLocked(*element),
                  [&](bool v) { edit([&](auto& e) { e.preservedFields["editorLocked"] = SerialValue(v); }); });
        y += 7;
        const Slate::Rect advancedButton{body.x + 3, y, body.w - 16, 28};
        if (advancedButton.y >= body.y && advancedButton.Bottom() <= body.Bottom() &&
            ui.IconTextButton(id ^ 52, advancedButton,
                              m_advancedDetails ? Slate::Icon::ChevronDown : Slate::Icon::ChevronRight,
                              "Advanced Properties", theme.textDim, m_advancedDetails))
            m_advancedDetails = !m_advancedDetails;
        y += 34;
        if (m_advancedDetails) {
        if (freePlacement) {
            heading("Precise Placement");
            transform("X", [](auto& t) -> auto& { return t.offsetMin.x; });
            transform("Y", [](auto& t) -> auto& { return t.offsetMin.y; });
            if (element->rectTransform.anchorMin.x != element->rectTransform.anchorMax.x)
                transform("Right offset", [](auto& t) -> auto& { return t.offsetMax.x; });
            if (element->rectTransform.anchorMin.y != element->rectTransform.anchorMax.y)
                transform("Bottom offset", [](auto& t) -> auto& { return t.offsetMax.y; });
            transform("Rotation", [](auto& t) -> auto& { return t.rotationDegrees; });
            transform("Anchor left", [](auto& t) -> auto& { return t.anchorMin.x; }, 0, 1);
            transform("Anchor top", [](auto& t) -> auto& { return t.anchorMin.y; }, 0, 1);
            transform("Anchor right", [](auto& t) -> auto& { return t.anchorMax.x; }, 0, 1);
            transform("Anchor bottom", [](auto& t) -> auto& { return t.anchorMax.y; }, 0, 1);
            transform("Pivot X", [](auto& t) -> auto& { return t.pivot.x; }, 0, 1);
            transform("Pivot Y", [](auto& t) -> auto& { return t.pivot.y; }, 0, 1);
        }
        heading("Layout");
        if (selected != asset.rootId) {
            number("Width", element->layout.preferredSize.x, [&](f32 v) { edit([&](auto& e) { e.layout.preferredSize.x = v; }); }, 0);
            number("Height", element->layout.preferredSize.y, [&](f32 v) { edit([&](auto& e) { e.layout.preferredSize.y = v; }); }, 0);
        }
        check("Enabled", element->enabled, [&](bool v) { edit([&](auto& e) { e.enabled = v; }); });
        if (container)
            check("Clip children", element->visual.clipChildren,
                  [&](bool v) { edit([&](auto& e) { e.visual.clipChildren = v; }); });
        if (container && element->layout.type != UI::LayoutType::None && element->layout.type != UI::LayoutType::Overlay)
            number("Spacing", element->layout.spacing, [&](f32 v) { edit([&](auto& e) { e.layout.spacing = v; }); }, 0);
        number("Flex", element->layout.flex, [&](f32 v) { edit([&](auto& e) { e.layout.flex = v; }); }, 0);
        auto layoutValue = [&](std::string_view label, auto get) {
            number(label, get(element->layout), [&](f32 v) { edit([&](auto& e) { get(e.layout) = v; }); }, 0);
        };
        layoutValue("Padding left", [](auto& l) -> auto& { return l.padding.left; });
        layoutValue("Padding top", [](auto& l) -> auto& { return l.padding.top; });
        layoutValue("Padding right", [](auto& l) -> auto& { return l.padding.right; });
        layoutValue("Padding bottom", [](auto& l) -> auto& { return l.padding.bottom; });
        layoutValue("Min width", [](auto& l) -> auto& { return l.minimumSize.x; });
        layoutValue("Min height", [](auto& l) -> auto& { return l.minimumSize.y; });
        layoutValue("Max width", [](auto& l) -> auto& { return l.maximumSize.x; });
        layoutValue("Max height", [](auto& l) -> auto& { return l.maximumSize.y; });
        layoutValue("Aspect ratio", [](auto& l) -> auto& { return l.aspectRatio; });
        if (element->layout.type == UI::LayoutType::Grid)
            number("Columns", static_cast<f32>(element->layout.gridColumns),
                   [&](f32 v) { edit([&](auto& e) { e.layout.gridColumns = static_cast<u32>(std::round(v)); }); }, 1, 128);
        heading("Visual Component");
        combo("Visual", {"None", "Rectangle", "Image", "Progress Bar", "Shape"}, static_cast<int>(element->visual.type),
              [&](int v) { edit([&](auto& e) { e.visual.type = static_cast<UI::VisualType>(v); }); });
        if (!hasText) {
            heading("Text Overlay");
            textField("Text", element->text.content, TextTarget::Content);
        } else {
        heading("Text Settings");
        number("Line spacing", element->text.lineSpacing,
               [&](f32 v) { edit([&](auto& e) { e.text.lineSpacing = v; }); }, 0, 10, .01);
        combo("Vertical", {"Top", "Center", "Bottom"}, static_cast<int>(element->text.verticalAlignment),
              [&](int v) { edit([&](auto& e) { e.text.verticalAlignment = static_cast<UI::VerticalTextAlignment>(v); }); });
        combo("Wrap", {"None", "Character", "Word"}, static_cast<int>(element->text.wrap),
              [&](int v) { edit([&](auto& e) { e.text.wrap = static_cast<UI::TextWrapMode>(v); }); });
        }
        }
    }
    ui.PopClip();
    m_detailsScroll = ui.VerticalScroll(id ^ 42, body, y - body.y + m_detailsScroll, m_detailsScroll);
}

}  // namespace Luma::CanvasEditor
