#pragma once

#include <string>
#include <string_view>

#include "Luma/Serialization/SerialValue.h"

// Per-project identity / general settings (Config/Project.json, section
// "Project.General"): the display name, company, version and metadata a build
// stamps onto the packaged application. The authoritative project name, engine
// version and startup scene stay in the .luma descriptor (Luma::Project); these
// are the extra fields the descriptor does not carry.

namespace Luma::Settings {

inline constexpr std::string_view kGeneralConfigFile = "Project.json";
inline constexpr std::string_view kGeneralPageId = "Project.General";

struct GeneralSettings {
    // Shown as the window/application title. Empty = use the project name.
    std::string displayName;
    std::string companyName;
    std::string productVersion = "0.1.0";
    std::string description;
    std::string copyright;
    // Project-relative path to the application/window icon image (empty = none).
    std::string iconPath;
};

void Sanitize(GeneralSettings& s);
SerialValue SaveGeneral(const GeneralSettings& s);
GeneralSettings LoadGeneral(const SerialValue& section);  // Null/missing -> defaults

}  // namespace Luma::Settings
