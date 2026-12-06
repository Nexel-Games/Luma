#pragma once

#include <filesystem>

#include "Luma/Asset/AssetTypeRegistry.h"
#include "Luma/Input/Asset/InputActionAsset.h"
#include "Luma/Input/Asset/InputAssetTemplates.h"
#include "Luma/Input/Serialization/InputAssetSerializer.h"

// Asset Registry integration for the native `.linput` Input Action Asset
// (spec §9, §42). Lives in the Luma::InputEngine integration library so the
// runtime input framework (Luma::Input) stays free of the Asset module. The
// editor supplies the double-click "open" behavior later (Milestone E) by
// setting the descriptor's open hook; this registration makes the Content
// Browser recognize, name and icon the asset, and create new ones.

namespace Luma::Input {

// Registers the `.linput` asset type into `registry`. Idempotent per registry
// (a second call is rejected by the registry's duplicate-id guard). The
// optional `openHook` is invoked when the user opens a `.linput` asset.
RegistrationToken RegisterInputAssetType(
    AssetTypeRegistry& registry,
    std::function<void(const std::filesystem::path&)> openHook = {});

// Creates a new `.linput` file on disk from a template (spec §42 step 6, §43).
// Returns false and sets `error` on failure.
bool CreateInputAssetFile(const std::filesystem::path& path, InputTemplate tmpl,
                          std::string* error = nullptr);

}  // namespace Luma::Input
