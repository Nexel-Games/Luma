#pragma once

#include <string>
#include <vector>

#include "Luma/Input/Core/InputTypes.h"
#include "Luma/Input/Core/InputValue.h"
#include "Luma/Input/Devices/InputControl.h"

// Unified input device abstraction (spec §5). A device owns an immutable layout
// (its list of controls) plus parallel current/previous value state and
// per-control change timestamps. Concrete devices (Keyboard, Mouse, Gamepad,
// Virtual) populate the layout in their constructor via AddControl; the base
// owns all state storage and the read/write API so the update pipeline treats
// every device uniformly.
//
// Physical device identity (id, type, name, connection) is kept separate from
// logical gameplay actions (spec §5) — this class knows nothing about actions.

namespace Luma::Input {

struct DeviceCapabilities {
    bool hasHaptics = false;   // rumble / force feedback output (spec §46)
    bool isPointer = false;    // produces pointer position + delta
    u32 outputMotors = 0;      // number of addressable vibration motors
};

class InputDevice {
public:
    InputDevice(DeviceType type, std::string displayName);
    virtual ~InputDevice() = default;

    InputDevice(const InputDevice&) = delete;
    InputDevice& operator=(const InputDevice&) = delete;

    // --- Identity ----------------------------------------------------------
    DeviceId Id() const noexcept { return m_id; }
    DeviceType Type() const noexcept { return m_type; }
    const std::string& DisplayName() const noexcept { return m_displayName; }
    const char* LayoutName() const noexcept { return DeviceLayoutName(m_type); }
    const DeviceCapabilities& Capabilities() const noexcept { return m_caps; }

    // Assigned once by the DeviceManager on registration; not reused in a
    // session. DeviceId::Invalid until registered.
    void AssignId(DeviceId id) noexcept { m_id = id; }

    bool IsConnected() const noexcept { return m_connected; }
    void SetConnected(bool connected) noexcept { m_connected = connected; }

    // --- Controls ----------------------------------------------------------
    const std::vector<InputControl>& Controls() const noexcept { return m_controls; }
    usize ControlCount() const noexcept { return m_controls.size(); }

    // Linear lookup by path token; returns -1 when absent. Resolution-time
    // cost only — runtime binding resolution caches the resulting index so no
    // per-frame string lookup occurs (spec §59).
    i32 FindControl(std::string_view name) const noexcept;
    const InputControl* ControlAt(u32 index) const noexcept;

    // --- State -------------------------------------------------------------
    // Current/previous value of a control; InputValue::None past the end.
    InputValue Read(u32 index) const noexcept;
    InputValue ReadPrevious(u32 index) const noexcept;
    InputTime LastChangeTime(u32 index) const noexcept;

    // Writes a control's current value (used by the platform bridge and by
    // synthetic devices). Records the timestamp when the value actually
    // changes. Out-of-range indices are ignored.
    void Write(u32 index, InputValue value, InputTime time) noexcept;
    bool Write(std::string_view name, InputValue value, InputTime time) noexcept;

    // Rolls current state into previous for every control — called once per
    // input update, before new events are applied, so "pressed/released this
    // update" queries have a stable edge reference (spec §30). Virtual so
    // devices with per-update accumulators (mouse delta/scroll) can reset them.
    virtual void BeginFrame() noexcept;

    // Forces every control to its zero/rest value (used on disconnect and focus
    // loss to prevent stuck inputs — spec §6, §47). Marks the change time.
    void ResetState(InputTime time) noexcept;

protected:
    // Registers a control in layout order; returns its index. Called by
    // subclasses during construction.
    u32 AddControl(std::string name, std::string displayName, ControlType type,
                   std::string category = {});
    void SetCapabilities(const DeviceCapabilities& caps) noexcept { m_caps = caps; }

private:
    DeviceId m_id = DeviceId::Invalid;
    DeviceType m_type;
    std::string m_displayName;
    bool m_connected = true;
    DeviceCapabilities m_caps{};

    std::vector<InputControl> m_controls;
    std::vector<InputValue> m_current;
    std::vector<InputValue> m_previous;
    std::vector<InputTime> m_changeTime;
};

}  // namespace Luma::Input
