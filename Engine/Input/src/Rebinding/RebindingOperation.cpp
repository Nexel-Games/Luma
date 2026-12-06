#include "Luma/Input/Rebinding/RebindingOperation.h"

#include <algorithm>

#include "Luma/Input/Controls/ControlPath.h"
#include "Luma/Input/Devices/DeviceManager.h"
#include "Luma/Input/Devices/InputDevice.h"

namespace Luma::Input {

namespace {
u64 Key(DeviceId device, u32 control) {
    return (static_cast<u64>(static_cast<u32>(device)) << 32) | control;
}
// Controls whose continuous motion should never be captured by a key/button
// rebind (spec §31/§40).
bool IsPointerMotion(ControlType type) {
    return type == ControlType::Delta || type == ControlType::Scroll ||
           type == ControlType::PointerPosition;
}
}  // namespace

RebindingOperation::RebindingOperation(DeviceManager& devices, RebindOptions options)
    : m_devices(devices), m_options(std::move(options)) {}

bool RebindingOperation::DeviceAllowed(DeviceType type) const {
    if (m_options.allowedDevices.empty()) return true;
    return std::find(m_options.allowedDevices.begin(), m_options.allowedDevices.end(),
                     type) != m_options.allowedDevices.end();
}

bool RebindingOperation::ControlExcluded(const std::string& name) const {
    return std::find(m_options.excludedControls.begin(), m_options.excludedControls.end(),
                     name) != m_options.excludedControls.end();
}

void RebindingOperation::Start(InputTime now) {
    m_status = Status::Listening;
    m_startTime = now;
    m_capturedPath.clear();
    m_capturedDevice = DeviceId::Invalid;
    m_baseline.clear();

    // Snapshot controls already actuated so they are ignored until released.
    for (InputDevice* d : m_devices.ConnectedDevices()) {
        if (!DeviceAllowed(d->Type())) continue;
        for (const InputControl& c : d->Controls()) {
            const f32 actuation = d->Read(c.index).Magnitude();
            if (actuation >= m_options.analogThreshold)
                m_baseline.insert(Key(d->Id(), c.index));
        }
    }
}

void RebindingOperation::Cancel() {
    if (m_status == Status::Listening) m_status = Status::Canceled;
}

RebindingOperation::Status RebindingOperation::Update(InputTime now) {
    if (m_status != Status::Listening) return m_status;

    if (m_options.timeout > 0.0 && now - m_startTime >= m_options.timeout) {
        m_status = Status::TimedOut;
        return m_status;
    }

    for (InputDevice* d : m_devices.ConnectedDevices()) {
        if (!DeviceAllowed(d->Type())) continue;
        for (const InputControl& c : d->Controls()) {
            if (m_options.excludePointerMotion && IsPointerMotion(c.type)) continue;
            if (ControlExcluded(c.name)) {
                // An excluded control (e.g. Escape) actuating cancels listening.
                if (d->Read(c.index).Magnitude() >= m_options.analogThreshold) {
                    m_status = Status::Canceled;
                    return m_status;
                }
                continue;
            }
            const u64 key = Key(d->Id(), c.index);
            const f32 actuation = d->Read(c.index).Magnitude();
            const bool held = actuation >= m_options.analogThreshold;
            if (!held) {
                m_baseline.erase(key);  // released: eligible to capture next press
                continue;
            }
            if (m_baseline.count(key)) continue;  // was held at start: ignore

            // Newly actuated, compatible control -> capture.
            ControlPath path = ControlPath::Make(d->Type(), c.name);
            m_capturedPath = path.IsValid() ? path.ToString()
                                            : ("<" + std::string(d->LayoutName()) + ">/" + c.name);
            m_capturedDevice = d->Id();
            m_status = Status::Completed;
            return m_status;
        }
    }
    return m_status;
}

}  // namespace Luma::Input
