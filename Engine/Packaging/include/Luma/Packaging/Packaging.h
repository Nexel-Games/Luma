#pragma once

#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <vector>

#include "Luma/Core/Types.h"
#include "Luma/Packaging/BootConfig.h"
#include "Luma/Plugins/PluginDescriptor.h"

// The cook / packaging pipeline. Given a loaded `.luma` project and an engine
// install (the exe to stage plus the engine's runtime data roots), PackageProject
// stages a self-contained, runnable game folder:
//
//   <out>/ LumaEngine.exe + runtime *.dll
//          shaders/        (compiled SPIR-V)
//          Content/        (engine runtime content: skybox, default textures)
//          Config/         (engine Config, e.g. Engine.ini)
//          Plugins/        (enabled runtime plugin modules + Content/ + Config/)
//          <ProjectName>/  (the project's `.luma`, Assets/, Config/)
//          LumaBoot.json   (boot manifest -> project + startup scene)
//
// Source authoring data (Intermediate/, Saved/, Source/, .meta sidecars) is not
// staged. The produced folder launches with no `--project` argument because the
// runtime honors LumaBoot.json next to the exe.

namespace Luma {
class Project;
}

namespace Luma::Packaging {

// What the pipeline should stage and from where. Empty optional paths are
// auto-discovered relative to `runtimeExe` / `engineRoot` where possible.
struct PackageOptions {
    std::filesystem::path projectFile;   // the project's `.luma` (required)
    std::filesystem::path outputDir;     // staging destination (required)
    std::string configName = "Development";  // build config label (manifest/log only)

    std::filesystem::path runtimeExe;    // LumaEngine.exe to stage (required)
    std::filesystem::path engineRoot;    // repo/install root holding Engine/ Config/ Content/ Plugins/
    std::filesystem::path shaderDir;     // compiled SPIR-V dir; auto-discovered if empty
    std::filesystem::path contentDir;    // engine Content dir; defaults to engineRoot/Content
    std::filesystem::path configDir;     // engine Config dir; defaults to engineRoot/Config
    std::filesystem::path pluginsRoot;   // engine Plugins dir; defaults to engineRoot/Plugins

    // Enabled plugins whose runtime files should be cooked into the game. May be
    // empty (no plugin staging). Uses Plugins::PlanGamePackage to pick files.
    std::vector<Plugins::PluginDescriptor> enabledPlugins;

    // Scene selection. When cookAllScenes is true (default) every `.lscene` under
    // the project's Assets/ is staged. When false, only scenes in includedScenes
    // (project-relative, e.g. "Assets/Scenes/Main.lscene") are staged — the
    // startup scene is always kept so the package can boot. Non-scene assets are
    // staged regardless.
    bool cookAllScenes = true;
    std::vector<std::string> includedScenes;

    bool cleanOutput = true;   // remove an existing outputDir first
};

struct PackageResult {
    std::filesystem::path outputDir;
    std::filesystem::path manifestFile;   // <out>/LumaBoot.json
    std::filesystem::path runtimeExe;     // <out>/LumaEngine.exe
    std::vector<std::filesystem::path> stagedFiles;  // relative to outputDir
    usize fileCount = 0;
    uint64_t totalBytes = 0;
};

// Cooks `project` into `options.outputDir`. On failure returns false and sets
// *error (nothing is guaranteed cleaned up on partial failure). `project` must be
// the already-loaded descriptor for `options.projectFile`.
bool PackageProject(const Project& project, const PackageOptions& options,
                    PackageResult* result = nullptr, std::string* error = nullptr);

// Tries to locate the compiled SPIR-V directory given the staging exe and engine
// root. Looks for a `shaders/` dir containing `ui.vert.spv` at, in order:
// <exeDir>/shaders, <exeDir>/../shaders, <exeDir>/../../shaders,
// <engineRoot>/build/shaders. Returns empty if none found.
std::filesystem::path FindCompiledShaderDir(const std::filesystem::path& exeDir,
                                            const std::filesystem::path& engineRoot);

}  // namespace Luma::Packaging
