#include "Luma/UI/CanvasAsset.h"

#include <unordered_map>
#include <unordered_set>
#include <random>
#include <cmath>

#include "Luma/UI/UIElementTypeRegistry.h"

namespace Luma::UI {

const CanvasElementDefinition* CanvasAsset::FindElement(ElementId id) const {
    for (const auto& element : elements)
        if (element.id == id) return &element;
    return nullptr;
}

CanvasElementDefinition* CanvasAsset::FindElement(ElementId id) {
    return const_cast<CanvasElementDefinition*>(
        const_cast<const CanvasAsset*>(this)->FindElement(id));
}

const CanvasBindingDefinition* CanvasAsset::FindBinding(ElementId id) const {
    for (const auto& binding : bindings)
        if (binding.id == id) return &binding;
    return nullptr;
}

CanvasAsset CanvasAsset::CreateDefault(std::string canvasName) {
    CanvasAsset asset;
    std::random_device entropy;
    auto next64 = [&] {
        u64 value = 0;
        for (int i = 0; i < 4; ++i) value = (value << 16) ^ static_cast<u64>(entropy());
        return value;
    };
    asset.assetId = {next64(), next64()};
    if (!asset.assetId.IsValid()) asset.assetId.low = 1;
    asset.name = std::move(canvasName);
    CanvasElementDefinition root;
    root.id = {asset.assetId.high, 2};
    root.type = "RootCanvas";
    root.name = "Canvas";
    root.rectTransform.anchorMax = {1.0f, 1.0f};
    asset.rootId = root.id;
    asset.elements.push_back(std::move(root));
    return asset;
}

CanvasValidationResult CanvasAsset::Validate() const {
    CanvasValidationResult result;
    auto issue = [&](std::string code, std::string message, ElementId element = {}) {
        result.issues.push_back({std::move(code), std::move(message), element});
    };
    if (schemaVersion == 0 || schemaVersion > kSchemaVersion)
        issue("UI-ASSET-002", "Unsupported Canvas schema version");
    if (!assetId.IsValid()) issue("UI-ASSET-002", "Canvas asset ID is missing");
    if (referenceResolution.x <= 0.0f || referenceResolution.y <= 0.0f)
        issue("UI-LAYOUT-001", "Reference resolution must be positive");
    if (!rootId.IsValid()) issue("UI-HIERARCHY-001", "Root element ID is missing");

    std::unordered_map<ElementId, const CanvasElementDefinition*> byId;
    for (const auto& element : elements) {
        if (!element.id.IsValid()) {
            issue("UI-HIERARCHY-001", "Element ID is missing");
            continue;
        }
        if (!byId.emplace(element.id, &element).second)
            issue("UI-HIERARCHY-001", "Duplicate element ID", element.id);
        if (!ElementTypes().Find(element.type))
            issue("UI-ASSET-002", "Unsupported element type '" + element.type + "'", element.id);
        if (static_cast<u8>(element.layout.type) > static_cast<u8>(LayoutType::Wrap) ||
            element.layout.gridColumns == 0 || element.layout.spacing < 0.0f ||
            element.layout.preferredSize.x < 0.0f || element.layout.preferredSize.y < 0.0f ||
            element.layout.minimumSize.x < 0.0f || element.layout.minimumSize.y < 0.0f ||
            element.layout.maximumSize.x < 0.0f || element.layout.maximumSize.y < 0.0f ||
            element.layout.flex < 0.0f || element.layout.aspectRatio < 0.0f) {
            issue("UI-LAYOUT-001", "Element has invalid layout constraints", element.id);
        }
        if (static_cast<u8>(element.visual.type) > static_cast<u8>(VisualType::Shape) ||
            static_cast<u8>(element.visual.fillDirection) >
                static_cast<u8>(FillDirection::BottomToTop) ||
            element.visual.opacity < 0.0f || element.visual.opacity > 1.0f ||
            element.visual.progress < 0.0f || element.visual.progress > 1.0f ||
            element.visual.uv.width < 0.0f || element.visual.uv.height < 0.0f) {
            issue("UI-RENDER-001", "Element has invalid visual properties", element.id);
        }
        if (static_cast<u8>(element.visual.shape) > static_cast<u8>(ShapeType::Ellipse) ||
            element.text.fontSize <= 0.0f || element.text.lineSpacing < 0.0f ||
            static_cast<u8>(element.text.horizontalAlignment) >
                static_cast<u8>(HorizontalTextAlignment::Right) ||
            static_cast<u8>(element.text.verticalAlignment) >
                static_cast<u8>(VerticalTextAlignment::Bottom) ||
            static_cast<u8>(element.text.wrap) > static_cast<u8>(TextWrapMode::Word)) {
            issue("UI-RENDER-001", "Element has invalid typography properties", element.id);
        }
    }
    auto root = byId.find(rootId);
    if (root == byId.end()) issue("UI-HIERARCHY-001", "Root element does not exist", rootId);
    else if (root->second->parent.IsValid())
        issue("UI-HIERARCHY-001", "Root element cannot have a parent", rootId);

    for (const auto& element : elements) {
        if (element.id == rootId) continue;
        if (!element.parent.IsValid() || !byId.contains(element.parent))
            issue("UI-HIERARCHY-001", "Element parent does not exist", element.id);

        std::unordered_set<ElementId> visited;
        const CanvasElementDefinition* cursor = &element;
        while (cursor && cursor->parent.IsValid()) {
            if (!visited.insert(cursor->id).second) {
                issue("UI-HIERARCHY-002", "Hierarchy cycle detected", element.id);
                break;
            }
            auto parent = byId.find(cursor->parent);
            cursor = parent == byId.end() ? nullptr : parent->second;
        }
    }

    std::unordered_set<std::string> aliases;
    std::unordered_set<ElementId> bindingIds;
    for (const auto& binding : bindings) {
        if (!binding.id.IsValid() || !bindingIds.insert(binding.id).second)
            issue("UI-BINDING-001", "Binding ID is missing or duplicated", binding.element);
        const auto element = byId.find(binding.element);
        if (element == byId.end()) {
            issue("UI-BINDING-001", "Binding target does not exist", binding.element);
            continue;
        }
        if (binding.alias.empty() || !aliases.insert(binding.alias).second)
            issue("UI-BINDING-001", "Binding alias is empty or duplicated", binding.element);
        if (!binding.expectedType.empty() && binding.expectedType != element->second->type)
            issue("UI-BINDING-002", "Binding type does not match its element", binding.element);
    }
    std::unordered_set<ElementId> animated;
    for (const auto& track : animationTracks) {
        if (!byId.contains(track.element) || !animated.insert(track.element).second || track.keys.empty())
            issue("UI-ANIM-001", "Animation track has a missing or duplicate element or no keys", track.element);
        f32 previous = -1.0f;
        for (const auto& key : track.keys) {
            if (!std::isfinite(key.time) || key.time < 0 || key.time <= previous ||
                !std::isfinite(key.offset.x) || !std::isfinite(key.offset.y) ||
                !std::isfinite(key.rotation) || !(key.opacity >= 0 && key.opacity <= 1)) {
                issue("UI-ANIM-002", "Animation keys require finite values and strictly increasing times",
                      track.element);
                break;
            }
            previous = key.time;
        }
    }
    return result;
}

}  // namespace Luma::UI
