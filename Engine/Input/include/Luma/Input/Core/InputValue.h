#pragma once

#include "Luma/Core/Types.h"
#include "Luma/Input/Core/InputTypes.h"
#include "Luma/Math/Math.h"

// A single input value carried through the whole pipeline — device control
// state, processor input/output, and action value. Deliberately a small POD
// (type tag + 3 floats) so it can be copied freely with no allocation in the
// per-frame update path (spec §59). Analog precision is preserved; nothing is
// collapsed to bool (spec §7: "Do not treat all controls as Boolean values.").

namespace Luma::Input {

enum class InputValueType : u8 {
    None = 0,
    Bool,
    Float,
    Vector2,
    Vector3,
    Count
};

const char* ToString(InputValueType type) noexcept;

// Natural value type produced by a control type (spec §7 value ranges).
InputValueType NaturalValueType(ControlType control) noexcept;

// Number of float components a value type occupies (0 for None, 1 for
// Bool/Float, 2 for Vector2, 3 for Vector3).
u32 ComponentCount(InputValueType type) noexcept;

class InputValue {
public:
    InputValue() = default;

    static InputValue Bool(bool v) {
        return InputValue(InputValueType::Bool, v ? 1.0f : 0.0f, 0.0f, 0.0f);
    }
    static InputValue Float(f32 v) {
        return InputValue(InputValueType::Float, v, 0.0f, 0.0f);
    }
    static InputValue Vec2(Math::Vec2 v) {
        return InputValue(InputValueType::Vector2, v.x, v.y, 0.0f);
    }
    static InputValue Vec3(Math::Vec3 v) {
        return InputValue(InputValueType::Vector3, v.x, v.y, v.z);
    }

    InputValueType Type() const noexcept { return m_type; }
    bool IsNone() const noexcept { return m_type == InputValueType::None; }

    // Typed reads with defined cross-type behavior (spec §14: explicit,
    // documented conversions only — never silent reinterpretation):
    //  - ReadBool:   true when the value's magnitude exceeds `pressPoint`.
    //  - ReadFloat:  scalar for Bool/Float; magnitude for vectors.
    //  - ReadVector2/3: components, zero-extended / truncated as needed.
    bool ReadBool(f32 pressPoint = 0.5f) const noexcept;
    f32 ReadFloat() const noexcept;
    Math::Vec2 ReadVector2() const noexcept { return {m_x, m_y}; }
    Math::Vec3 ReadVector3() const noexcept { return {m_x, m_y, m_z}; }

    // Raw component access (no conversion) — used by processors that operate
    // component-wise regardless of declared type.
    f32 X() const noexcept { return m_x; }
    f32 Y() const noexcept { return m_y; }
    f32 Z() const noexcept { return m_z; }

    // Euclidean magnitude across the active components.
    f32 Magnitude() const noexcept;
    // True when every active component is zero (an "actuated" test for the
    // pipeline: a released button, a centered stick).
    bool IsZero() const noexcept;

    // Reinterprets the components under a new type tag without touching the
    // stored floats (used when a processor changes the declared shape).
    InputValue As(InputValueType type) const noexcept {
        return InputValue(type, m_x, m_y, m_z);
    }

    bool operator==(const InputValue& o) const noexcept {
        return m_type == o.m_type && m_x == o.m_x && m_y == o.m_y && m_z == o.m_z;
    }
    bool operator!=(const InputValue& o) const noexcept { return !(*this == o); }

private:
    InputValue(InputValueType t, f32 x, f32 y, f32 z)
        : m_type(t), m_x(x), m_y(y), m_z(z) {}

    InputValueType m_type = InputValueType::None;
    f32 m_x = 0.0f;
    f32 m_y = 0.0f;
    f32 m_z = 0.0f;
};

}  // namespace Luma::Input
