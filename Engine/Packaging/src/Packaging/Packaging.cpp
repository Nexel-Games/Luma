#include "Luma/Packaging/Packaging.h"

#include <algorithm>
#include <cctype>
#include <functional>
#include <system_error>
#include <unordered_map>
#include <unordered_set>

#include "Luma/Core/Log.h"
#include "Luma/Plugins/PluginPackaging.h"
#include "Luma/Project/Project.h"

namespace fs = std::filesystem;

namespace Luma::Packaging {
namespace {

// Records a copied file in the result (path stored relative to the output root).
void Record(PackageResult* result, const fs::path& outputRoot, const fs::path& dst) {
    if (!result) return;
    std::error_code ec;
    fs::path rel = fs::relative(dst, outputRoot, ec);
    result->stagedFiles.push_back(ec ? dst : rel);
    ++result->fileCount;
    const auto size = fs::file_size(dst, ec);
    if (!ec) result->totalBytes += size;
}

bool CopyOneFile(const fs::path& src, const fs::path& dst, const fs::path& outputRoot,
                 PackageResult* result, std::string* error) {
    std::error_code ec;
    fs::create_directories(dst.parent_path(), ec);
    fs::copy_file(src, dst, fs::copy_options::overwrite_existing, ec);
    if (ec) {
        if (error) *error = "failed to copy " + src.string() + " -> " + dst.string() +
                            ": " + ec.message();
        return false;
    }
    Record(result, outputRoot, dst);
    return true;
}

// Recursively copies `srcDir` into `dstDir`. Directory entries for which
// `skip(relativePath)` returns true (and their descendants) are omitted.
bool CopyTree(const fs::path& srcDir, const fs::path& dstDir, const fs::path& outputRoot,
              PackageResult* result, std::string* error,
              const std::function<bool(const fs::path&)>& skip = {}) {
    std::error_code ec;
    if (!fs::is_directory(srcDir, ec)) return true;  // nothing to stage is not an error
    for (fs::recursive_directory_iterator it(srcDir, fs::directory_options::skip_permission_denied, ec), end;
         it != end; it.increment(ec)) {
        if (ec) {
            if (error) *error = "error walking " + srcDir.string() + ": " + ec.message();
            return false;
        }
        const fs::path rel = fs::relative(it->path(), srcDir, ec);
        if (ec) continue;
        if (skip && skip(rel)) {
            if (it->is_directory()) it.disable_recursion_pending();
            continue;
        }
        if (it->is_directory()) continue;  // files carry the directory structure
        if (!it->is_regular_file()) continue;
        if (!CopyOneFile(it->path(), dstDir / rel, outputRoot, result, error)) return false;
    }
    return true;
}

// Copies every *.dll sitting next to the runtime executable into the output root.
bool StageRuntimeDlls(const fs::path& exeDir, const fs::path& outputRoot,
                      PackageResult* result, std::string* error) {
    std::error_code ec;
    for (fs::directory_iterator it(exeDir, ec), end; it != end; it.increment(ec)) {
        if (ec) break;
        if (!it->is_regular_file()) continue;
        fs::path ext = it->path().extension();
        std::string e = ext.string();
        std::transform(e.begin(), e.end(), e.begin(), [](unsigned char c) { return std::tolower(c); });
        if (e != ".dll") continue;
        if (!CopyOneFile(it->path(), outputRoot / it->path().filename(), outputRoot, result, error))
            return false;
    }
    return true;
}

}  // namespace

fs::path FindCompiledShaderDir(const fs::path& exeDir, const fs::path& engineRoot) {
    std::error_code ec;
    auto hasSpv = [&](const fs::path& dir) {
        return fs::is_regular_file(dir / "ui.vert.spv", ec);
    };
    const fs::path candidates[] = {
        exeDir / "shaders",
        exeDir.parent_path() / "shaders",
        exeDir.parent_path().parent_path() / "shaders",
        engineRoot.empty() ? fs::path{} : engineRoot / "build" / "shaders",
    };
    for (const fs::path& c : candidates) {
        if (!c.empty() && hasSpv(c)) return c;
    }
    return {};
}

bool PackageProject(const Project& project, const PackageOptions& options,
                    PackageResult* result, std::string* error) {
    auto fail = [&](const std::string& msg) {
        if (error) *error = msg;
        return false;
    };

    if (options.outputDir.empty()) return fail("PackageProject: outputDir is empty");
    if (options.runtimeExe.empty()) return fail("PackageProject: runtimeExe is empty");

    std::error_code ec;
    if (!fs::is_regular_file(options.runtimeExe, ec))
        return fail("PackageProject: runtime executable not found: " + options.runtimeExe.string());

    const fs::path exeDir = options.runtimeExe.parent_path();
    const fs::path engineRoot = options.engineRoot;

    fs::path shaderDir = options.shaderDir.empty()
                             ? FindCompiledShaderDir(exeDir, engineRoot)
                             : options.shaderDir;
    const fs::path contentDir =
        options.contentDir.empty() ? (engineRoot.empty() ? fs::path{} : engineRoot / "Content")
                                   : options.contentDir;
    const fs::path configDir =
        options.configDir.empty() ? (engineRoot.empty() ? fs::path{} : engineRoot / "Config")
                                  : options.configDir;
    const fs::path pluginsRoot =
        options.pluginsRoot.empty() ? (engineRoot.empty() ? fs::path{} : engineRoot / "Plugins")
                                    : options.pluginsRoot;

    const fs::path out = options.outputDir;

    // Refuse to clean a destination that looks like it contains source (avoid a
    // mistyped outputDir nuking a working tree).
    if (options.cleanOutput && fs::exists(out, ec)) {
        if (fs::exists(out / "CMakeLists.txt", ec) || fs::exists(out / ".git", ec))
            return fail("PackageProject: refusing to clean '" + out.string() +
                        "' - it looks like a source tree");
        fs::remove_all(out, ec);
        if (ec) return fail("PackageProject: cannot clean output dir: " + ec.message());
    }
    fs::create_directories(out, ec);
    if (ec) return fail("PackageProject: cannot create output dir: " + ec.message());

    if (result) {
        result->outputDir = out;
        result->stagedFiles.clear();
        result->fileCount = 0;
        result->totalBytes = 0;
    }

    // 1. Runtime executable (named LumaEngine.exe in the package regardless of
    //    the source name) + its sibling DLLs.
    const fs::path stagedExe = out / "LumaEngine.exe";
    if (!CopyOneFile(options.runtimeExe, stagedExe, out, result, error)) return false;
    if (!StageRuntimeDlls(exeDir, out, result, error)) return false;

    // 2. Engine runtime data roots.
    if (!shaderDir.empty()) {
        if (!CopyTree(shaderDir, out / "shaders", out, result, error)) return false;
    } else {
        LUMA_LOG_WARN("Packaging", "no compiled shader dir found; package will not render");
    }
    if (!contentDir.empty()) {
        if (!CopyTree(contentDir, out / "Content", out, result, error)) return false;
    }
    if (!configDir.empty()) {
        if (!CopyTree(configDir, out / "Config", out, result, error)) return false;
    }

    // 3. Enabled plugins: cook each plugin's Content/ and Config/ (runtime plugin
    //    DLLs ship with the sibling-DLL copy above). Policy from PlanGamePackage.
    if (!options.enabledPlugins.empty() && !pluginsRoot.empty()) {
        std::unordered_map<std::string, fs::path> pluginFolder;
        for (const Plugins::PluginDescriptor& d : options.enabledPlugins) {
            if (!d.descriptorPath.empty())
                pluginFolder[d.name] = d.descriptorPath.parent_path();
        }
        const Plugins::GamePackagePlan plan = Plugins::PlanGamePackage(options.enabledPlugins);
        for (const Plugins::PackagingItem& item : plan.items) {
            if (!item.inPackagedGame) continue;
            if (item.role != Plugins::PackagingRole::Content &&
                item.role != Plugins::PackagingRole::Config)
                continue;
            auto fit = pluginFolder.find(item.plugin);
            if (fit == pluginFolder.end()) continue;
            const fs::path src = fit->second / item.relative;
            if (!fs::is_directory(src, ec)) continue;
            const fs::path dst = out / "Plugins" / item.plugin / item.relative;
            if (!CopyTree(src, dst, out, result, error)) return false;
        }
    }

    // 4. The project itself: the `.luma`, Assets/ and Config/ under <out>/<Name>/.
    //    Source/, Intermediate/ and Saved/ are authoring-only and excluded.
    std::string projectDirName = project.Name();
    if (projectDirName.empty()) projectDirName = options.projectFile.stem().string();
    const fs::path projOut = out / projectDirName;
    const fs::path projRoot = project.RootDir();

    const fs::path lumaName = options.projectFile.filename();
    if (!CopyOneFile(options.projectFile, projOut / lumaName, out, result, error)) return false;

    // Optional scene filtering: when not cooking all scenes, stage only the
    // selected `.lscene` files (plus the startup scene). Paths in includedScenes
    // are project-relative; CopyTree hands us paths relative to Assets/.
    std::function<bool(const fs::path&)> assetSkip;
    if (!options.cookAllScenes) {
        std::unordered_set<std::string> keep;
        for (const std::string& s : options.includedScenes)
            keep.insert(fs::path(s).generic_string());
        const fs::path startup = project.StartupScenePath();
        if (!startup.empty()) {
            const fs::path startupRel = fs::relative(startup, projRoot, ec);
            if (!ec && !startupRel.empty()) keep.insert(startupRel.generic_string());
        }
        assetSkip = [keep](const fs::path& rel) {
            if (rel.extension() != ".lscene") return false;  // only scenes are filtered
            return keep.find(("Assets/" + rel.generic_string())) == keep.end();
        };
    }
    if (!CopyTree(projRoot / "Assets", projOut / "Assets", out, result, error, assetSkip))
        return false;
    if (!CopyTree(projRoot / "Config", projOut / "Config", out, result, error)) return false;

    // 5. Boot manifest next to the exe.
    BootConfig boot;
    boot.engineVersion = project.EngineVersion();
    boot.projectName = project.Name();
    boot.project = (fs::path(projectDirName) / lumaName).generic_string();
    boot.startupScene = project.StartupScene();  // project-relative (may be empty)
    if (!WriteBootConfigFile(out, boot, error)) return false;
    Record(result, out, out / kBootManifestName);

    if (result) {
        result->manifestFile = out / kBootManifestName;
        result->runtimeExe = stagedExe;
    }

    LUMA_LOG_INFO("Packaging", "packaged '{}' -> {} ({} files)", boot.projectName,
                  out.string(), result ? result->fileCount : 0);
    return true;
}

}  // namespace Luma::Packaging
