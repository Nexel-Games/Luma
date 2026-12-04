#pragma once

#include "Luma/Input/Core/InputTypes.h"

// Monotonic input clock. Interactions and event timestamps are evaluated in
// wall-clock seconds (spec §18, §27), independent of frame rate. The process
// clock is a steady_clock zeroed at first use; a manual clock is also provided
// so tests can drive time deterministically.

namespace Luma::Input {

// Seconds since the first call, from a steady (monotonic) source.
InputTime ProcessInputTime() noexcept;

// Deterministic clock for tests and manual-update scenarios.
class ManualClock {
public:
    InputTime Now() const noexcept { return m_now; }
    void Advance(InputTime seconds) noexcept { m_now += seconds; }
    void SetNow(InputTime seconds) noexcept { m_now = seconds; }

private:
    InputTime m_now = 0.0;
};

}  // namespace Luma::Input
