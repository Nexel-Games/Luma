#pragma once

#include <string>
#include <unordered_map>
#include <variant>
#include <vector>

#include "Luma/API/Types.h"
#include "Luma/Core/Types.h"
#include "Luma/Math/Math.h"
#include "Luma/Math/Quat.h"
#include "Luma/Serialization/SerialValue.h"
#include "Luma/XGraph/Core/XGraphTypes.h"

namespace Luma::XGraph {

struct RuntimeValue;
using RuntimeArray = std::vector<RuntimeValue>;
using RuntimeMap = std::vector<std::pair<RuntimeValue, RuntimeValue>>;
using RuntimeStruct = std::unordered_map<std::string, RuntimeValue>;

// Strongly-typed runtime value passed across XGraph pins during execution.
// Reuses Luma::Math and Luma::API handle types rather than inventing duplicates.
struct RuntimeValue {
    using Storage = std::variant<
        std::monostate,
        bool,
        i64,
        f64,
        std::string,
        Math::Vec2,
        Math::Vec3,
        Math::Vec4,
        Math::Quat,
        Math::Mat4,
        API::ColorValue,
        API::TransformValue,
        API::EntityHandle,
        API::ComponentHandle,
        API::SceneHandle,
        AssetId,
        RuntimeArray,
        RuntimeMap,
        RuntimeStruct>;

    std::string typeId = "Void";
    Storage data;

    RuntimeValue() = default;
    explicit RuntimeValue(bool v) : typeId("Bool"), data(v) {}
    explicit RuntimeValue(i32 v) : typeId("Int32"), data(static_cast<i64>(v)) {}
    explicit RuntimeValue(i64 v) : typeId("Int64"), data(v) {}
    explicit RuntimeValue(f32 v) : typeId("Float"), data(static_cast<f64>(v)) {}
    explicit RuntimeValue(f64 v) : typeId("Double"), data(v) {}
    explicit RuntimeValue(std::string v, std::string t = "String")
        : typeId(std::move(t)), data(std::move(v)) {}
    explicit RuntimeValue(const char* v) : typeId("String"), data(std::string(v ? v : "")) {}
    explicit RuntimeValue(Math::Vec2 v) : typeId("Vector2"), data(v) {}
    explicit RuntimeValue(Math::Vec3 v) : typeId("Vector3"), data(v) {}
    explicit RuntimeValue(Math::Vec4 v) : typeId("Vector4"), data(v) {}
    explicit RuntimeValue(Math::Quat v) : typeId("Quat"), data(v) {}
    explicit RuntimeValue(const Math::Mat4& v) : typeId("Mat4"), data(v) {}
    explicit RuntimeValue(API::ColorValue v) : typeId("LinearColor"), data(v) {}
    explicit RuntimeValue(API::TransformValue v) : typeId("Transform"), data(v) {}
    explicit RuntimeValue(API::EntityHandle v) : typeId("ActorRef"), data(v) {}
    explicit RuntimeValue(API::ComponentHandle v) : typeId("ComponentRef"), data(v) {}
    explicit RuntimeValue(API::SceneHandle v) : typeId("WorldRef"), data(v) {}
    explicit RuntimeValue(AssetId v) : typeId("AssetRef"), data(v) {}
    explicit RuntimeValue(RuntimeArray v, std::string t = "Array")
        : typeId(std::move(t)), data(std::move(v)) {}
    explicit RuntimeValue(RuntimeMap v, std::string t = "Map")
        : typeId(std::move(t)), data(std::move(v)) {}
    explicit RuntimeValue(RuntimeStruct v, std::string t = "Struct")
        : typeId(std::move(t)), data(std::move(v)) {}

    bool IsVoid() const noexcept { return std::holds_alternative<std::monostate>(data); }

    bool AsBool(bool fallback = false) const noexcept;
    i64 AsInt(i64 fallback = 0) const noexcept;
    f64 AsFloat(f64 fallback = 0.0) const noexcept;
    std::string AsString(const std::string& fallback = {}) const;
    Math::Vec2 AsVec2(Math::Vec2 fallback = {}) const noexcept;
    Math::Vec3 AsVec3(Math::Vec3 fallback = {}) const noexcept;
    Math::Vec4 AsVec4(Math::Vec4 fallback = {}) const noexcept;
    Math::Quat AsQuat(Math::Quat fallback = {}) const noexcept;
    API::TransformValue AsTransform() const noexcept;
    API::ColorValue AsColor() const noexcept;
    API::EntityHandle AsEntity() const noexcept;
    API::ComponentHandle AsComponent() const noexcept;
    API::SceneHandle AsScene() const noexcept;
    AssetId AsAsset() const noexcept;

    API::ApiValue ToApiValue() const;
    static RuntimeValue FromApiValue(const API::ApiValue& v);
    static RuntimeValue FromSerialValue(const SerialValue& v, std::string_view typeId);
    SerialValue ToSerialValue() const;

    bool Equals(const RuntimeValue& other) const;
};

}  // namespace Luma::XGraph
