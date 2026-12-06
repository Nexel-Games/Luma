#pragma once

#include <functional>
#include <memory>
#include <vector>

#include "Luma/Input/Core/InputTypes.h"
#include "Luma/Input/Devices/InputDevice.h"

// Device registry and lifecycle owner (spec §6). Enumerates devices, assigns
// stable runtime ids, and tracks connection state with hot-plug support. On
// disconnect it resets the device's control state so no gameplay action is left
// stuck, then notifies subscribers; it never leaves an invalid device
// reference. The manager owns every device it holds (unique_ptr), so a handed
// device cannot outlive the manager.

namespace Luma::Input {

enum class DeviceChange : u8 { Registered, Connected, Disconnected, Removed };

class DeviceManager {
public:
    using Callback = std::function<void(DeviceId, DeviceChange)>;

    DeviceManager() = default;
    DeviceManager(const DeviceManager&) = delete;
    DeviceManager& operator=(const DeviceManager&) = delete;

    // Takes ownership, assigns a fresh id, marks the device connected, and
    // notifies subscribers (Registered then Connected). Returns the id.
    DeviceId Register(std::unique_ptr<InputDevice> device);

    // Permanently removes a device (e.g. a transient test device). Fires
    // Disconnected (if it was connected) then Removed. No-op for unknown ids.
    void Remove(DeviceId id);

    // Marks connect/disconnect without destroying the device object, preserving
    // any saved binding configuration (spec §6). Disconnect resets control
    // state and fires Disconnected; reconnect fires Connected.
    void SetConnected(DeviceId id, bool connected, InputTime time);

    InputDevice* Find(DeviceId id) noexcept;
    const InputDevice* Find(DeviceId id) const noexcept;

    // First connected device of a type, or nullptr. Convenience for the single
    // keyboard/mouse the platform bridge maintains.
    InputDevice* First(DeviceType type) noexcept;

    // All owned devices (connected or not), in registration order.
    std::vector<InputDevice*> Devices();
    std::vector<const InputDevice*> Devices() const;
    std::vector<InputDevice*> ConnectedDevices();

    usize Count() const noexcept { return m_devices.size(); }

    // Rolls every device's state forward one update (spec §27 step 3 boundary).
    void BeginFrame() noexcept;

    // Subscription with a token for safe removal (spec §29 safe lifetimes).
    u64 Subscribe(Callback callback);
    void Unsubscribe(u64 token);

private:
    void Notify(DeviceId id, DeviceChange change);

    struct Entry {
        std::unique_ptr<InputDevice> device;
    };
    std::vector<Entry> m_devices;
    u32 m_nextId = 1;  // DeviceId::Invalid == 0

    struct Subscriber {
        u64 token;
        Callback callback;
    };
    std::vector<Subscriber> m_subscribers;
    u64 m_nextToken = 1;
};

}  // namespace Luma::Input
