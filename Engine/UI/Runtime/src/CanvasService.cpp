#include "Luma/UI/CanvasService.h"

#include <atomic>

namespace Luma::UI {
namespace {
std::atomic<u64> g_nextCanvasServiceId{1};
}

CanvasService::CanvasService()
    : m_serviceId(g_nextCanvasServiceId.fetch_add(1, std::memory_order_relaxed)) {}

CanvasInstanceHandle CanvasService::Allocate(std::unique_ptr<CanvasInstance> instance,
                                             CanvasInstantiateOptions options) {
    u32 slotIndex = 0;
    if (m_freeSlots.empty()) {
        slotIndex = static_cast<u32>(m_slots.size());
        m_slots.emplace_back();
    } else {
        slotIndex = m_freeSlots.back();
        m_freeSlots.pop_back();
    }
    Slot& slot = m_slots[slotIndex];
    slot.instance = std::move(instance);
    slot.options = options;
    ++m_liveCount;
    return {m_serviceId, slotIndex, slot.generation};
}

CanvasInstantiateResult CanvasService::Instantiate(std::shared_ptr<const CanvasAsset> asset,
                                                   CanvasInstantiateOptions options) {
    std::string error;
    std::unique_ptr<CanvasInstance> instance = CanvasInstance::Create(std::move(asset), &error);
    if (!instance) return {{}, std::move(error)};
    instance->SetVisible(options.visible);
    instance->SetEnabled(options.enabled);
    return {Allocate(std::move(instance), options), {}};
}

CanvasInstance* CanvasService::Resolve(CanvasInstanceHandle handle) {
    if (handle.service != m_serviceId || handle.slot >= m_slots.size()) return nullptr;
    Slot& slot = m_slots[handle.slot];
    if (!slot.instance || slot.generation != handle.generation) return nullptr;
    return slot.instance.get();
}

const CanvasInstance* CanvasService::Resolve(CanvasInstanceHandle handle) const {
    return const_cast<CanvasService*>(this)->Resolve(handle);
}

bool CanvasService::DestroySlot(u32 slotIndex) {
    if (slotIndex >= m_slots.size() || !m_slots[slotIndex].instance) return false;
    Slot& slot = m_slots[slotIndex];
    slot.instance.reset();
    slot.options = {};
    ++slot.generation;
    if (slot.generation == 0) ++slot.generation;
    m_freeSlots.push_back(slotIndex);
    --m_liveCount;
    return true;
}

bool CanvasService::Destroy(CanvasInstanceHandle handle) {
    if (!Resolve(handle)) return false;
    return DestroySlot(handle.slot);
}

usize CanvasService::DestroyForOwner(u64 owner) {
    usize count = 0;
    for (u32 i = 0; i < m_slots.size(); ++i) {
        const Slot& slot = m_slots[i];
        if (slot.instance && slot.options.ownership == CanvasOwnership::Owner &&
            slot.options.owner == owner) count += DestroySlot(i) ? 1 : 0;
    }
    return count;
}

usize CanvasService::DestroyForScene(u64 scene) {
    usize count = 0;
    for (u32 i = 0; i < m_slots.size(); ++i) {
        const Slot& slot = m_slots[i];
        if (slot.instance && slot.options.ownership == CanvasOwnership::Scene &&
            slot.options.scene == scene) count += DestroySlot(i) ? 1 : 0;
    }
    return count;
}

usize CanvasService::DestroyTransient() {
    usize count = 0;
    for (u32 i = 0; i < m_slots.size(); ++i) {
        const Slot& slot = m_slots[i];
        if (slot.instance && slot.options.ownership != CanvasOwnership::Persistent)
            count += DestroySlot(i) ? 1 : 0;
    }
    return count;
}

}  // namespace Luma::UI
