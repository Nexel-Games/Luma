#include "Luma/XGraph/Runtime/RuntimeValues.h"

#include <sstream>

namespace Luma::XGraph {

bool RuntimeValue::AsBool(bool fallback) const noexcept {
    if (auto* v = std::get_if<bool>(&data)) return *v;
    if (auto* v = std::get_if<i64>(&data)) return *v != 0;
    if (auto* v = std::get_if<f64>(&data)) return *v != 0.0;
    if (auto* v = std::get_if<std::string>(&data)) return *v == "true" || *v == "1";
    return fallback;
}

i64 RuntimeValue::AsInt(i64 fallback) const noexcept {
    if (auto* v = std::get_if<i64>(&data)) return *v;
    if (auto* v = std::get_if<f64>(&data)) return static_cast<i64>(*v);
    if (auto* v = std::get_if<bool>(&data)) return *v ? 1 : 0;
    if (auto* v = std::get_if<std::string>(&data)) {
        try { return std::stoll(*v); } catch (...) { return fallback; }
    }
    return fallback;
}

f64 RuntimeValue::AsFloat(f64 fallback) const noexcept {
    if (auto* v = std::get_if<f64>(&data)) return *v;
    if (auto* v = std::get_if<i64>(&data)) return static_cast<f64>(*v);
    if (auto* v = std::get_if<bool>(&data)) return *v ? 1.0 : 0.0;
    if (auto* v = std::get_if<std::string>(&data)) {
        try { return std::stod(*v); } catch (...) { return fallback; }
    }
    return fallback;
}

std::string RuntimeValue::AsString(const std::string& fallback) const {
    if (auto* v = std::get_if<std::string>(&data)) return *v;
    if (auto* v = std::get_if<bool>(&data)) return *v ? "true" : "false";
    if (auto* v = std::get_if<i64>(&data)) return std::to_string(*v);
    if (auto* v = std::get_if<f64>(&data)) {
        std::ostringstream oss;
        oss << *v;
        return oss.str();
    }
    if (auto* v = std::get_if<Math::Vec2>(&data)) {
        std::ostringstream oss;
        oss << "(" << v->x << ", " << v->y << ")";
        return oss.str();
    }
    if (auto* v = std::get_if<Math::Vec3>(&data)) {
        std::ostringstream oss;
        oss << "(" << v->x << ", " << v->y << ", " << v->z << ")";
        return oss.str();
    }
    if (auto* v = std::get_if<Math::Vec4>(&data)) {
        std::ostringstream oss;
        oss << "(" << v->x << ", " << v->y << ", " << v->z << ", " << v->w << ")";
        return oss.str();
    }
    if (auto* v = std::get_if<API::EntityHandle>(&data)) {
        return "Entity(" + std::to_string(v->scene) + ":" + std::to_string(v->entity) + ")";
    }
    return fallback;
}

Math::Vec2 RuntimeValue::AsVec2(Math::Vec2 fallback) const noexcept {
    if (auto* v = std::get_if<Math::Vec2>(&data)) return *v;
    if (auto* v = std::get_if<Math::Vec3>(&data)) return {v->x, v->y};
    return fallback;
}

Math::Vec3 RuntimeValue::AsVec3(Math::Vec3 fallback) const noexcept {
    if (auto* v = std::get_if<Math::Vec3>(&data)) return *v;
    if (auto* v = std::get_if<Math::Vec2>(&data)) return {v->x, v->y, 0.0f};
    if (auto* v = std::get_if<Math::Vec4>(&data)) return {v->x, v->y, v->z};
    return fallback;
}

Math::Vec4 RuntimeValue::AsVec4(Math::Vec4 fallback) const noexcept {
    if (auto* v = std::get_if<Math::Vec4>(&data)) return *v;
    if (auto* v = std::get_if<Math::Vec3>(&data)) return {v->x, v->y, v->z, 0.0f};
    return fallback;
}

Math::Quat RuntimeValue::AsQuat(Math::Quat fallback) const noexcept {
    if (auto* v = std::get_if<Math::Quat>(&data)) return *v;
    return fallback;
}

API::TransformValue RuntimeValue::AsTransform() const noexcept {
    if (auto* v = std::get_if<API::TransformValue>(&data)) return *v;
    return {};
}

API::ColorValue RuntimeValue::AsColor() const noexcept {
    if (auto* v = std::get_if<API::ColorValue>(&data)) return *v;
    if (auto* v = std::get_if<Math::Vec4>(&data)) return {v->x, v->y, v->z, v->w};
    return {};
}

API::EntityHandle RuntimeValue::AsEntity() const noexcept {
    if (auto* v = std::get_if<API::EntityHandle>(&data)) return *v;
    return {};
}

API::ComponentHandle RuntimeValue::AsComponent() const noexcept {
    if (auto* v = std::get_if<API::ComponentHandle>(&data)) return *v;
    return {};
}

API::SceneHandle RuntimeValue::AsScene() const noexcept {
    if (auto* v = std::get_if<API::SceneHandle>(&data)) return *v;
    return {};
}

AssetId RuntimeValue::AsAsset() const noexcept {
    if (auto* v = std::get_if<AssetId>(&data)) return *v;
    return {};
}

API::ApiValue RuntimeValue::ToApiValue() const {
    if (auto* v = std::get_if<bool>(&data)) return API::ApiValue(*v);
    if (auto* v = std::get_if<i64>(&data)) return API::ApiValue(*v);
    if (auto* v = std::get_if<f64>(&data)) return API::ApiValue(*v);
    if (auto* v = std::get_if<std::string>(&data)) return API::ApiValue(*v);
    if (auto* v = std::get_if<Math::Vec2>(&data)) return API::ApiValue(*v);
    if (auto* v = std::get_if<Math::Vec3>(&data)) return API::ApiValue(*v);
    if (auto* v = std::get_if<Math::Vec4>(&data)) return API::ApiValue(*v);
    if (auto* v = std::get_if<Math::Mat4>(&data)) return API::ApiValue(*v);
    if (auto* v = std::get_if<API::ColorValue>(&data)) return API::ApiValue(*v);
    if (auto* v = std::get_if<API::TransformValue>(&data)) return API::ApiValue(*v);
    if (auto* v = std::get_if<API::EntityHandle>(&data)) return API::ApiValue(*v);
    if (auto* v = std::get_if<API::ComponentHandle>(&data)) return API::ApiValue(*v);
    if (auto* v = std::get_if<API::SceneHandle>(&data)) return API::ApiValue(*v);
    if (auto* v = std::get_if<AssetId>(&data)) return API::ApiValue(*v);
    if (auto* v = std::get_if<RuntimeArray>(&data)) {
        API::ApiArray arr;
        arr.reserve(v->size());
        for (const auto& item : *v) arr.push_back(item.ToApiValue());
        return API::ApiValue(std::move(arr));
    }
    return {};
}

RuntimeValue RuntimeValue::FromApiValue(const API::ApiValue& v) {
    using T = API::ApiType;
    switch (v.Type()) {
        case T::Void:      return {};
        case T::Bool:      return RuntimeValue(v.Get<bool>());
        case T::Int:       return RuntimeValue(v.Get<i64>());
        case T::Float:     return RuntimeValue(v.Get<f64>());
        case T::String:    return RuntimeValue(v.Get<std::string>());
        case T::Vec2:      return RuntimeValue(v.Get<Math::Vec2>());
        case T::Vec3:      return RuntimeValue(v.Get<Math::Vec3>());
        case T::Vec4:      return RuntimeValue(v.Get<Math::Vec4>());
        case T::Mat4:      return RuntimeValue(v.Get<Math::Mat4>());
        case T::Color:     return RuntimeValue(v.Get<API::ColorValue>());
        case T::Transform: return RuntimeValue(v.Get<API::TransformValue>());
        case T::Entity:    return RuntimeValue(v.Get<API::EntityHandle>());
        case T::Component: return RuntimeValue(v.Get<API::ComponentHandle>());
        case T::Scene:     return RuntimeValue(v.Get<API::SceneHandle>());
        case T::Asset:     return RuntimeValue(v.Get<AssetId>());
        case T::Array: {
            RuntimeArray out;
            for (const auto& item : v.Get<API::ApiArray>()) {
                out.push_back(FromApiValue(item));
            }
            return RuntimeValue(std::move(out));
        }
    }
    return {};
}

RuntimeValue RuntimeValue::FromSerialValue(const SerialValue& v, std::string_view typeId) {
    if (v.IsNull()) {
        if (typeId == "Bool") return RuntimeValue(false);
        if (typeId == "Int32" || typeId == "Int64" || typeId == "Byte") return RuntimeValue(i64{0});
        if (typeId == "Float" || typeId == "Double" || typeId == "Seconds" ||
            typeId == "Degrees" || typeId == "Radians") return RuntimeValue(0.0);
        if (typeId == "Vector2") return RuntimeValue(Math::Vec2{0, 0});
        if (typeId == "Vector3") return RuntimeValue(Math::Vec3{0, 0, 0});
        if (typeId == "Vector4") return RuntimeValue(Math::Vec4{0, 0, 0, 0});
        if (typeId == "Quat") return RuntimeValue(Math::Quat{0, 0, 0, 1});
        if (typeId == "Transform") return RuntimeValue(API::TransformValue{});
        if (typeId == "String" || typeId == "Name" || typeId == "Text") return RuntimeValue(std::string{}, std::string(typeId));
        return {};
    }
    if (v.IsBool()) return RuntimeValue(v.AsBool());
    if (v.IsInt()) return RuntimeValue(v.AsInt());
    if (v.IsFloat()) return RuntimeValue(v.AsFloat());
    if (v.IsString()) {
        if (typeId == "Bool") return RuntimeValue(v.AsString() == "true" || v.AsString() == "1");
        if (typeId == "Int32" || typeId == "Int64") {
            try { return RuntimeValue(static_cast<i64>(std::stoll(v.AsString()))); } catch (...) {}
        }
        if (typeId == "Float" || typeId == "Double" || typeId == "Seconds" ||
            typeId == "Degrees" || typeId == "Radians") {
            try { return RuntimeValue(std::stod(v.AsString())); } catch (...) {}
        }
        return RuntimeValue(v.AsString(), std::string(typeId.empty() ? "String" : typeId));
    }
    if (v.IsArray()) {
        // Vectors serialize as numeric arrays ([x, y, z], SerialTraits<Vec3>).
        // Only an exact arity for the pin type converts; anything else stays
        // empty so the node sees its fallback rather than a coerced value.
        const usize n = v.Size();
        if (n < 2 || n > 4) return {};
        f32 c[4]{};
        for (usize i = 0; i < n; ++i) {
            const SerialValue& e = v.At(i);
            if (e.IsFloat()) c[i] = static_cast<f32>(e.AsFloat());
            else if (e.IsInt()) c[i] = static_cast<f32>(e.AsInt());
            else return {};
        }
        if (typeId == "Vector2" && n == 2) return RuntimeValue(Math::Vec2{c[0], c[1]});
        if (typeId == "Vector3" && n == 3) return RuntimeValue(Math::Vec3{c[0], c[1], c[2]});
        if (typeId == "Vector4" && n == 4) return RuntimeValue(Math::Vec4{c[0], c[1], c[2], c[3]});
        if (typeId == "Quat" && n == 4) {
            Math::Quat q;
            q.x = c[0];
            q.y = c[1];
            q.z = c[2];
            q.w = c[3];
            return RuntimeValue(q);
        }
    }
    return {};
}

SerialValue RuntimeValue::ToSerialValue() const {
    if (auto* v = std::get_if<bool>(&data)) return SerialValue(*v);
    if (auto* v = std::get_if<i64>(&data)) return SerialValue(*v);
    if (auto* v = std::get_if<f64>(&data)) return SerialValue(*v);
    if (auto* v = std::get_if<std::string>(&data)) return SerialValue(*v);
    return SerialValue(AsString());
}

bool RuntimeValue::Equals(const RuntimeValue& other) const {
    if (data.index() == other.data.index()) {
        if (auto* a = std::get_if<bool>(&data)) return *a == std::get<bool>(other.data);
        if (auto* a = std::get_if<i64>(&data)) return *a == std::get<i64>(other.data);
        if (auto* a = std::get_if<f64>(&data)) return *a == std::get<f64>(other.data);
        if (auto* a = std::get_if<std::string>(&data)) return *a == std::get<std::string>(other.data);
        if (auto* a = std::get_if<API::EntityHandle>(&data)) return *a == std::get<API::EntityHandle>(other.data);
    }
    return AsString() == other.AsString();
}

}  // namespace Luma::XGraph
