#pragma once

#include "Luma/Input/Core/InputTypes.h"
#include "Luma/Input/Core/InputValue.h"

// A single timestamped input event (spec §28). Events are normalized device
// transitions produced by the platform bridge and consumed by the runtime
// update. They carry enough identity (device, control, value, sequence) to
// reconstruct what changed without re-polling the device.

namespace Luma::Input {

enum class InputEventType : u8 {
    ButtonPressed = 0,
    ButtonReleased,
    AxisChanged,       // scalar / stick / trigger value changed
    PointerMoved,      // absolute pointer position
    PointerDelta,      // relative pointer movement
    Scroll,
    DeviceConnected,
    DeviceDisconnected,
    FocusGained,
    FocusLost,
    Count
};

const char* ToString(InputEventType type) noexcept;

struct InputEvent {
    InputEventType type = InputEventType::Count;
    DeviceId device = DeviceId::Invalid;
    u32 control = 0;        // control index within the device (0 if N/A)
    InputValue value{};     // new value for control/axis/pointer events
    InputTime timestamp = 0.0;
    u64 sequence = 0;       // monotonic within a queue; orders same-timestamp events
};

}  // namespace Luma::Input
