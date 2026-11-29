#include "Luma/UI/LayoutEngine.h"

#include <algorithm>
#include <cmath>

namespace Luma::UI {
namespace {

bool SameContext(const LayoutContext& a, const LayoutContext& b) {
    return a.viewportSize.x == b.viewportSize.x && a.viewportSize.y == b.viewportSize.y &&
           a.referenceResolution.x == b.referenceResolution.x &&
           a.referenceResolution.y == b.referenceResolution.y &&
           a.safeArea.left == b.safeArea.left && a.safeArea.top == b.safeArea.top &&
           a.safeArea.right == b.safeArea.right && a.safeArea.bottom == b.safeArea.bottom &&
           a.scalePolicy == b.scalePolicy;
}

f32 ClampAxis(f32 value, f32 minimum, f32 maximum) {
    value = std::max(value, minimum);
    return maximum > 0.0f ? std::min(value, maximum) : value;
}

Rect Constrain(Rect rect, const Element& element, f32 scale) {
    const f32 oldWidth = rect.width;
    const f32 oldHeight = rect.height;
    rect.width = ClampAxis(rect.width, element.layout.minimumSize.x * scale,
                           element.layout.maximumSize.x * scale);
    rect.height = ClampAxis(rect.height, element.layout.minimumSize.y * scale,
                            element.layout.maximumSize.y * scale);
    if (element.layout.aspectRatio > 0.0f && rect.width > 0.0f && rect.height > 0.0f) {
        const f32 current = rect.width / rect.height;
        if (current > element.layout.aspectRatio)
            rect.width = rect.height * element.layout.aspectRatio;
        else
            rect.height = rect.width / element.layout.aspectRatio;
    }
    rect.x += (oldWidth - rect.width) * element.rectTransform.pivot.x;
    rect.y += (oldHeight - rect.height) * element.rectTransform.pivot.y;
    return rect;
}

Rect AnchoredRect(const Rect& parent, const Element& child, f32 scale) {
    const auto& transform = child.rectTransform;
    Rect result;
    if (transform.anchorMin.x == transform.anchorMax.x) {
        result.width = child.layout.preferredSize.x * scale * transform.scale.x;
        result.x = parent.x + parent.width * transform.anchorMin.x +
                   transform.offsetMin.x * scale - result.width * transform.pivot.x;
    } else {
        result.x = parent.x + parent.width * transform.anchorMin.x + transform.offsetMin.x * scale;
        const f32 right = parent.x + parent.width * transform.anchorMax.x +
                          transform.offsetMax.x * scale;
        result.width = std::max(0.0f, right - result.x) * transform.scale.x;
    }
    if (transform.anchorMin.y == transform.anchorMax.y) {
        result.height = child.layout.preferredSize.y * scale * transform.scale.y;
        result.y = parent.y + parent.height * transform.anchorMin.y +
                   transform.offsetMin.y * scale - result.height * transform.pivot.y;
    } else {
        result.y = parent.y + parent.height * transform.anchorMin.y + transform.offsetMin.y * scale;
        const f32 bottom = parent.y + parent.height * transform.anchorMax.y +
                           transform.offsetMax.y * scale;
        result.height = std::max(0.0f, bottom - result.y) * transform.scale.y;
    }
    return Constrain(result, child, scale);
}

Rect ContentRect(const Rect& parent, const LayoutComponent& layout, f32 scale) {
    Rect result;
    result.x = parent.x + layout.padding.left * scale;
    result.y = parent.y + layout.padding.top * scale;
    result.width = std::max(0.0f, parent.width -
        (layout.padding.left + layout.padding.right) * scale);
    result.height = std::max(0.0f, parent.height -
        (layout.padding.top + layout.padding.bottom) * scale);
    return result;
}

void ArrangeChildren(Registry& registry, Element& parent, f32 scale, usize& count);

void ArrangeElement(Registry& registry, ElementHandle handle, Rect rect, f32 scale, usize& count) {
    Element* element = registry.Resolve(handle);
    if (!element) return;
    element->computedRect = Constrain(rect, *element, scale);
    ++count;
    ArrangeChildren(registry, *element, scale, count);
}

void ArrangeFree(Registry& registry, Element& parent, f32 scale, usize& count) {
    for (ElementHandle handle : parent.children) {
        Element* child = registry.Resolve(handle);
        if (!child) continue;
        ArrangeElement(registry, handle, AnchoredRect(parent.computedRect, *child, scale), scale, count);
    }
}

void ArrangeHorizontal(Registry& registry, Element& parent, f32 scale, usize& count) {
    const Rect content = ContentRect(parent.computedRect, parent.layout, scale);
    const f32 spacing = parent.layout.spacing * scale;
    f32 fixed = spacing * static_cast<f32>(parent.children.empty() ? 0 : parent.children.size() - 1);
    f32 totalFlex = 0.0f;
    for (ElementHandle handle : parent.children) {
        const Element* child = registry.Resolve(handle);
        if (!child) continue;
        if (child->layout.flex > 0.0f) totalFlex += child->layout.flex;
        else fixed += child->layout.preferredSize.x * scale;
    }
    const f32 remaining = std::max(0.0f, content.width - fixed);
    f32 x = content.x;
    for (ElementHandle handle : parent.children) {
        Element* child = registry.Resolve(handle);
        if (!child) continue;
        const f32 width = child->layout.flex > 0.0f && totalFlex > 0.0f
            ? remaining * child->layout.flex / totalFlex
            : child->layout.preferredSize.x * scale;
        ArrangeElement(registry, handle, {x, content.y, width, content.height}, scale, count);
        x += width + spacing;
    }
}

void ArrangeVertical(Registry& registry, Element& parent, f32 scale, usize& count) {
    const Rect content = ContentRect(parent.computedRect, parent.layout, scale);
    const f32 spacing = parent.layout.spacing * scale;
    f32 fixed = spacing * static_cast<f32>(parent.children.empty() ? 0 : parent.children.size() - 1);
    f32 totalFlex = 0.0f;
    for (ElementHandle handle : parent.children) {
        const Element* child = registry.Resolve(handle);
        if (!child) continue;
        if (child->layout.flex > 0.0f) totalFlex += child->layout.flex;
        else fixed += child->layout.preferredSize.y * scale;
    }
    const f32 remaining = std::max(0.0f, content.height - fixed);
    f32 y = content.y;
    for (ElementHandle handle : parent.children) {
        Element* child = registry.Resolve(handle);
        if (!child) continue;
        const f32 height = child->layout.flex > 0.0f && totalFlex > 0.0f
            ? remaining * child->layout.flex / totalFlex
            : child->layout.preferredSize.y * scale;
        ArrangeElement(registry, handle, {content.x, y, content.width, height}, scale, count);
        y += height + spacing;
    }
}

void ArrangeGrid(Registry& registry, Element& parent, f32 scale, usize& count) {
    const Rect content = ContentRect(parent.computedRect, parent.layout, scale);
    const u32 columns = std::max(1u, parent.layout.gridColumns);
    const u32 rows = std::max(1u, static_cast<u32>((parent.children.size() + columns - 1) / columns));
    const f32 spacing = parent.layout.spacing * scale;
    const f32 cellWidth = std::max(0.0f, (content.width - spacing * (columns - 1)) / columns);
    const f32 cellHeight = std::max(0.0f, (content.height - spacing * (rows - 1)) / rows);
    for (usize i = 0; i < parent.children.size(); ++i) {
        const u32 column = static_cast<u32>(i) % columns;
        const u32 row = static_cast<u32>(i) / columns;
        ArrangeElement(registry, parent.children[i],
                       {content.x + column * (cellWidth + spacing),
                        content.y + row * (cellHeight + spacing), cellWidth, cellHeight},
                       scale, count);
    }
}

void ArrangeWrap(Registry& registry, Element& parent, f32 scale, usize& count) {
    const Rect content = ContentRect(parent.computedRect, parent.layout, scale);
    const f32 spacing = parent.layout.spacing * scale;
    f32 x = content.x, y = content.y, lineHeight = 0.0f;
    for (ElementHandle handle : parent.children) {
        Element* child = registry.Resolve(handle);
        if (!child) continue;
        const f32 width = child->layout.preferredSize.x * scale;
        const f32 height = child->layout.preferredSize.y * scale;
        if (x > content.x && x + width > content.Right()) {
            x = content.x;
            y += lineHeight + spacing;
            lineHeight = 0.0f;
        }
        ArrangeElement(registry, handle, {x, y, width, height}, scale, count);
        x += width + spacing;
        lineHeight = std::max(lineHeight, height);
    }
}

void ArrangeChildren(Registry& registry, Element& parent, f32 scale, usize& count) {
    switch (parent.layout.type) {
        case LayoutType::Horizontal: ArrangeHorizontal(registry, parent, scale, count); break;
        case LayoutType::Vertical: ArrangeVertical(registry, parent, scale, count); break;
        case LayoutType::Grid: ArrangeGrid(registry, parent, scale, count); break;
        case LayoutType::Wrap: ArrangeWrap(registry, parent, scale, count); break;
        case LayoutType::None:
        case LayoutType::Overlay: ArrangeFree(registry, parent, scale, count); break;
    }
}

}  // namespace

LayoutResult LayoutEngine::Update(Registry& registry, const LayoutContext& context) {
    auto& cache = m_cache[registry.InstanceId()];
    if (cache.revision == registry.LayoutRevision() && SameContext(cache.context, context)) {
        LayoutResult reused = cache.result;
        reused.recomputed = false;
        reused.arrangedElements = 0;
        return reused;
    }

    LayoutResult result;
    result.recomputed = true;
    if (context.scalePolicy == CanvasScalePolicy::ScaleWithScreenSize &&
        context.referenceResolution.x > 0.0f && context.referenceResolution.y > 0.0f) {
        result.scale = std::min(context.viewportSize.x / context.referenceResolution.x,
                                context.viewportSize.y / context.referenceResolution.y);
    }
    if (!(result.scale > 0.0f) || !std::isfinite(result.scale)) result.scale = 1.0f;
    result.rootRect = {
        context.safeArea.left,
        context.safeArea.top,
        std::max(0.0f, context.viewportSize.x - context.safeArea.left - context.safeArea.right),
        std::max(0.0f, context.viewportSize.y - context.safeArea.top - context.safeArea.bottom)};
    if (Element* root = registry.Resolve(registry.Root())) {
        root->computedRect = result.rootRect;
        result.arrangedElements = 1;
        ArrangeChildren(registry, *root, result.scale, result.arrangedElements);
    }
    cache = {registry.LayoutRevision(), context, result};
    return result;
}

}  // namespace Luma::UI
