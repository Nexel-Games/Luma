#include "Luma/Input/Core/InputClock.h"

#include <chrono>

namespace Luma::Input {

InputTime ProcessInputTime() noexcept {
    using Clock = std::chrono::steady_clock;
    static const Clock::time_point start = Clock::now();
    const auto delta = Clock::now() - start;
    return std::chrono::duration<InputTime>(delta).count();
}

}  // namespace Luma::Input
