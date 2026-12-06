#pragma once

#include <filesystem>
#include <optional>
#include <string>

// The cooked boot manifest. A packaged game is a self-contained folder whose
// LumaEngine.exe sits next to a `LumaBoot.json` manifest. When the runtime is
// launched with no `--project` argument, it reads this manifest from its own
// directory and boots the cooked project directly.
//
// The manifest is a small JSON document (Luma::Serialization):
//
//   { "manifestVersion": 1, "engineVersion": "0.1.0", "projectName": "MyGame",
//     "project": "MyGame/MyGame.luma", "startupScene": "Assets/Scenes/Main.lscene" }
//
// `project` is the packaged project's `.luma`, relative to the manifest's own
// directory. `startupScene` is project-relative (matches Project::StartupScene).

namespace Luma::Packaging {

// The manifest file name that the runtime looks for next to its executable.
inline constexpr const char* kBootManifestName = "LumaBoot.json";

inline constexpr int kBootManifestVersion = 1;

struct BootConfig {
    int manifestVersion = kBootManifestVersion;
    std::string engineVersion;   // engine version the game was cooked with
    std::string projectName;     // human-readable project name
    std::string project;         // path to the `.luma`, relative to the manifest dir
    std::string startupScene;    // project-relative startup scene (may be empty)
};

// Serializes `cfg` to JSON text (deterministic key order).
std::string WriteBootConfig(const BootConfig& cfg);

// Writes `cfg` as `<dir>/LumaBoot.json`. Returns false (and sets *error) on an
// I/O failure.
bool WriteBootConfigFile(const std::filesystem::path& dir, const BootConfig& cfg,
                         std::string* error = nullptr);

// Parses a boot manifest. Returns nullopt (and sets *error) when the file is
// missing, unparseable, or has an unsupported manifestVersion.
std::optional<BootConfig> ReadBootConfigFile(const std::filesystem::path& file,
                                             std::string* error = nullptr);

}  // namespace Luma::Packaging
