#pragma once

#include "Luma/AssetImport/Pipelines/ImportPlan.h"

namespace Luma::Import {

void DefineAnimationPipeline(SettingsBlock& block);
void AppendAnimationRequests(const ImportScene& scene, const SettingsBlock& common,
                             const SettingsBlock& animations, const std::filesystem::path& dest,
                             std::vector<AssetRequest>& out);

}  // namespace Luma::Import
