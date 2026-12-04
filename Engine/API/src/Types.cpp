#include "Luma/API/Types.h"

#include <cstring>

#include "Luma/API/Context.h"
#include "Luma/API/Result.h"

namespace Luma::API {

const char* ToString(Status status) noexcept {
    switch (status) {
        case Status::Ok: return "Ok";
        case Status::InvalidEntity: return "InvalidEntity";
        case Status::InvalidComponent: return "InvalidComponent";
        case Status::InvalidAsset: return "InvalidAsset";
        case Status::InvalidParameter: return "InvalidParameter";
        case Status::InvalidContext: return "InvalidContext";
        case Status::InvalidOperation: return "InvalidOperation";
        case Status::UnsupportedOperation: return "UnsupportedOperation";
        case Status::MissingDependency: return "MissingDependency";
        case Status::ResourceUnavailable: return "ResourceUnavailable";
        case Status::PermissionDenied: return "PermissionDenied";
        case Status::WrongThread: return "WrongThread";
        case Status::ExecutionFailure: return "ExecutionFailure";
        case Status::NotFound: return "NotFound";
        case Status::AlreadyExists: return "AlreadyExists";
    }
    return "Unknown";
}

const char* ToString(ApiType type) noexcept {
    switch (type) {
        case ApiType::Void: return "Void";
        case ApiType::Bool: return "Bool";
        case ApiType::Int: return "Int";
        case ApiType::Float: return "Float";
        case ApiType::String: return "String";
        case ApiType::Vec2: return "Vec2";
        case ApiType::Vec3: return "Vec3";
        case ApiType::Vec4: return "Vec4";
        case ApiType::Mat4: return "Mat4";
        case ApiType::Color: return "Color";
        case ApiType::Transform: return "Transform";
        case ApiType::Entity: return "Entity";
        case ApiType::Component: return "Component";
        case ApiType::Scene: return "Scene";
        case ApiType::Asset: return "Asset";
        case ApiType::Array: return "Array";
    }
    return "Unknown";
}

const char* ToString(Environment env) noexcept {
    switch (env) {
        case Environment::EditorAuthoring: return "EditorAuthoring";
        case Environment::PlayInEditor: return "PlayInEditor";
        case Environment::Standalone: return "Standalone";
        case Environment::EditorOnly: return "EditorOnly";
    }
    return "Unknown";
}

Math::Mat4 TransformValue::Matrix() const {
    using namespace Math;
    return Translate(position) * RotateY(Radians(eulerDegrees.y)) *
           RotateX(Radians(eulerDegrees.x)) * RotateZ(Radians(eulerDegrees.z)) * Scale(scale);
}

ApiType ApiValue::Type() const noexcept {
    switch (m_data.index()) {
        case 0: return ApiType::Void;
        case 1: return ApiType::Bool;
        case 2: return ApiType::Int;
        case 3: return ApiType::Float;
        case 4: return ApiType::String;
        case 5: return ApiType::Vec2;
        case 6: return ApiType::Vec3;
        case 7: return ApiType::Vec4;
        case 8: return ApiType::Mat4;
        case 9: return ApiType::Color;
        case 10: return ApiType::Transform;
        case 11: return ApiType::Entity;
        case 12: return ApiType::Component;
        case 13: return ApiType::Scene;
        case 14: return ApiType::Asset;
        case 15: return ApiType::Array;
        default: return ApiType::Void;
    }
}

bool ApiValue::AsBool(bool fallback) const {
    if (const bool* v = std::get_if<bool>(&m_data)) return *v;
    if (const i64* v = std::get_if<i64>(&m_data)) return *v != 0;
    return fallback;
}

i64 ApiValue::AsInt(i64 fallback) const {
    if (const i64* v = std::get_if<i64>(&m_data)) return *v;
    if (const f64* v = std::get_if<f64>(&m_data)) return static_cast<i64>(*v);
    if (const bool* v = std::get_if<bool>(&m_data)) return *v ? 1 : 0;
    return fallback;
}

f64 ApiValue::AsFloat(f64 fallback) const {
    if (const f64* v = std::get_if<f64>(&m_data)) return *v;
    if (const i64* v = std::get_if<i64>(&m_data)) return static_cast<f64>(*v);
    return fallback;
}

std::string ApiValue::AsString(const std::string& fallback) const {
    if (const std::string* v = std::get_if<std::string>(&m_data)) return *v;
    return fallback;
}

Math::Vec3 ApiValue::AsVec3(Math::Vec3 fallback) const {
    if (const Math::Vec3* v = std::get_if<Math::Vec3>(&m_data)) return *v;
    if (const ColorValue* c = std::get_if<ColorValue>(&m_data)) return Math::Vec3{c->r, c->g, c->b};
    if (const Math::Vec4* v = std::get_if<Math::Vec4>(&m_data)) return Math::Vec3{v->x, v->y, v->z};
    return fallback;
}

EntityHandle ApiValue::AsEntity() const {
    if (const EntityHandle* v = std::get_if<EntityHandle>(&m_data)) return *v;
    return EntityHandle::Invalid();
}

AssetId ApiValue::AsAsset() const {
    if (const AssetId* v = std::get_if<AssetId>(&m_data)) return *v;
    return AssetId{};
}

const ApiArray& ApiValue::AsArray() const {
    static const ApiArray kEmpty;
    if (const ApiArray* v = std::get_if<ApiArray>(&m_data)) return *v;
    return kEmpty;
}

namespace {
bool Vec2Eq(const Math::Vec2& a, const Math::Vec2& b) { return a.x == b.x && a.y == b.y; }
bool Vec3Eq(const Math::Vec3& a, const Math::Vec3& b) {
    return a.x == b.x && a.y == b.y && a.z == b.z;
}
bool Vec4Eq(const Math::Vec4& a, const Math::Vec4& b) {
    return a.x == b.x && a.y == b.y && a.z == b.z && a.w == b.w;
}
}  // namespace

bool ApiValue::operator==(const ApiValue& o) const {
    if (Type() != o.Type()) return false;
    switch (Type()) {
        case ApiType::Void: return true;
        case ApiType::Bool: return Get<bool>() == o.Get<bool>();
        case ApiType::Int: return Get<i64>() == o.Get<i64>();
        case ApiType::Float: return Get<f64>() == o.Get<f64>();
        case ApiType::String: return Get<std::string>() == o.Get<std::string>();
        case ApiType::Vec2: return Vec2Eq(Get<Math::Vec2>(), o.Get<Math::Vec2>());
        case ApiType::Vec3: return Vec3Eq(Get<Math::Vec3>(), o.Get<Math::Vec3>());
        case ApiType::Vec4: return Vec4Eq(Get<Math::Vec4>(), o.Get<Math::Vec4>());
        case ApiType::Mat4:
            return std::memcmp(Get<Math::Mat4>().m, o.Get<Math::Mat4>().m, sizeof(f32) * 16) == 0;
        case ApiType::Color: return Get<ColorValue>() == o.Get<ColorValue>();
        case ApiType::Transform: {
            const TransformValue& a = Get<TransformValue>();
            const TransformValue& b = o.Get<TransformValue>();
            return Vec3Eq(a.position, b.position) && Vec3Eq(a.eulerDegrees, b.eulerDegrees) &&
                   Vec3Eq(a.scale, b.scale);
        }
        case ApiType::Entity: return Get<EntityHandle>() == o.Get<EntityHandle>();
        case ApiType::Component: return Get<ComponentHandle>() == o.Get<ComponentHandle>();
        case ApiType::Scene: return Get<SceneHandle>() == o.Get<SceneHandle>();
        case ApiType::Asset: return Get<AssetId>() == o.Get<AssetId>();
        case ApiType::Array: {
            const ApiArray& a = Get<ApiArray>();
            const ApiArray& b = o.Get<ApiArray>();
            if (a.size() != b.size()) return false;
            for (usize i = 0; i < a.size(); ++i) {
                if (!(a[i] == b[i])) return false;
            }
            return true;
        }
    }
    return false;
}

}  // namespace Luma::API
