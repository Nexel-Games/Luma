#pragma once

#include "Luma/AssetImport/Factories/FactoryCommon.h"

namespace Luma::Import {

FactoryResult CreateSkeletonAsset(const AssetRequest& request, const FactoryContext& context);
FactoryResult CreateSkeletalMeshAsset(const AssetRequest& request, const FactoryContext& context);

}  // namespace Luma::Import
