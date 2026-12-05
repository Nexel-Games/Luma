// LumaImport: headless asset import into a Luma project.
//
// Usage: LumaImport <gameAssetsRoot> <destFolder> <sourceFile...>
//   gameAssetsRoot : the project's Assets/ directory (virtual-path root)
//   destFolder     : where the imported .lasset files are written (under Assets)
//   sourceFile...  : one or more source files (.obj/.gltf/.glb/.fbx/.png/.wav)
//
// Mirrors the import context used by the editor and the ImportSession tests:
// an AssetPathResolver rooted at the project assets, a MaterialLibrary, and an
// ImportSession translate -> plan -> start -> take-result flow. Prints the
// created asset files (and their virtual paths) so a scene can reference them.
#include <chrono>
#include <filesystem>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

#include "Luma/Asset/AssetPath.h"
#include "Luma/AssetImport/ImportSession.h"
#include "Luma/Material/MaterialLibrary.h"

using namespace Luma;
using namespace Luma::Import;

int main(int argc, char** argv) {
    if (argc < 4) {
        std::cerr << "usage: LumaImport <gameAssetsRoot> <destFolder> <sourceFile...>\n";
        return 2;
    }
    const std::filesystem::path assetsRoot = argv[1];
    const std::filesystem::path dest = argv[2];
    std::vector<std::filesystem::path> files;
    for (int i = 3; i < argc; ++i) files.emplace_back(argv[i]);

    AssetPathResolver paths;
    paths.SetGameRoot(assetsRoot);
    Material::MaterialLibrary materials(paths);

    ImportSession session;
    std::string err;
    if (!session.Translate(files, &err)) {
        std::cerr << "translate failed: " << err << "\n";
        return 1;
    }
    const ImportPlan plan = session.Plan(dest);
    FactoryContext context{session.Scene(), session.Settings(), &materials, paths,
                           [] { return false; }};
    session.Start(plan, context);
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(120);
    while (session.Running() && std::chrono::steady_clock::now() < deadline)
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    const auto summary = session.TakeResult();
    if (!summary) {
        std::cerr << "no import summary (worker still running or already taken)\n";
        return 1;
    }
    std::cout << "created=" << summary->created << " overwritten=" << summary->overwritten
              << " skipped=" << summary->skipped << " failed=" << summary->failed << "\n";
    for (const auto& m : summary->messages) std::cout << "ERR: " << m << "\n";
    for (const auto& w : summary->warnings) std::cout << "WARN: " << w << "\n";
    for (const auto& f : summary->files) {
        std::cout << "FILE: " << f.string();
        if (const std::optional<std::string> vp = paths.ToVirtual(f)) std::cout << "  VPATH: " << *vp;
        std::cout << "\n";
    }
    return summary->failed ? 1 : 0;
}
