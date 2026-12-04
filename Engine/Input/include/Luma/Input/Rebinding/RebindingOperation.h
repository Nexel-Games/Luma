#pragma once

#include <string>
#include <unordered_set>
#include <vector>

#include "Luma/Input/Core/InputTypes.h"

namespace Luma::Input {

class DeviceManager;

// Interactive runtime rebinding (spec §31). Listens across connected devices
// for the next compatible control the user actuates, so a settings screen can
// capture a new binding by press. It excludes pointer motion by default (so
// rebinding a key never captures mouse movement — spec §31/§40) and ignores any
// control already held when listening began (so the mouse click that started
// the operation is not captured — spec §40).

struct RebindOptions {
    std::vector<DeviceType> allowedDevices;   // empty = any device
    bool excludePointerMotion = true;         // ignore delta/scroll/position
    f32 analogThreshold = 0.5f;               // min actuation to accept analog
    InputTime timeout = 0.0;                  // 0 = no timeout
    std::vector<std::string> excludedControls;  // e.g. {"escape"} to cancel
};

class RebindingOperation {
public:
    enum class Status { Idle, Listening, Completed, Canceled, TimedOut };

    RebindingOperation(DeviceManager& devices, RebindOptions options);

    void Start(InputTime now);
    void Cancel();
    // Scans devices for a newly actuated, compatible control. Call each update.
    Status Update(InputTime now);

    Status State() const noexcept { return m_status; }
    const std::string& CapturedPath() const noexcept { return m_capturedPath; }
    DeviceId CapturedDevice() const noexcept { return m_capturedDevice; }

private:
    bool DeviceAllowed(DeviceType type) const;
    bool ControlExcluded(const std::string& name) const;

    DeviceManager& m_devices;
    RebindOptions m_options;
    Status m_status = Status::Idle;
    InputTime m_startTime = 0.0;
    std::string m_capturedPath;
    DeviceId m_capturedDevice = DeviceId::Invalid;
    // (device,control) pairs already actuated when listening began — ignored
    // until they release, so a held control cannot be captured immediately.
    std::unordered_set<u64> m_baseline;
};

}  // namespace Luma::Input
