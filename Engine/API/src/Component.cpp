#include "Luma/API/Component.h"

#include "Luma/Scene/ComponentRegistry.h"
#include "Luma/Scene/Scene.h"
#include "Luma/Serialization/Reflection.h"
#include "Luma/Serialization/SerialValue.h"

namespace Luma::API::ComponentApi {
namespace {

const ComponentDesc* FindByHash(u64 hash) {
    for (const ComponentDesc* desc : Components().All()) {
        if (desc != nullptr && HashComponentType(desc->id) == hash) return desc;
    }
    return nullptr;
}

const PropertyMeta* MetaFor(const ComponentDesc* desc, const std::string& property) {
    if (desc == nullptr || desc->reflection == nullptr) return nullptr;
    const TypeInfoBase& info = *desc->reflection;
    const usize index = info.FindProperty(property);
    if (index >= info.PropertyCount()) return nullptr;
    return &info.PropertyMetaAt(index);
}

ApiType InferType(const SerialValue& v, const PropertyMeta* meta) {
    switch (v.Type()) {
        case SerialType::Bool: return ApiType::Bool;
        case SerialType::Int: return ApiType::Int;
        case SerialType::Float: return ApiType::Float;
        case SerialType::String: return ApiType::String;
        case SerialType::Array:
            if (v.Size() == 2) return ApiType::Vec2;
            if (v.Size() == 3) return (meta && meta->color) ? ApiType::Color : ApiType::Vec3;
            if (v.Size() == 4) return ApiType::Vec4;
            return ApiType::Array;
        case SerialType::Object:
        case SerialType::Null:
        default:
            return ApiType::Void;
    }
}

ApiValue ToApiValue(const SerialValue& v, const PropertyMeta* meta) {
    switch (InferType(v, meta)) {
        case ApiType::Bool: return ApiValue{v.AsBool()};
        case ApiType::Int: return ApiValue{v.AsInt()};
        case ApiType::Float: return ApiValue{v.AsFloat()};
        case ApiType::String: return ApiValue{v.AsString()};
        case ApiType::Vec2:
            return ApiValue{Math::Vec2{static_cast<f32>(v.At(0).AsFloat()),
                                       static_cast<f32>(v.At(1).AsFloat())}};
        case ApiType::Vec3:
            return ApiValue{Math::Vec3{static_cast<f32>(v.At(0).AsFloat()),
                                       static_cast<f32>(v.At(1).AsFloat()),
                                       static_cast<f32>(v.At(2).AsFloat())}};
        case ApiType::Color:
            return ApiValue{ColorValue{static_cast<f32>(v.At(0).AsFloat()),
                                       static_cast<f32>(v.At(1).AsFloat()),
                                       static_cast<f32>(v.At(2).AsFloat()), 1.0f}};
        case ApiType::Vec4:
            return ApiValue{Math::Vec4{static_cast<f32>(v.At(0).AsFloat()),
                                       static_cast<f32>(v.At(1).AsFloat()),
                                       static_cast<f32>(v.At(2).AsFloat()),
                                       static_cast<f32>(v.At(3).AsFloat())}};
        case ApiType::Array: {
            ApiArray out;
            for (const SerialValue& e : v.Elements()) out.push_back(ToApiValue(e, nullptr));
            return ApiValue{std::move(out)};
        }
        default:
            return ApiValue{};
    }
}

bool ToSerial(const ApiValue& v, SerialValue& out) {
    switch (v.Type()) {
        case ApiType::Bool: out = SerialValue{v.Get<bool>()}; return true;
        case ApiType::Int: out = SerialValue{v.Get<i64>()}; return true;
        case ApiType::Float: out = SerialValue{v.Get<f64>()}; return true;
        case ApiType::String: out = SerialValue{v.Get<std::string>()}; return true;
        case ApiType::Vec2: {
            const Math::Vec2& a = v.Get<Math::Vec2>();
            out = SerialValue::MakeArray();
            out.PushBack(static_cast<f64>(a.x));
            out.PushBack(static_cast<f64>(a.y));
            return true;
        }
        case ApiType::Vec3: {
            const Math::Vec3& a = v.Get<Math::Vec3>();
            out = SerialValue::MakeArray();
            out.PushBack(static_cast<f64>(a.x));
            out.PushBack(static_cast<f64>(a.y));
            out.PushBack(static_cast<f64>(a.z));
            return true;
        }
        case ApiType::Color: {
            const ColorValue& c = v.Get<ColorValue>();
            out = SerialValue::MakeArray();
            out.PushBack(static_cast<f64>(c.r));
            out.PushBack(static_cast<f64>(c.g));
            out.PushBack(static_cast<f64>(c.b));
            return true;
        }
        case ApiType::Vec4: {
            const Math::Vec4& a = v.Get<Math::Vec4>();
            out = SerialValue::MakeArray();
            out.PushBack(static_cast<f64>(a.x));
            out.PushBack(static_cast<f64>(a.y));
            out.PushBack(static_cast<f64>(a.z));
            out.PushBack(static_cast<f64>(a.w));
            return true;
        }
        case ApiType::Array: {
            out = SerialValue::MakeArray();
            for (const ApiValue& e : v.AsArray()) {
                SerialValue elem;
                if (!ToSerial(e, elem)) return false;
                out.PushBack(std::move(elem));
            }
            return true;
        }
        default:
            return false;
    }
}

VoidResult RequireWrite(ApiContext& ctx) {
    if (VoidResult p = ctx.RequirePermission(Permission::WriteComponents); !p) return p;
    return ctx.RequireOwnerThread();
}

}  // namespace

bool Has(const ApiContext& ctx, EntityHandle e, const std::string& type) {
    const Entity entity = ctx.Resolve(e);
    if (entity == kNullEntity) return false;
    const ComponentDesc* desc = Components().Find(type);
    return desc != nullptr && desc->has && desc->has(ctx.GetScene(), entity);
}

VoidResult Add(ApiContext& ctx, EntityHandle e, const std::string& type) {
    if (VoidResult w = RequireWrite(ctx); !w) return w;
    const Entity entity = ctx.Resolve(e);
    if (entity == kNullEntity) return VoidResult::Fail(Status::InvalidEntity, "Entity does not resolve");
    const ComponentDesc* desc = Components().Find(type);
    if (desc == nullptr) return VoidResult::Fail(Status::InvalidComponent, "Unknown component '" + type + "'");
    if (!desc->userAddable) {
        return VoidResult::Fail(Status::UnsupportedOperation, "'" + type + "' is not user-addable");
    }
    if (desc->has && desc->has(ctx.GetScene(), entity)) {
        return VoidResult::Fail(Status::AlreadyExists, "Entity already has '" + type + "'");
    }
    if (!desc->add) return VoidResult::Fail(Status::UnsupportedOperation, "'" + type + "' cannot be added");
    desc->add(ctx.GetScene(), entity);
    return {};
}

VoidResult Remove(ApiContext& ctx, EntityHandle e, const std::string& type) {
    if (VoidResult w = RequireWrite(ctx); !w) return w;
    const Entity entity = ctx.Resolve(e);
    if (entity == kNullEntity) return VoidResult::Fail(Status::InvalidEntity, "Entity does not resolve");
    const ComponentDesc* desc = Components().Find(type);
    if (desc == nullptr) return VoidResult::Fail(Status::InvalidComponent, "Unknown component '" + type + "'");
    if (!desc->has || !desc->has(ctx.GetScene(), entity)) {
        return VoidResult::Fail(Status::NotFound, "Entity has no '" + type + "'");
    }
    if (!desc->remove) return VoidResult::Fail(Status::UnsupportedOperation, "'" + type + "' cannot be removed");
    desc->remove(ctx.GetScene(), entity);
    return {};
}

VoidResult Reset(ApiContext& ctx, EntityHandle e, const std::string& type) {
    if (VoidResult w = RequireWrite(ctx); !w) return w;
    const Entity entity = ctx.Resolve(e);
    if (entity == kNullEntity) return VoidResult::Fail(Status::InvalidEntity, "Entity does not resolve");
    const ComponentDesc* desc = Components().Find(type);
    if (desc == nullptr) return VoidResult::Fail(Status::InvalidComponent, "Unknown component '" + type + "'");
    if (!desc->has || !desc->has(ctx.GetScene(), entity)) {
        return VoidResult::Fail(Status::NotFound, "Entity has no '" + type + "'");
    }
    if (!desc->reset) return VoidResult::Fail(Status::UnsupportedOperation, "'" + type + "' cannot be reset");
    desc->reset(ctx.GetScene(), entity);
    return {};
}

Result<ComponentHandle> Get(const ApiContext& ctx, EntityHandle e, const std::string& type) {
    const Entity entity = ctx.Resolve(e);
    if (entity == kNullEntity) {
        return Result<ComponentHandle>::Fail(Status::InvalidEntity, "Entity does not resolve");
    }
    const ComponentDesc* desc = Components().Find(type);
    if (desc == nullptr) {
        return Result<ComponentHandle>::Fail(Status::InvalidComponent, "Unknown component '" + type + "'");
    }
    if (!desc->has || !desc->has(ctx.GetScene(), entity)) {
        return Result<ComponentHandle>::Fail(Status::NotFound, "Entity has no '" + type + "'");
    }
    return ComponentHandle{e, HashComponentType(desc->id)};
}

std::vector<std::string> RegisteredTypes() {
    std::vector<std::string> out;
    for (const ComponentDesc* desc : Components().All()) {
        if (desc != nullptr) out.push_back(desc->id);
    }
    return out;
}

Result<ComponentTypeInfo> GetTypeInfo(const std::string& type) {
    const ComponentDesc* desc = Components().Find(type);
    if (desc == nullptr) {
        return Result<ComponentTypeInfo>::Fail(Status::InvalidComponent, "Unknown component '" + type + "'");
    }
    ComponentTypeInfo info;
    info.id = desc->id;
    info.displayName = desc->displayName;
    info.category = desc->category;
    info.userAddable = desc->userAddable;

    // Infer each property's ApiType from a default instance in a throwaway scene.
    if (desc->add && desc->write) {
        Scene temp;
        const Entity e = temp.CreateEntity("__typeinfo__");
        desc->add(temp, e);
        if (desc->has && desc->has(temp, e)) {
            SerialValue obj;
            desc->write(temp, e, obj);
            if (obj.IsObject()) {
                for (const auto& member : obj.Members()) {
                    const PropertyMeta* meta = MetaFor(desc, member.first);
                    PropertyInfo p;
                    p.name = member.first;
                    p.type = InferType(member.second, meta);
                    if (meta != nullptr) {
                        p.displayName = meta->displayName;
                        p.category = meta->category;
                        p.readOnly = meta->readOnly;
                    }
                    info.properties.push_back(std::move(p));
                }
            }
        }
    }
    return info;
}

Result<std::string> HandleType(const ComponentHandle& handle) {
    const ComponentDesc* desc = FindByHash(handle.type);
    if (desc == nullptr) {
        return Result<std::string>::Fail(Status::InvalidComponent, "Component handle type is unknown");
    }
    return desc->id;
}

Result<ApiValue> GetProperty(const ApiContext& ctx, const ComponentHandle& handle,
                             const std::string& property) {
    const Entity entity = ctx.Resolve(handle.owner);
    if (entity == kNullEntity) {
        return Result<ApiValue>::Fail(Status::InvalidEntity, "Component owner does not resolve");
    }
    const ComponentDesc* desc = FindByHash(handle.type);
    if (desc == nullptr) {
        return Result<ApiValue>::Fail(Status::InvalidComponent, "Component handle type is unknown");
    }
    if (!desc->has || !desc->has(ctx.GetScene(), entity)) {
        return Result<ApiValue>::Fail(Status::InvalidComponent, "Component no longer present");
    }
    if (!desc->write) {
        return Result<ApiValue>::Fail(Status::UnsupportedOperation, "Component is not readable");
    }
    SerialValue obj;
    desc->write(ctx.GetScene(), entity, obj);
    const SerialValue* field = obj.Find(property);
    if (field == nullptr) {
        return Result<ApiValue>::Fail(Status::NotFound, "No property '" + property + "'");
    }
    return ToApiValue(*field, MetaFor(desc, property));
}

VoidResult SetProperty(ApiContext& ctx, const ComponentHandle& handle, const std::string& property,
                       const ApiValue& value) {
    if (VoidResult w = RequireWrite(ctx); !w) return w;
    const Entity entity = ctx.Resolve(handle.owner);
    if (entity == kNullEntity) {
        return VoidResult::Fail(Status::InvalidEntity, "Component owner does not resolve");
    }
    const ComponentDesc* desc = FindByHash(handle.type);
    if (desc == nullptr) return VoidResult::Fail(Status::InvalidComponent, "Component handle type is unknown");
    if (!desc->has || !desc->has(ctx.GetScene(), entity)) {
        return VoidResult::Fail(Status::InvalidComponent, "Component no longer present");
    }
    if (!desc->write || !desc->read) {
        return VoidResult::Fail(Status::UnsupportedOperation, "Component is not writable");
    }
    const PropertyMeta* meta = MetaFor(desc, property);
    if (meta != nullptr && meta->readOnly) {
        return VoidResult::Fail(Status::InvalidOperation, "Property '" + property + "' is read-only");
    }
    SerialValue obj;
    desc->write(ctx.GetScene(), entity, obj);
    if (obj.Find(property) == nullptr) {
        return VoidResult::Fail(Status::NotFound, "No property '" + property + "'");
    }
    SerialValue converted;
    if (!ToSerial(value, converted)) {
        return VoidResult::Fail(Status::InvalidParameter, "Unsupported value type for property");
    }
    obj[property] = std::move(converted);
    desc->read(ctx.GetScene(), entity, obj);
    return {};
}

}  // namespace Luma::API::ComponentApi
