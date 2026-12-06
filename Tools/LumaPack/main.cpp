#include <filesystem>
#include <iostream>
#include <string_view>

#include "Luma/Plugins/PluginPackaging.h"

namespace {

void Usage() {
    std::cerr << "Usage: LumaPack --project <game.luma> --runtime <LumaEngine.exe> "
                 "--engine-root <root> --output <folder> [--overwrite]\n";
}

}  // namespace

int main(int argc, char** argv) {
    Luma::Plugins::GamePackageRequest request;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i];
        if (arg == "--overwrite") { request.overwriteDestination = true; continue; }
        if (i + 1 >= argc) { Usage(); return 2; }
        const std::filesystem::path value = argv[++i];
        if (arg == "--project") request.projectFile = value;
        else if (arg == "--runtime") request.runtimeExecutable = value;
        else if (arg == "--engine-root") request.engineRoot = value;
        else if (arg == "--output") request.destination = value;
        else { Usage(); return 2; }
    }
    if (request.projectFile.empty() || request.runtimeExecutable.empty() || request.engineRoot.empty() ||
        request.destination.empty()) { Usage(); return 2; }
    Luma::Plugins::GamePackageResult result;
    std::string error;
    if (!Luma::Plugins::StageGamePackage(request, &result, &error)) {
        std::cerr << "Packaging failed: " << error << '\n';
        return 1;
    }
    std::cout << "Packaged " << result.projectFile << "\nRuntime: " << result.executable
              << "\nManifest: " << result.manifest << '\n';
    return 0;
}
