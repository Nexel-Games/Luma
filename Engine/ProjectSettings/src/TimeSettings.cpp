#include "Luma/Settings/TimeSettings.h"

#include "Luma/Settings/SerialHelpers.h"

namespace Luma::Settings {

using namespace detail;

void Sanitize(TimeSettings& s) {
    const TimeSettings d;
    s.timeScale = ClampFinite(s.timeScale, 0.0f, 100.0f, d.timeScale);
    s.maximumDeltaTime = ClampFinite(s.maximumDeltaTime, 0.01f, 10.0f, d.maximumDeltaTime);
}

SerialValue SaveTime(const TimeSettings& s) {
    SerialValue out = SerialValue::MakeObject();
    out["timeScale"] = static_cast<f64>(s.timeScale);
    out["maximumDeltaTime"] = static_cast<f64>(s.maximumDeltaTime);
    out["pauseWhenUnfocused"] = s.pauseWhenUnfocused;
    return out;
}

TimeSettings LoadTime(const SerialValue& section) {
    TimeSettings s;
    s.timeScale = ReadFloat(section, "timeScale", s.timeScale);
    s.maximumDeltaTime = ReadFloat(section, "maximumDeltaTime", s.maximumDeltaTime);
    s.pauseWhenUnfocused = ReadBool(section, "pauseWhenUnfocused", s.pauseWhenUnfocused);
    Sanitize(s);
    return s;
}

}  // namespace Luma::Settings
