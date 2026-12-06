#include "Luma/CanvasEditor/CanvasDocument.h"

#include <algorithm>
#include <unordered_map>
#include <unordered_set>
#include "Luma/UI/UIElementTypeRegistry.h"
#include "Luma/UI/CanvasInstance.h"
#include "Luma/UI/LayoutEngine.h"

namespace Luma::CanvasEditor {

CanvasDocument CanvasDocument::Create(std::string name) {
    CanvasDocument document;
    document.m_asset = UI::CanvasAsset::CreateDefault(std::move(name));
    document.m_selection = document.m_asset.rootId;
    document.m_dirty = true;
    return document;
}

std::optional<CanvasDocument> CanvasDocument::Open(const std::filesystem::path& path,
                                                    std::string* error) {
    CanvasDocument document;
    if (!UI::CanvasSerializer::LoadFromFile(document.m_asset, path, error)) return std::nullopt;
    const auto validation = document.m_asset.Validate();
    if (!validation.IsValid()) {
        if (error) *error = validation.issues.front().message;
        return std::nullopt;
    }
    document.m_path = path;
    document.m_saved = UI::CanvasSerializer::SaveToString(document.m_asset, false);
    document.m_selection = document.m_asset.rootId;
    for (const auto& element : document.m_asset.elements)
        document.m_nextId = std::max(document.m_nextId, element.id.low + 1);
    return document;
}

void CanvasDocument::Select(UI::ElementId id) {
    if (m_asset.FindElement(id)) m_selection = id;
}

void CanvasDocument::BeginChange() {
    m_undo.push_back(UI::CanvasSerializer::SaveToString(m_asset, false));
    m_redo.clear();
    m_dirty = true;
    ++m_revision;
}

UI::ElementId CanvasDocument::NextId() {
    UI::ElementId id{m_asset.assetId.high, m_nextId++};
    while (m_asset.FindElement(id)) id.low = m_nextId++;
    return id;
}

UI::ElementId CanvasDocument::AddElement(std::string type, UI::ElementId parent,
                                         std::string name, Math::Vec2 position) {
    if (type == "RootCanvas" || !UI::ElementTypes().Find(type)) return {};
    if (!parent.IsValid()) parent = m_selection.IsValid() ? m_selection : m_asset.rootId;
    if (!m_asset.FindElement(parent)) return {};
    BeginChange();
    UI::CanvasElementDefinition element;
    element.id = NextId();
    element.parent = parent;
    element.type = std::move(type);
    element.name = name.empty() ? element.type : std::move(name);
    element.layout.preferredSize = {320.0f, 144.0f};
    element.rectTransform.pivot = {};
    element.rectTransform.offsetMin = position;
    if (element.type == "Text") {
        element.layout.preferredSize = {480, 96};
        element.text.content = "Text";
        element.text.fontSize = 48;
    } else if (element.type == "Image") {
        element.layout.preferredSize = {320, 320};
        element.visual.type = UI::VisualType::Image;
    } else if (element.type == "ProgressBar") {
        element.layout.preferredSize = {420, 48};
        element.visual.type = UI::VisualType::ProgressBar;
        element.visual.progress = .65f;
        element.visual.color = {245, 158, 63, 255};
        element.visual.secondaryColor = {53, 57, 65, 255};
    } else if (element.type == "Panel" || element.type == "Container") {
        element.layout.preferredSize = {640, 360};
        if (element.type == "Panel") {
            element.visual.type = UI::VisualType::Rectangle;
            element.visual.color = {49, 53, 63, 255};
        }
    } else if (element.type == "Button") {
        element.layout.preferredSize = {280, 88};
        element.visual.type = UI::VisualType::Rectangle;
        element.visual.color = {193, 99, 28, 255};
        element.text.content = "Button";
        element.text.fontSize = 32;
        element.text.horizontalAlignment = UI::HorizontalTextAlignment::Center;
        element.text.verticalAlignment = UI::VerticalTextAlignment::Center;
    } else if (element.type == "Rectangle") {
        element.layout.preferredSize = {400, 220};
        element.visual.type = UI::VisualType::Rectangle;
    } else if (element.type == "Shape") {
        element.layout.preferredSize = {240, 240};
        element.visual.type = UI::VisualType::Shape;
        element.visual.shape = UI::ShapeType::Ellipse;
    }
    for (const auto& other : m_asset.elements)
        if (other.parent == parent) element.siblingIndex = std::max(element.siblingIndex, other.siblingIndex + 1);
    m_selection = element.id;
    m_asset.elements.push_back(std::move(element));
    return m_selection;
}

bool CanvasDocument::RemoveElement(UI::ElementId id) {
    if (!id.IsValid() || id == m_asset.rootId || !m_asset.FindElement(id)) return false;
    BeginChange();
    std::unordered_set<UI::ElementId> removed{id};
    bool expanded = true;
    while (expanded) {
        expanded = false;
        for (const auto& element : m_asset.elements)
            if (removed.contains(element.parent) && removed.insert(element.id).second) expanded = true;
    }
    std::erase_if(m_asset.elements, [&](const auto& element) { return removed.contains(element.id); });
    std::erase_if(m_asset.bindings, [&](const auto& binding) { return removed.contains(binding.element); });
    std::erase_if(m_asset.animationTracks, [&](const auto& track) { return removed.contains(track.element); });
    m_selection = m_asset.rootId;
    return true;
}

bool CanvasDocument::Reparent(UI::ElementId id, UI::ElementId parent) {
    auto* element = m_asset.FindElement(id);
    if (!element || id == m_asset.rootId || !m_asset.FindElement(parent) ||
        id == parent || element->parent == parent) return false;
    for (auto cursor = m_asset.FindElement(parent); cursor; cursor = m_asset.FindElement(cursor->parent))
        if (cursor->id == id) return false;
    BeginChange();
    element = m_asset.FindElement(id);
    element->parent = parent;
    element->siblingIndex = 0;
    for (const auto& sibling : m_asset.elements)
        if (sibling.id != id && sibling.parent == parent)
            element->siblingIndex = std::max(element->siblingIndex, sibling.siblingIndex + 1);
    return true;
}

bool CanvasDocument::EditElement(UI::ElementId id, const Edit& edit) {
    if (!m_asset.FindElement(id) || !edit) return false;
    BeginChange();
    edit(*m_asset.FindElement(id));
    return true;
}

bool CanvasDocument::EditAsset(const std::function<void(UI::CanvasAsset&)>& edit) {
    if (!edit) return false;
    BeginChange();
    edit(m_asset);
    return true;
}

bool CanvasDocument::SetAnchors(UI::ElementId id, Math::Vec2 min, Math::Vec2 max,
                                std::optional<Math::Vec2> pivot) {
    const auto* definition = m_asset.FindElement(id);
    const auto* parent = definition ? m_asset.FindElement(definition->parent) : nullptr;
    if (!parent || (parent->layout.type != UI::LayoutType::None && parent->layout.type != UI::LayoutType::Overlay))
        return false;
    if (!(min.x >= 0 && min.y >= 0 && max.x <= 1 && max.y <= 1 && min.x <= max.x && min.y <= max.y))
        return false;
    const auto& original = definition->rectTransform;
    const auto nextPivot = pivot.value_or(original.pivot);
    if (original.anchorMin.x == min.x && original.anchorMin.y == min.y &&
        original.anchorMax.x == max.x && original.anchorMax.y == max.y &&
        original.pivot.x == nextPivot.x && original.pivot.y == nextPivot.y) return false;
    auto instance = UI::CanvasInstance::Create(std::make_shared<UI::CanvasAsset>(m_asset));
    if (!instance) return false;
    auto& registry = instance->Elements();
    UI::LayoutEngine layout;
    layout.Update(registry, {m_asset.referenceResolution, m_asset.referenceResolution});
    const auto bounds = registry.Resolve(registry.FindById(id))->computedRect;
    const auto parentBounds = registry.Resolve(registry.FindById(parent->id))->computedRect;
    return EditElement(id, [&](auto& element) {
        auto& transform = element.rectTransform;
        transform.anchorMin = min;
        transform.anchorMax = max;
        transform.pivot = nextPivot;
        auto axis = [](f32 start, f32 extent, f32 parentStart, f32 parentExtent, f32 scale,
                       f32 lo, f32 hi, f32 center, f32& offsetMin, f32& offsetMax, f32& preferred) {
            const f32 relative = start - parentStart;
            if (lo == hi) {
                preferred = extent / std::max(.01f, scale);
                offsetMin = relative - parentExtent * lo + extent * center;
            } else {
                offsetMin = relative - parentExtent * lo;
                offsetMax = relative + extent / std::max(.01f, scale) - parentExtent * hi;
            }
        };
        axis(bounds.x, bounds.width, parentBounds.x, parentBounds.width, transform.scale.x, min.x, max.x,
             nextPivot.x, transform.offsetMin.x, transform.offsetMax.x, element.layout.preferredSize.x);
        axis(bounds.y, bounds.height, parentBounds.y, parentBounds.height, transform.scale.y, min.y, max.y,
             nextPivot.y, transform.offsetMin.y, transform.offsetMax.y, element.layout.preferredSize.y);
    });
}

bool CanvasDocument::Reorder(UI::ElementId id, int direction) {
    const auto* element = m_asset.FindElement(id);
    if (!element || id == m_asset.rootId || direction == 0) return false;
    std::vector<UI::CanvasElementDefinition*> siblings;
    for (auto& candidate : m_asset.elements)
        if (candidate.parent == element->parent) siblings.push_back(&candidate);
    std::stable_sort(siblings.begin(), siblings.end(), [](auto* a, auto* b) {
        return a->siblingIndex < b->siblingIndex;
    });
    const auto current = std::find(siblings.begin(), siblings.end(), element) - siblings.begin();
    const auto target = current + (direction < 0 ? -1 : 1);
    if (target < 0 || target >= static_cast<decltype(target)>(siblings.size())) return false;
    BeginChange();
    std::swap(siblings[current], siblings[target]);
    for (u32 i = 0; i < static_cast<u32>(siblings.size()); ++i) siblings[i]->siblingIndex = i;
    return true;
}

UI::ElementId CanvasDocument::Duplicate(UI::ElementId id) {
    const auto* source = m_asset.FindElement(id);
    if (!source || id == m_asset.rootId) return {};
    return Paste(Copy(id), source->parent);
}

std::string CanvasDocument::Copy(UI::ElementId id) const {
    if (id == m_asset.rootId || !m_asset.FindElement(id)) return {};
    UI::CanvasAsset fragment = m_asset;
    fragment.bindings.clear();
    fragment.preservedRoot = SerialValue::MakeObject();
    std::erase_if(fragment.elements, [&](const auto& element) {
        if (element.id == m_asset.rootId) return false;
        for (auto* cursor = &element; cursor; cursor = m_asset.FindElement(cursor->parent))
            if (cursor->id == id) return false;
        return true;
    });
    fragment.FindElement(id)->parent = fragment.rootId;
    std::erase_if(fragment.animationTracks, [&](const auto& track) { return !fragment.FindElement(track.element); });
    return "Luma Canvas Elements\n" + UI::CanvasSerializer::SaveToString(fragment, false);
}

UI::ElementId CanvasDocument::Paste(std::string_view clipboard, UI::ElementId parent) {
    constexpr std::string_view header = "Luma Canvas Elements\n";
    if (!clipboard.starts_with(header) || clipboard.size() > 8 * 1024 * 1024 ||
        !m_asset.FindElement(parent)) return {};
    UI::CanvasAsset fragment;
    if (!UI::CanvasSerializer::LoadFromString(fragment, clipboard.substr(header.size())) ||
        !fragment.Validate().IsValid() || fragment.elements.size() < 2) return {};
    BeginChange();
    std::unordered_map<UI::ElementId, UI::ElementId> ids;
    ids.emplace(fragment.rootId, parent);
    for (const auto& element : fragment.elements)
        if (element.id != fragment.rootId) ids.emplace(element.id, NextId());
    u32 order = 0;
    for (const auto& element : m_asset.elements)
        if (element.parent == parent) order = std::max(order, element.siblingIndex + 1);
    for (auto& element : fragment.elements) {
        if (element.id == fragment.rootId) continue;
        element.id = ids.at(element.id);
        if (element.parent == fragment.rootId) {
            element.siblingIndex = order++;
            element.name += " Copy";
            m_selection = element.id;
        }
        element.parent = ids.at(element.parent);
        m_asset.elements.push_back(std::move(element));
    }
    for (auto& track : fragment.animationTracks) {
        if (track.element == fragment.rootId) continue;
        track.element = ids.at(track.element);
        m_asset.animationTracks.push_back(std::move(track));
    }
    return m_selection;
}

bool CanvasDocument::Restore(const std::string& snapshot) {
    UI::CanvasAsset restored;
    if (!UI::CanvasSerializer::LoadFromString(restored, snapshot)) return false;
    m_asset = std::move(restored);
    if (!m_asset.FindElement(m_selection)) m_selection = m_asset.rootId;
    return true;
}

bool CanvasDocument::Undo() {
    if (m_undo.empty()) return false;
    const auto current = UI::CanvasSerializer::SaveToString(m_asset, false);
    const auto snapshot = std::move(m_undo.back());
    m_undo.pop_back();
    if (!Restore(snapshot)) return false;
    m_redo.push_back(current);
    ++m_revision;
    m_dirty = m_path.empty() || snapshot != m_saved;
    return true;
}

bool CanvasDocument::Redo() {
    if (m_redo.empty()) return false;
    const auto current = UI::CanvasSerializer::SaveToString(m_asset, false);
    const auto snapshot = std::move(m_redo.back());
    m_redo.pop_back();
    if (!Restore(snapshot)) return false;
    m_undo.push_back(current);
    ++m_revision;
    m_dirty = m_path.empty() || snapshot != m_saved;
    return true;
}

bool CanvasDocument::Save(std::string* error) {
    if (m_path.empty()) {
        if (error) *error = "Canvas has no assigned asset path";
        return false;
    }
    return SaveAs(m_path, error);
}

bool CanvasDocument::SaveAs(const std::filesystem::path& path, std::string* error) {
    auto output = path;
    if (output.extension().empty()) output.replace_extension(".lcanvas");
    if (output.extension() != ".lcanvas") {
        if (error) *error = "Canvas assets must use the .lcanvas extension";
        return false;
    }
    const auto validation = m_asset.Validate();
    if (!validation.IsValid()) {
        if (error) *error = validation.issues.front().message;
        return false;
    }
    if (!UI::CanvasSerializer::SaveToFile(m_asset, output, error)) return false;
    m_path = std::move(output);
    m_saved = UI::CanvasSerializer::SaveToString(m_asset, false);
    m_dirty = false;
    return true;
}

}  // namespace Luma::CanvasEditor
