#include "Luma/Settings/PhysicsSettings.h"

#include <algorithm>

#include "Luma/Settings/SerialHelpers.h"

namespace Luma::Settings {

using namespace detail;

void Sanitize(PhysicsSettings& s) {
    const PhysicsSettings d;
    const f32 kMaxG = 1.0e4f;
    s.gravity.x = ClampFinite(s.gravity.x, -kMaxG, kMaxG, d.gravity.x);
    s.gravity.y = ClampFinite(s.gravity.y, -kMaxG, kMaxG, d.gravity.y);
    s.gravity.z = ClampFinite(s.gravity.z, -kMaxG, kMaxG, d.gravity.z);
    s.velocityIterations = std::clamp(s.velocityIterations, 1, 255);
    s.baumgarte = ClampFinite(s.baumgarte, 0.0f, 1.0f, d.baumgarte);
    s.penetrationSlop = ClampFinite(s.penetrationSlop, 0.0f, 1.0f, d.penetrationSlop);
}

SerialValue SavePhysics(const PhysicsSettings& s) {
    SerialValue out = SerialValue::MakeObject();
    out["gravity"] = WriteVec3(s.gravity);
    out["velocityIterations"] = static_cast<i64>(s.velocityIterations);
    out["baumgarte"] = static_cast<f64>(s.baumgarte);
    out["penetrationSlop"] = static_cast<f64>(s.penetrationSlop);
    out["enableSleeping"] = s.enableSleeping;
    return out;
}

PhysicsSettings LoadPhysics(const SerialValue& section) {
    PhysicsSettings s;
    s.gravity = ReadVec3(section, "gravity", s.gravity);
    s.velocityIterations = ReadInt(section, "velocityIterations", s.velocityIterations, 1, 255);
    s.baumgarte = ReadFloat(section, "baumgarte", s.baumgarte);
    s.penetrationSlop = ReadFloat(section, "penetrationSlop", s.penetrationSlop);
    s.enableSleeping = ReadBool(section, "enableSleeping", s.enableSleeping);
    Sanitize(s);
    return s;
}

}  // namespace Luma::Settings
