// LumaPackage - cook a Luma project into a standalone, runnable build.
//
// Usage:
//   LumaPackage --project <file.luma> --out <dir>
//               [--config <Development|Shipping|...>]
//               [--exe <LumaEngine.exe>] [--engine-root <dir>]
//               [--shaders <dir>] [--no-clean]
//
// Defaults: the runtime exe and engine root are resolved relative to this tool's
// own location, so running it straight from the build's bin/ folder just works.

#include <cstring>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

#include "Luma/Core/Log.h"
#include "Luma/Packaging/Packaging.h"
#include "Luma/Platform/Process.h"
#include "Luma/Plugins/PluginManager.h"
#include "Luma/Project/Project.h"
#include "Luma/VFS/VFS.h"

namespace fs = std::filesystem;
using namespace Luma;

namespace {

void PrintUsage() {
    std::cout <<
        "Usage: LumaPackage --project <file.luma> --out <dir>\n"
        "                   [--config <name>] [--exe <LumaEngine.exe>]\n"
        "                   [--engine-root <dir>] [--shaders <dir>] [--no-clean]\n";
}

// Best-effort discovery of the default-enabled plugins, mirroring the runtime.
std::vector<Plugins::PluginDescriptor> DiscoverEnabledPlugins(const fs::path& engineRoot) {
    Plugins::PluginManager plugins(Plugins::CompiledPluginTable::Global());
    std::vector<fs::path> roots;
    if (!engineRoot.empty()) roots.push_back(engineRoot / "Plugins");
    plugins.Discover(roots);
    std::vector<std::string> enabled;
    for (const auto& status : plugins.Statuses()) {
        if (status.manifest.enabledByDefault) enabled.push_back(status.manifest.id);
    }
    plugins.RestrictEnabled(enabled);
    return plugins.LoadableDescriptors();
}

}  // namespace

int main(int argc, char** argv) {
    Log::Init(LogLevel::Info);

    Packaging::PackageOptions opts;
    bool haveProject = false;

    for (int i = 1; i < argc; ++i) {
        const std::string_view a = argv[i];
        auto next = [&](const char* name) -> std::string {
            if (i + 1 >= argc) {
                std::cerr << "error: " << name << " needs a value\n";
                std::exit(2);
            }
            return argv[++i];
        };
        if (a == "--project") { opts.projectFile = next("--project"); haveProject = true; }
        else if (a == "--out") opts.outputDir = next("--out");
        else if (a == "--config") opts.configName = next("--config");
        else if (a == "--exe") opts.runtimeExe = next("--exe");
        else if (a == "--engine-root") opts.engineRoot = next("--engine-root");
        else if (a == "--shaders") opts.shaderDir = next("--shaders");
        else if (a == "--no-clean") opts.cleanOutput = false;
        else if (a == "-h" || a == "--help") { PrintUsage(); return 0; }
        else { std::cerr << "error: unknown argument '" << a << "'\n"; PrintUsage(); return 2; }
    }

    if (!haveProject || opts.outputDir.empty()) {
        std::cerr << "error: --project and --out are required\n";
        PrintUsage();
        return 2;
    }

    const fs::path toolDir = Luma::ExecutablePath().parent_path();
    if (opts.runtimeExe.empty()) opts.runtimeExe = toolDir / "LumaEngine.exe";
    if (opts.engineRoot.empty()) opts.engineRoot = VFS::DetectEngineRoot();

    std::string err;
    auto project = Project::Load(opts.projectFile, &err);
    if (!project) {
        std::cerr << "error: cannot load project '" << opts.projectFile.string() << "': "
                  << err << "\n";
        return 1;
    }

    opts.enabledPlugins = DiscoverEnabledPlugins(opts.engineRoot);

    Packaging::PackageResult result;
    if (!Packaging::PackageProject(*project, opts, &result, &err)) {
        std::cerr << "error: packaging failed: " << err << "\n";
        return 1;
    }

    std::cout << "Packaged '" << result.runtimeExe.parent_path().string() << "'\n"
              << "  files: " << result.fileCount << "\n"
              << "  size:  " << (result.totalBytes / 1024) << " KiB\n"
              << "  boot:  " << result.manifestFile.filename().string() << "\n"
              << "Run it:  \"" << result.runtimeExe.string() << "\"\n";
    return 0;
}
