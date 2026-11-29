#pragma once

#include "Luma/AssetImport/Factories/FactoryCommon.h"

namespace Luma::Import {

struct ModelPayloadOptions;

ModelPayloadOptions ModelOptionsFrom(const SettingsBlock& meshes);
FactoryResult CreateMeshAsset(const AssetRequest& request, const FactoryContext& context);

}  // namespace Luma::Import
