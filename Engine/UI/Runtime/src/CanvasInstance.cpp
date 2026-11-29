#include "Luma/UI/CanvasInstance.h"

#include <unordered_map>
#include <algorithm>
#include <cmath>

namespace Luma::UI {

void CanvasInstance::SampleAnimation(f32 time) {
    if (!std::isfinite(time)) return;
    for (const auto& track : m_asset->animationTracks) {
        const auto handle = m_elements.FindById(track.element);
        auto* element = m_elements.Resolve(handle);
        if (!element || track.keys.empty()) continue;
        const auto upper = std::upper_bound(track.keys.begin(), track.keys.end(), time,
                                          [](f32 t, const auto& key) { return t < key.time; });
        const auto& a = upper == track.keys.begin() ? track.keys.front() : *(upper - 1);
        const auto& b = upper == track.keys.end() ? track.keys.back() : *upper;
        const f32 alpha = a.time == b.time ? 0.0f : (time - a.time) / (b.time - a.time);
        const auto* source = m_asset->FindElement(track.element);
        const Math::Vec2 offset{std::lerp(a.offset.x, b.offset.x, alpha), std::lerp(a.offset.y, b.offset.y, alpha)};
        element->rectTransform.offsetMin = {source->rectTransform.offsetMin.x + offset.x,
                                            source->rectTransform.offsetMin.y + offset.y};
        element->rectTransform.offsetMax = {source->rectTransform.offsetMax.x + offset.x,
                                            source->rectTransform.offsetMax.y + offset.y};
        element->rectTransform.rotationDegrees = std::lerp(a.rotation, b.rotation, alpha);
        element->visual.opacity = std::lerp(a.opacity, b.opacity, alpha);
        m_elements.InvalidateLayout(handle);
    }
}

void CanvasInstance::ResetAnimation() {
    for (const auto& track : m_asset->animationTracks) {
        const auto handle = m_elements.FindById(track.element);
        if (auto* element = m_elements.Resolve(handle)) {
            const auto* source = m_asset->FindElement(track.element);
            element->rectTransform = source->rectTransform;
            element->visual.opacity = source->visual.opacity;
            m_elements.InvalidateLayout(handle);
        }
    }
}

std::unique_ptr<CanvasInstance> CanvasInstance::Create(std::shared_ptr<const CanvasAsset> asset,
                                                      std::string* error) {
    if (!asset) {
        if (error) *error = "UI-ASSET-001: Canvas Asset is null";
        return {};
    }
    const CanvasValidationResult validation = asset->Validate();
    if (!validation.IsValid()) {
        if (error) *error = validation.issues.front().code + ": " + validation.issues.front().message;
        return {};
    }
    const CanvasElementDefinition* rootDefinition = asset->FindElement(asset->rootId);
    Registry elements(asset->rootId, rootDefinition ? rootDefinition->name : "Canvas");
    Element* root = elements.Resolve(elements.Root());
    root->rectTransform = rootDefinition->rectTransform;
    root->layout = rootDefinition->layout;
    root->visual = rootDefinition->visual;
    root->text = rootDefinition->text;
    root->enabled = rootDefinition->enabled;
    root->visible = rootDefinition->visible;

    std::unordered_map<ElementId, ElementHandle> handles;
    handles.emplace(asset->rootId, elements.Root());
    usize remaining = asset->elements.size() - 1;
    while (remaining > 0) {
        bool progressed = false;
        for (const auto& definition : asset->elements) {
            if (definition.id == asset->rootId || handles.contains(definition.id)) continue;
            const auto parent = handles.find(definition.parent);
            if (parent == handles.end()) continue;
            HandleResult created = elements.CreateElement(definition.type, parent->second,
                                                          definition.name, definition.id);
            if (!created) {
                if (error) *error = std::string("UI-RUNTIME-001: could not instantiate element: ") +
                                    RegistryErrorName(created.error);
                return {};
            }
            Element* live = elements.Resolve(created.handle);
            live->rectTransform = definition.rectTransform;
            live->layout = definition.layout;
            live->visual = definition.visual;
            live->text = definition.text;
            live->enabled = definition.enabled;
            live->visible = definition.visible;
            handles.emplace(definition.id, created.handle);
            --remaining;
            progressed = true;
        }
        if (!progressed) {
            if (error) *error = "UI-HIERARCHY-001: could not resolve Canvas hierarchy";
            return {};
        }
    }

    // Serialized sibling indices define visual order independently of file order.
    for (const auto& definition : asset->elements) {
        if (definition.id == asset->rootId) continue;
        elements.SetSiblingIndex(handles.at(definition.id), definition.siblingIndex);
    }
    return std::unique_ptr<CanvasInstance>(
        new CanvasInstance(std::move(asset), std::move(elements)));
}

}  // namespace Luma::UI
