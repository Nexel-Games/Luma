#include "Luma/Packaging/BootConfig.h"

#include <fstream>
#include <sstream>
#include <system_error>

#include "Luma/Serialization/Json.h"
#include "Luma/Serialization/SerialValue.h"

namespace Luma::Packaging {

std::string WriteBootConfig(const BootConfig& cfg) {
    SerialValue doc = SerialValue::MakeObject();
    doc["manifestVersion"] = cfg.manifestVersion;
    doc["engineVersion"] = cfg.engineVersion;
    doc["projectName"] = cfg.projectName;
    doc["project"] = cfg.project;
    doc["startupScene"] = cfg.startupScene;
    return WriteJson(doc, /*pretty=*/true);
}

bool WriteBootConfigFile(const std::filesystem::path& dir, const BootConfig& cfg,
                         std::string* error) {
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    const std::filesystem::path file = dir / kBootManifestName;
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    if (!out) {
        if (error) *error = "cannot open boot manifest for writing: " + file.string();
        return false;
    }
    const std::string text = WriteBootConfig(cfg);
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    if (!out.good()) {
        if (error) *error = "failed to write boot manifest: " + file.string();
        return false;
    }
    return true;
}

std::optional<BootConfig> ReadBootConfigFile(const std::filesystem::path& file,
                                             std::string* error) {
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        if (error) *error = "boot manifest not found: " + file.string();
        return std::nullopt;
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    const std::string text = ss.str();

    std::string parseError;
    auto parsed = ParseJson(text, &parseError);
    if (!parsed) {
        if (error) *error = "boot manifest parse error: " + parseError;
        return std::nullopt;
    }

    BootConfig cfg;
    cfg.manifestVersion = static_cast<int>(parsed->Find("manifestVersion")
                                               ? parsed->Find("manifestVersion")->AsInt(0)
                                               : 0);
    if (cfg.manifestVersion <= 0 || cfg.manifestVersion > kBootManifestVersion) {
        if (error) {
            *error = "unsupported boot manifest version: " +
                     std::to_string(cfg.manifestVersion);
        }
        return std::nullopt;
    }
    if (const SerialValue* v = parsed->Find("engineVersion")) cfg.engineVersion = v->AsString();
    if (const SerialValue* v = parsed->Find("projectName")) cfg.projectName = v->AsString();
    if (const SerialValue* v = parsed->Find("project")) cfg.project = v->AsString();
    if (const SerialValue* v = parsed->Find("startupScene")) cfg.startupScene = v->AsString();

    if (cfg.project.empty()) {
        if (error) *error = "boot manifest has no \"project\" entry";
        return std::nullopt;
    }
    return cfg;
}

}  // namespace Luma::Packaging
