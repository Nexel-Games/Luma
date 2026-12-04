#pragma once

#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "Luma/Input/Asset/InputActionAsset.h"
#include "Luma/Input/Core/InputValue.h"
#include "Luma/Input/Evaluation/ActionPhase.h"
#include "Luma/Input/Runtime/ActionEvent.h"

namespace Luma::Input {

class DeviceManager;
class InputDevice;

// A runtime input instance (spec §22). Separates authoring (the shared const
// InputActionAsset) from per-owner runtime state: active maps, action values
// and phases, interaction/processor state, assigned devices, binding overrides
// and event subscriptions. Two instances referencing one asset are fully
// independent — Player 1 jumping never performs Player 2's Jump (spec §22).
//
// Each Update(now) runs the pipeline for every action in every active map:
// resolve bindings → read device controls → binding processors → composite →
// action processors → arbitration → interactions → phase → events (spec §27).
// All state lives here, so the pipeline never mutates the asset or a device.

struct InputSettings {
    f32 buttonPressPoint = 0.5f;   // default actuation threshold for buttons
    f32 valueActuation = 1e-4f;    // threshold a Value/PassThrough counts as active
};

class InputInstance {
public:
    InputInstance(const InputActionAsset& asset, DeviceManager& devices,
                  InputSettings settings = {});
    ~InputInstance();

    InputInstance(const InputInstance&) = delete;
    InputInstance& operator=(const InputInstance&) = delete;

    const InputActionAsset& Asset() const noexcept { return *m_asset; }

    // --- Map activation (runtime state, not the asset — spec §11/§23) -------
    bool EnableMap(std::string_view name);
    bool EnableMap(const Guid& mapId);
    bool DisableMap(std::string_view name);
    bool DisableMap(const Guid& mapId);
    // Disables every currently-active map, then enables `name` (spec §23).
    bool SwitchMap(std::string_view name);
    void DisableAllMaps();
    bool IsMapEnabled(const Guid& mapId) const;
    bool IsMapEnabled(std::string_view name) const;
    std::vector<Guid> ActiveMaps() const;

    // --- Update -------------------------------------------------------------
    // Rolls state forward and evaluates all active actions at time `now`.
    void Update(InputTime now);

    // --- Polling (spec §30) -------------------------------------------------
    bool ReadBool(std::string_view map, std::string_view action) const;
    f32 ReadFloat(std::string_view map, std::string_view action) const;
    Math::Vec2 ReadVector2(std::string_view map, std::string_view action) const;
    Math::Vec3 ReadVector3(std::string_view map, std::string_view action) const;
    InputValue ReadValue(std::string_view map, std::string_view action) const;

    bool IsActionEnabled(std::string_view map, std::string_view action) const;
    bool IsPressed(std::string_view map, std::string_view action) const;
    bool WasPressedThisUpdate(std::string_view map, std::string_view action) const;
    bool WasReleasedThisUpdate(std::string_view map, std::string_view action) const;
    bool WasPerformedThisUpdate(std::string_view map, std::string_view action) const;
    ActionPhase GetPhase(std::string_view map, std::string_view action) const;
    InputTime GetDuration(std::string_view map, std::string_view action) const;
    DeviceId GetTriggeringDevice(std::string_view map, std::string_view action) const;

    // Enable/disable a single action without touching its map (spec §12).
    bool SetActionEnabled(std::string_view map, std::string_view action, bool enabled);

    // --- Events (spec §29) --------------------------------------------------
    u64 Subscribe(ActionCallback callback);
    void Unsubscribe(u64 token);

    // --- Device pairing (spec §26) ------------------------------------------
    // With no devices assigned, the instance reads every connected device. Once
    // a device is assigned, only assigned devices feed it (local multiplayer).
    void AssignDevice(DeviceId id);
    void UnassignDevice(DeviceId id);
    void ClearAssignedDevices();
    const std::vector<DeviceId>& AssignedDevices() const noexcept { return m_assigned; }

    // --- Binding overrides (spec §16, §33) ----------------------------------
    // Overrides live on the instance, never the shared asset. Applying one
    // re-resolves affected bindings.
    void ApplyBindingOverride(const Guid& bindingId, std::string controlPath);
    void RemoveBindingOverride(const Guid& bindingId);
    void ResetAllOverrides();
    bool HasOverride(const Guid& bindingId) const;
    const std::unordered_map<Guid, std::string>& Overrides() const noexcept { return m_overrides; }
    // Replaces all overrides with a loaded set (spec §33 load) and re-resolves.
    void LoadOverrides(std::unordered_map<Guid, std::string> overrides);

    // --- Rebuild (after a device change or override change) -----------------
    // Re-resolves every binding's control path to live device controls. Called
    // automatically on device connect/disconnect and override changes.
    void ResolveBindings();

    // Internal structures are defined in the .cpp (pimpl-free but opaque here).
    struct ActionState;

private:
    void DispatchEvents();

    const InputActionAsset* m_asset;
    DeviceManager* m_devices;
    InputSettings m_settings;

    std::vector<Guid> m_activeMaps;
    std::vector<DeviceId> m_assigned;
    std::unordered_map<Guid, std::string> m_overrides;

    // One runtime state object per (map,action). Built once; resolution refreshed
    // on device/override change.
    std::vector<std::unique_ptr<ActionState>> m_actions;
    std::unordered_map<Guid, ActionState*> m_byActionId;

    struct Subscriber { u64 token; ActionCallback cb; };
    std::vector<Subscriber> m_subscribers;
    u64 m_nextToken = 1;
    u64 m_deviceSub = 0;

    std::vector<ActionEvent> m_pendingEvents;
    InputTime m_now = 0.0;

    ActionState* Find(std::string_view map, std::string_view action) const;
};

}  // namespace Luma::Input
