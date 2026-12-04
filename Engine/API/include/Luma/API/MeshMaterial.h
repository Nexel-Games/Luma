#pragma once

#include <string>

#include "Luma/API/Context.h"
#include "Luma/API/Handles.h"
#include "Luma/API/Result.h"
#include "Luma/API/Types.h"

// Mesh & Material API — gameplay access to a MeshRendererComponent's assigned
// mesh and per-slot material paths, plus runtime material-instance parameter
// reads/writes through the Material Library. Persistent material assets,
// material instances, and per-object overrides are kept distinct: a per-slot
// override is a path on the component, never an edit to the shared source
// material asset.

namespace Luma::API::MeshApi {

Result<std::string> GetMesh(const ApiContext& ctx, EntityHandle e);
VoidResult SetMesh(ApiContext& ctx, EntityHandle e, const std::string& meshPath);
Result<usize> MaterialSlotCount(const ApiContext& ctx, EntityHandle e);
// The material override path for a slot (empty = the mesh's own material).
Result<std::string> GetMaterial(const ApiContext& ctx, EntityHandle e, usize slot);
VoidResult SetMaterial(ApiContext& ctx, EntityHandle e, usize slot, const std::string& materialPath);
// Clears every per-slot material override (back to the mesh's own materials).
VoidResult ResetMaterials(ApiContext& ctx, EntityHandle e);

}  // namespace Luma::API::MeshApi

namespace Luma::API::MaterialApi {

// Reads a resolved scalar/color parameter from a material asset (by virtual
// path) through the Material Library. Requires a bound material library.
Result<ApiValue> GetScalarParameter(const ApiContext& ctx, const std::string& materialPath,
                                    const std::string& parameter);
Result<Math::Vec4> GetColorParameter(const ApiContext& ctx, const std::string& materialPath,
                                     const std::string& parameter);
// Parameter names the engine's fixed material template exposes.
std::vector<std::string> ParameterNames();

}  // namespace Luma::API::MaterialApi
