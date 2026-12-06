#pragma once

#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "Luma/UI/UIHandle.h"
#include "Luma/UI/UITypes.h"

namespace Luma::UI {

struct Element {
    ElementId id{};
    ElementTypeId type;
    std::string name;
    ElementHandle parent{};
    std::vector<ElementHandle> children;
    RectTransform rectTransform{};
    LayoutComponent layout{};
    VisualComponent visual{};
    TextComponent text{};
    Rect computedRect{};
    bool enabled = true;
    bool visible = true;
};

struct HandleResult {
    ElementHandle handle{};
    RegistryError error = RegistryError::None;
    explicit operator bool() const { return error == RegistryError::None && handle.IsValid(); }
};

class Registry {
public:
    Registry();
    Registry(ElementId rootId, std::string_view rootName);
    ~Registry() = default;
    Registry(const Registry&) = delete;
    Registry& operator=(const Registry&) = delete;
    Registry(Registry&&) noexcept = default;
    Registry& operator=(Registry&&) noexcept = default;

    u64 InstanceId() const { return m_instanceId; }
    ElementHandle Root() const { return m_root; }

    HandleResult CreateElement(std::string_view type, ElementHandle parent,
                               std::string_view name, ElementId persistentId = {});
    RegistryError DestroyElement(ElementHandle element);
    RegistryError Reparent(ElementHandle element, ElementHandle newParent);
    RegistryError SetSiblingIndex(ElementHandle element, u32 index);
    RegistryError InvalidateLayout(ElementHandle element);
    u64 LayoutRevision() const { return m_layoutRevision; }

    Element* Resolve(ElementHandle handle);
    const Element* Resolve(ElementHandle handle) const;
    ElementHandle FindById(ElementId id) const;
    HandleResult FindByPath(std::string_view path) const;
    usize Size() const { return m_liveCount; }

private:
    struct Slot {
        Element value;
        u32 generation = 1;
        bool occupied = false;
    };

    ElementHandle Allocate(Element element);
    void DestroySubtree(ElementHandle element);
    bool IsDescendant(ElementHandle possibleDescendant, ElementHandle ancestor) const;
    ElementId NextId();
    void InitializeRoot(ElementId rootId, std::string_view rootName);

    u64 m_instanceId = 0;
    u64 m_nextPersistentId = 1;
    ElementHandle m_root{};
    std::vector<Slot> m_slots;
    std::vector<u32> m_freeSlots;
    std::unordered_map<ElementId, ElementHandle> m_byId;
    usize m_liveCount = 0;
    u64 m_layoutRevision = 1;
};

}  // namespace Luma::UI
