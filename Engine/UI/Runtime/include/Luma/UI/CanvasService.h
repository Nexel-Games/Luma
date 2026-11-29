#pragma once

#include <memory>
#include <vector>

#include "Luma/Core/Types.h"
#include "Luma/UI/CanvasInstance.h"

namespace Luma::UI {

struct CanvasInstanceHandle {
    static constexpr u32 kInvalidSlot = ~0u;
    u64 service = 0;
    u32 slot = kInvalidSlot;
    u32 generation = 0;

    bool IsValid() const { return service != 0 && slot != kInvalidSlot && generation != 0; }
    explicit operator bool() const { return IsValid(); }
    bool operator==(const CanvasInstanceHandle&) const = default;
};

enum class CanvasOwnership : u8 { Scene, Owner, Persistent };

struct CanvasInstantiateOptions {
    CanvasOwnership ownership = CanvasOwnership::Scene;
    u64 scene = 0;
    u64 owner = 0;
    bool visible = true;
    bool enabled = true;
};

struct CanvasInstantiateResult {
    CanvasInstanceHandle handle{};
    std::string error;
    explicit operator bool() const { return handle.IsValid(); }
};

class CanvasService {
public:
    CanvasService();
    CanvasService(const CanvasService&) = delete;
    CanvasService& operator=(const CanvasService&) = delete;

    CanvasInstantiateResult Instantiate(std::shared_ptr<const CanvasAsset> asset,
                                        CanvasInstantiateOptions options = {});
    bool Destroy(CanvasInstanceHandle handle);
    usize DestroyForOwner(u64 owner);
    usize DestroyForScene(u64 scene);
    usize DestroyTransient();

    CanvasInstance* Resolve(CanvasInstanceHandle handle);
    const CanvasInstance* Resolve(CanvasInstanceHandle handle) const;
    usize Size() const { return m_liveCount; }
    u64 ServiceId() const { return m_serviceId; }

private:
    struct Slot {
        std::unique_ptr<CanvasInstance> instance;
        CanvasInstantiateOptions options{};
        u32 generation = 1;
    };

    CanvasInstanceHandle Allocate(std::unique_ptr<CanvasInstance> instance,
                                  CanvasInstantiateOptions options);
    bool DestroySlot(u32 slot);

    u64 m_serviceId = 0;
    std::vector<Slot> m_slots;
    std::vector<u32> m_freeSlots;
    usize m_liveCount = 0;
};

}  // namespace Luma::UI
