#pragma once

#include "Luma/Input/Devices/InputDevice.h"
#include "Luma/Input/Devices/KeyCodes.h"
#include "Luma/Math/Math.h"

// Mouse device. Buttons are Button controls; position is an absolute pointer
// coordinate; delta and scroll are per-update accumulators that reset at the
// start of each input frame so a value read in a frame reflects exactly that
// frame's movement (spec §7, §27 — mouse delta must not be reapplied across
// substeps).

namespace Luma::Input {

class MouseDevice final : public InputDevice {
public:
    MouseDevice();

    bool SetButton(MouseButton button, bool pressed, InputTime time);
    void SetPosition(Math::Vec2 position, InputTime time);
    void AddDelta(Math::Vec2 delta, InputTime time);
    void AddScroll(Math::Vec2 scroll, InputTime time);

    u32 PositionControl() const noexcept { return m_position; }
    u32 DeltaControl() const noexcept { return m_delta; }
    u32 ScrollControl() const noexcept { return m_scroll; }

    // Zeroes the per-update delta/scroll accumulators after the base state swap.
    void BeginFrame() noexcept override;

private:
    i32 ControlForButton(MouseButton button) const noexcept;

    u32 m_left = 0, m_right = 0, m_middle = 0, m_button4 = 0, m_button5 = 0;
    u32 m_position = 0, m_delta = 0, m_scroll = 0;
};

}  // namespace Luma::Input
