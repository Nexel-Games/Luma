#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "Luma/Core/Types.h"
#include "Luma/Serialization/SerialValue.h"

// Per-project packaging / build settings (Config/Packaging.json, section
// "Project.Packaging"). The editor's Package Project action and the cook
// pipeline (Luma::Packaging) read these as defaults: the output directory, the
// build configuration to stage, and which scenes to include (all, or a
// selected list). The JSON keys here are the contract the cook consumes.

namespace Luma::Settings {

inline constexpr std::string_view kPackagingConfigFile = "Packaging.json";
inline constexpr std::string_view kPackagingPageId = "Project.Packaging";

struct PackagingSettings {
    // Output directory for the packaged build. Empty = the cook's default
    // (<project>_Package next to the project).
    std::string outputDir;
    // Build configuration to stage: "Debug" / "Development" / "Release" / "Shipping".
    std::string configName = "Development";
    // When true the whole Assets/ tree is cooked; when false only
    // `includedScenes` (project-relative scene paths) are included.
    bool cookAllScenes = true;
    std::vector<std::string> includedScenes;
};

// The build configurations the picker offers.
const std::vector<std::string>& PackagingConfigNames();

void Sanitize(PackagingSettings& s);  // trims, dedupes scenes, defaults a blank config
SerialValue SavePackaging(const PackagingSettings& s);
PackagingSettings LoadPackaging(const SerialValue& section);  // Null/missing -> defaults

}  // namespace Luma::Settings
