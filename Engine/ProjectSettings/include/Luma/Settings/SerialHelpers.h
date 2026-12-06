#pragma once

#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>

#include "Luma/Core/Types.h"
#include "Luma/Math/Math.h"
#include "Luma/Serialization/SerialValue.h"

// Small, header-only readers shared by the Luma::Settings data models. They all
// tolerate a missing key or a wrong type by returning the supplied default, so
// loading a settings section is always lossless-or-default (never throws, never
// leaves a field in an undefined state). See GraphicsSettings for the same
// pattern on the renderer side.

namespace Luma::Settings::detail {

inline f32 ClampFinite(f32 v, f32 lo, f32 hi, f32 fallback) {
    if (!std::isfinite(v)) return fallback;
    return std::clamp(v, lo, hi);
}

inline bool ReadBool(const SerialValue& s, std::string_view key, bool def) {
    const SerialValue* v = s.IsObject() ? s.Find(key) : nullptr;
    return v ? v->AsBool(def) : def;
}

inline f32 ReadFloat(const SerialValue& s, std::string_view key, f32 def) {
    const SerialValue* v = s.IsObject() ? s.Find(key) : nullptr;
    return v ? static_cast<f32>(v->AsFloat(def)) : def;
}

inline i32 ReadInt(const SerialValue& s, std::string_view key, i32 def, i32 lo, i32 hi) {
    const SerialValue* v = s.IsObject() ? s.Find(key) : nullptr;
    if (!v) return def;
    return static_cast<i32>(std::clamp<i64>(v->AsInt(def), lo, hi));
}

inline std::string ReadString(const SerialValue& s, std::string_view key, std::string def) {
    const SerialValue* v = s.IsObject() ? s.Find(key) : nullptr;
    return v ? v->AsString(std::move(def)) : std::move(def);
}

template <typename E>
E ReadEnum(const SerialValue& s, std::string_view key, E def) {
    const SerialValue* v = s.IsObject() ? s.Find(key) : nullptr;
    if (!v) return def;
    E out = def;
    return FromString(v->AsString(), out) ? out : def;  // ADL on the enum's namespace
}

inline Math::Vec3 ReadVec3(const SerialValue& s, std::string_view key, Math::Vec3 def) {
    const SerialValue* v = s.IsObject() ? s.Find(key) : nullptr;
    if (!v || !v->IsArray() || v->Size() < 3) return def;
    const auto& e = v->Elements();
    Math::Vec3 out{static_cast<f32>(e[0].AsFloat(def.x)), static_cast<f32>(e[1].AsFloat(def.y)),
                   static_cast<f32>(e[2].AsFloat(def.z))};
    if (!std::isfinite(out.x) || !std::isfinite(out.y) || !std::isfinite(out.z)) return def;
    return out;
}

inline SerialValue WriteVec3(const Math::Vec3& v) {
    SerialValue a = SerialValue::MakeArray();
    a.PushBack(static_cast<f64>(v.x));
    a.PushBack(static_cast<f64>(v.y));
    a.PushBack(static_cast<f64>(v.z));
    return a;
}

}  // namespace Luma::Settings::detail
