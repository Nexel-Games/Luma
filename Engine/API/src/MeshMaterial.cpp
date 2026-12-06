#include "Luma/API/MeshMaterial.h"

#include "Luma/Material/MaterialLibrary.h"
#include "Luma/Material/MaterialTypes.h"
#include "Luma/Scene/Components.h"
#include "Luma/Scene/Scene.h"

namespace Luma::API {
namespace {

VoidResult RequireWrite(ApiContext& ctx) {
    if (VoidResult p = ctx.RequirePermission(Permission::WriteComponents); !p) return p;
    return ctx.RequireOwnerThread();
}

// Resolve a parameter name ("baseColor", "roughness") to its index, or count.
usize FindParameter(const std::string& name) {
    for (usize i = 0; i < Material::kMaterialParameterCount; ++i) {
        if (name == Material::ParameterKey(static_cast<Material::MaterialParameter>(i))) return i;
    }
    return Material::kMaterialParameterCount;
}

}  // namespace
}  // namespace Luma::API

namespace Luma::API::MeshApi {

#define API_GET_MESH(result_t)                                                               \
    const Entity e_ = ctx.Resolve(e);                                                          \
    if (e_ == kNullEntity) return result_t::Fail(Status::InvalidEntity, "Entity does not resolve"); \
    const auto* mr = ctx.GetScene().Registry().try_get<MeshRendererComponent>(e_);             \
    if (mr == nullptr) return result_t::Fail(Status::InvalidComponent, "No MeshRendererComponent");

#define API_EDIT_MESH                                                                         \
    if (VoidResult w_ = RequireWrite(ctx); !w_) return w_;                                    \
    const Entity e_ = ctx.Resolve(e);                                                           \
    if (e_ == kNullEntity) return VoidResult::Fail(Status::InvalidEntity, "Entity does not resolve"); \
    auto* mr = ctx.GetScene().Registry().try_get<MeshRendererComponent>(e_);                   \
    if (mr == nullptr) return VoidResult::Fail(Status::InvalidComponent, "No MeshRendererComponent");

Result<std::string> GetMesh(const ApiContext& ctx, EntityHandle e) {
    API_GET_MESH(Result<std::string>)
    return mr->mesh;
}

VoidResult SetMesh(ApiContext& ctx, EntityHandle e, const std::string& meshPath) {
    API_EDIT_MESH
    mr->mesh = meshPath;
    return {};
}

Result<usize> MaterialSlotCount(const ApiContext& ctx, EntityHandle e) {
    API_GET_MESH(Result<usize>)
    return mr->materials.size();
}

Result<std::string> GetMaterial(const ApiContext& ctx, EntityHandle e, usize slot) {
    API_GET_MESH(Result<std::string>)
    if (slot >= mr->materials.size()) {
        return Result<std::string>::Fail(Status::InvalidParameter, "Material slot out of range");
    }
    return mr->materials[slot];
}

VoidResult SetMaterial(ApiContext& ctx, EntityHandle e, usize slot, const std::string& materialPath) {
    API_EDIT_MESH
    if (slot >= mr->materials.size()) mr->materials.resize(slot + 1);
    mr->materials[slot] = materialPath;
    return {};
}

VoidResult ResetMaterials(ApiContext& ctx, EntityHandle e) {
    API_EDIT_MESH
    mr->materials.clear();
    return {};
}

}  // namespace Luma::API::MeshApi

namespace Luma::API::MaterialApi {

Result<ApiValue> GetScalarParameter(const ApiContext& ctx, const std::string& materialPath,
                                    const std::string& parameter) {
    Material::MaterialLibrary* lib = ctx.Materials();
    if (lib == nullptr) {
        return Result<ApiValue>::Fail(Status::MissingDependency, "No material library bound");
    }
    const usize index = FindParameter(parameter);
    if (index >= Material::kMaterialParameterCount) {
        return Result<ApiValue>::Fail(Status::InvalidParameter, "Unknown parameter '" + parameter + "'");
    }
    const Material::ResolvedMaterial& resolved = lib->Resolve(materialPath);
    return ApiValue{static_cast<f64>(resolved.inputs[index].constant.x)};
}

Result<Math::Vec4> GetColorParameter(const ApiContext& ctx, const std::string& materialPath,
                                     const std::string& parameter) {
    Material::MaterialLibrary* lib = ctx.Materials();
    if (lib == nullptr) {
        return Result<Math::Vec4>::Fail(Status::MissingDependency, "No material library bound");
    }
    const usize index = FindParameter(parameter);
    if (index >= Material::kMaterialParameterCount) {
        return Result<Math::Vec4>::Fail(Status::InvalidParameter, "Unknown parameter '" + parameter + "'");
    }
    const Material::ResolvedMaterial& resolved = lib->Resolve(materialPath);
    return resolved.inputs[index].constant;
}

std::vector<std::string> ParameterNames() {
    std::vector<std::string> out;
    for (usize i = 0; i < Material::kMaterialParameterCount; ++i) {
        out.emplace_back(Material::ParameterKey(static_cast<Material::MaterialParameter>(i)));
    }
    return out;
}

}  // namespace Luma::API::MaterialApi
