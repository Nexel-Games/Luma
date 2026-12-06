#include "Luma/UI/UIRegistry.h"

#include <algorithm>
#include <atomic>
#include <limits>

#include "Luma/UI/UIElementTypeRegistry.h"

namespace Luma::UI {

namespace {
std::atomic<u64> g_nextInstanceId{1};
}

const char* RegistryErrorName(RegistryError error) noexcept {
    switch (error) {
        case RegistryError::None: return "None";
        case RegistryError::InvalidHandle: return "InvalidHandle";
        case RegistryError::InvalidParent: return "InvalidParent";
        case RegistryError::RootOperation: return "RootOperation";
        case RegistryError::HierarchyCycle: return "HierarchyCycle";
        case RegistryError::DuplicateId: return "DuplicateId";
        case RegistryError::AmbiguousPath: return "AmbiguousPath";
        case RegistryError::NotFound: return "NotFound";
    }
    return "Unknown";
}

Registry::Registry() : m_instanceId(g_nextInstanceId.fetch_add(1, std::memory_order_relaxed)) {
    InitializeRoot(NextId(), "Canvas");
}

Registry::Registry(ElementId rootId, std::string_view rootName)
    : m_instanceId(g_nextInstanceId.fetch_add(1, std::memory_order_relaxed)) {
    InitializeRoot(rootId, rootName);
}

void Registry::InitializeRoot(ElementId rootId, std::string_view rootName) {
    Element root;
    root.id = rootId.IsValid() ? rootId : NextId();
    root.type = "RootCanvas";
    root.name = rootName.empty() ? "Canvas" : std::string(rootName);
    m_root = Allocate(std::move(root));
}

ElementId Registry::NextId() {
    return {m_instanceId, m_nextPersistentId++};
}

ElementHandle Registry::Allocate(Element element) {
    u32 slotIndex = 0;
    if (!m_freeSlots.empty()) {
        slotIndex = m_freeSlots.back();
        m_freeSlots.pop_back();
    } else {
        slotIndex = static_cast<u32>(m_slots.size());
        m_slots.emplace_back();
    }
    Slot& slot = m_slots[slotIndex];
    slot.occupied = true;
    slot.value = std::move(element);
    ElementHandle handle{m_instanceId, slotIndex, slot.generation};
    m_byId.emplace(slot.value.id, handle);
    ++m_liveCount;
    return handle;
}

HandleResult Registry::CreateElement(std::string_view type, ElementHandle parent,
                                     std::string_view name, ElementId persistentId) {
    if (!Resolve(parent)) return {{}, RegistryError::InvalidParent};
    if (!ElementTypes().Find(type)) return {{}, RegistryError::NotFound};
    if (!persistentId.IsValid()) persistentId = NextId();
    if (m_byId.contains(persistentId)) return {{}, RegistryError::DuplicateId};

    Element element;
    element.id = persistentId;
    element.type = std::string(type);
    element.name = name.empty() ? std::string(type) : std::string(name);
    element.parent = parent;
    ElementHandle handle = Allocate(std::move(element));
    Resolve(parent)->children.push_back(handle);
    ++m_layoutRevision;
    return {handle, RegistryError::None};
}

Element* Registry::Resolve(ElementHandle handle) {
    if (handle.instance != m_instanceId || handle.slot >= m_slots.size()) return nullptr;
    Slot& slot = m_slots[handle.slot];
    if (!slot.occupied || slot.generation != handle.generation) return nullptr;
    return &slot.value;
}

const Element* Registry::Resolve(ElementHandle handle) const {
    return const_cast<Registry*>(this)->Resolve(handle);
}

void Registry::DestroySubtree(ElementHandle handle) {
    Element* element = Resolve(handle);
    if (!element) return;
    const std::vector<ElementHandle> children = element->children;
    for (ElementHandle child : children) DestroySubtree(child);
    m_byId.erase(element->id);
    Slot& slot = m_slots[handle.slot];
    slot.value = {};
    slot.occupied = false;
    ++slot.generation;
    if (slot.generation == 0) ++slot.generation;
    m_freeSlots.push_back(handle.slot);
    --m_liveCount;
}

RegistryError Registry::DestroyElement(ElementHandle handle) {
    Element* element = Resolve(handle);
    if (!element) return RegistryError::InvalidHandle;
    if (handle == m_root) return RegistryError::RootOperation;
    Element* parent = Resolve(element->parent);
    if (parent) {
        std::erase(parent->children, handle);
    }
    DestroySubtree(handle);
    ++m_layoutRevision;
    return RegistryError::None;
}

bool Registry::IsDescendant(ElementHandle possibleDescendant, ElementHandle ancestor) const {
    const Element* current = Resolve(possibleDescendant);
    while (current && current->parent.IsValid()) {
        if (current->parent == ancestor) return true;
        current = Resolve(current->parent);
    }
    return false;
}

RegistryError Registry::Reparent(ElementHandle handle, ElementHandle newParent) {
    Element* element = Resolve(handle);
    Element* parent = Resolve(newParent);
    if (!element) return RegistryError::InvalidHandle;
    if (!parent) return RegistryError::InvalidParent;
    if (handle == m_root) return RegistryError::RootOperation;
    if (handle == newParent || IsDescendant(newParent, handle)) return RegistryError::HierarchyCycle;
    if (element->parent == newParent) return RegistryError::None;

    if (Element* oldParent = Resolve(element->parent)) std::erase(oldParent->children, handle);
    element->parent = newParent;
    parent->children.push_back(handle);
    ++m_layoutRevision;
    return RegistryError::None;
}

RegistryError Registry::SetSiblingIndex(ElementHandle handle, u32 index) {
    Element* element = Resolve(handle);
    if (!element) return RegistryError::InvalidHandle;
    if (handle == m_root) return RegistryError::RootOperation;
    Element* parent = Resolve(element->parent);
    if (!parent) return RegistryError::InvalidParent;
    auto it = std::find(parent->children.begin(), parent->children.end(), handle);
    if (it == parent->children.end()) return RegistryError::InvalidHandle;
    parent->children.erase(it);
    const usize target = std::min<usize>(index, parent->children.size());
    parent->children.insert(parent->children.begin() + static_cast<isize>(target), handle);
    ++m_layoutRevision;
    return RegistryError::None;
}

RegistryError Registry::InvalidateLayout(ElementHandle handle) {
    if (!Resolve(handle)) return RegistryError::InvalidHandle;
    ++m_layoutRevision;
    return RegistryError::None;
}

ElementHandle Registry::FindById(ElementId id) const {
    auto found = m_byId.find(id);
    return found == m_byId.end() ? ElementHandle{} : found->second;
}

HandleResult Registry::FindByPath(std::string_view path) const {
    ElementHandle current = m_root;
    usize begin = 0;
    while (begin < path.size() && path[begin] == '/') ++begin;
    if (begin == path.size()) return {m_root, RegistryError::None};

    // An optional root-name prefix is accepted.
    usize slash = path.find('/', begin);
    std::string_view first = path.substr(begin, slash == std::string_view::npos ? path.size() - begin
                                                                               : slash - begin);
    if (const Element* root = Resolve(m_root); root && first == root->name) {
        if (slash == std::string_view::npos) return {m_root, RegistryError::None};
        begin = slash + 1;
    }

    while (begin < path.size()) {
        slash = path.find('/', begin);
        std::string_view part = path.substr(begin, slash == std::string_view::npos ? path.size() - begin
                                                                                  : slash - begin);
        const Element* parent = Resolve(current);
        ElementHandle match{};
        for (ElementHandle child : parent->children) {
            const Element* candidate = Resolve(child);
            if (!candidate || candidate->name != part) continue;
            if (match.IsValid()) return {{}, RegistryError::AmbiguousPath};
            match = child;
        }
        if (!match.IsValid()) return {{}, RegistryError::NotFound};
        current = match;
        if (slash == std::string_view::npos) break;
        begin = slash + 1;
    }
    return {current, RegistryError::None};
}

}  // namespace Luma::UI
