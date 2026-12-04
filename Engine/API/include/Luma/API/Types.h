#pragma once

#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "Luma/API/Handles.h"
#include "Luma/Core/Types.h"
#include "Luma/Math/Math.h"

// The API value type system. Every value that crosses the API boundary (as a
// parameter, a return, or an event payload) is an ApiValue tagged with an
// ApiType. The set is deliberately small and binding-safe: every kind can be
// represented by Lua and XGraph without exposing native memory. Math and asset
// types reuse the engine's own definitions rather than competing ones.

namespace Luma::API {

enum class ApiType : u8 {
    Void = 0,
    Bool,
    Int,      // 64-bit signed; also carries unsigned/enum/flag values
    Float,    // 64-bit
    String,
    Vec2,
    Vec3,
    Vec4,
    Mat4,
    Color,
    Transform,
    Entity,
    Component,
    Scene,
    Asset,
    Array,
};

const char* ToString(ApiType type) noexcept;

// A linear RGBA color (0..1). Distinct from a bare Vec4 so bindings and the
// Inspector can treat it as a color.
struct ColorValue {
    f32 r = 0.0f, g = 0.0f, b = 0.0f, a = 1.0f;
    bool operator==(const ColorValue& o) const {
        return r == o.r && g == o.g && b == o.b && a == o.a;
    }
};

// A full transform in the engine's authored representation: position, Euler
// rotation in degrees (matching TransformComponent), and scale. Rotation is
// Euler because that is the engine's authoritative rotation model.
struct TransformValue {
    Math::Vec3 position{0.0f, 0.0f, 0.0f};
    Math::Vec3 eulerDegrees{0.0f, 0.0f, 0.0f};
    Math::Vec3 scale{1.0f, 1.0f, 1.0f};

    Math::Mat4 Matrix() const;
};

class ApiValue;
using ApiArray = std::vector<ApiValue>;

class ApiValue {
public:
    using Storage = std::variant<std::monostate, bool, i64, f64, std::string, Math::Vec2,
                                 Math::Vec3, Math::Vec4, Math::Mat4, ColorValue, TransformValue,
                                 EntityHandle, ComponentHandle, SceneHandle, AssetId, ApiArray>;

    ApiValue() = default;  // Void
    ApiValue(bool v) : m_data(v) {}                                   // NOLINT
    ApiValue(i32 v) : m_data(static_cast<i64>(v)) {}                  // NOLINT
    ApiValue(i64 v) : m_data(v) {}                                    // NOLINT
    ApiValue(u32 v) : m_data(static_cast<i64>(v)) {}                  // NOLINT
    ApiValue(u64 v) : m_data(static_cast<i64>(v)) {}                  // NOLINT
    ApiValue(f32 v) : m_data(static_cast<f64>(v)) {}                  // NOLINT
    ApiValue(f64 v) : m_data(v) {}                                    // NOLINT
    ApiValue(const char* v) : m_data(std::string(v)) {}              // NOLINT
    ApiValue(std::string v) : m_data(std::move(v)) {}               // NOLINT
    ApiValue(Math::Vec2 v) : m_data(v) {}                            // NOLINT
    ApiValue(Math::Vec3 v) : m_data(v) {}                            // NOLINT
    ApiValue(Math::Vec4 v) : m_data(v) {}                            // NOLINT
    ApiValue(const Math::Mat4& v) : m_data(v) {}                     // NOLINT
    ApiValue(ColorValue v) : m_data(v) {}                           // NOLINT
    ApiValue(TransformValue v) : m_data(v) {}                       // NOLINT
    ApiValue(EntityHandle v) : m_data(v) {}                         // NOLINT
    ApiValue(ComponentHandle v) : m_data(v) {}                     // NOLINT
    ApiValue(SceneHandle v) : m_data(v) {}                         // NOLINT
    ApiValue(AssetId v) : m_data(v) {}                             // NOLINT
    ApiValue(AssetHandle v) : m_data(v.id) {}                      // NOLINT
    ApiValue(ApiArray v) : m_data(std::move(v)) {}                 // NOLINT

    ApiType Type() const noexcept;
    bool IsVoid() const noexcept { return Type() == ApiType::Void; }

    // Typed accessors. Has<T> reports whether the stored alternative matches;
    // Get<T> reads it (the caller must have checked, or use the As* helpers).
    template <typename T>
    bool Has() const noexcept {
        return std::holds_alternative<T>(m_data);
    }
    template <typename T>
    const T& Get() const {
        return std::get<T>(m_data);
    }

    // Convenience readers with light numeric coercion (Int<->Float) and a
    // fallback for the mismatched case.
    bool AsBool(bool fallback = false) const;
    i64 AsInt(i64 fallback = 0) const;
    f64 AsFloat(f64 fallback = 0.0) const;
    std::string AsString(const std::string& fallback = {}) const;
    Math::Vec3 AsVec3(Math::Vec3 fallback = {}) const;
    EntityHandle AsEntity() const;
    AssetId AsAsset() const;
    const ApiArray& AsArray() const;  // empty static array when not an array

    const Storage& Raw() const noexcept { return m_data; }

    // Deep value equality (component-wise for math/handle types).
    bool operator==(const ApiValue& o) const;
    bool operator!=(const ApiValue& o) const { return !(*this == o); }

private:
    Storage m_data{};
};

}  // namespace Luma::API
