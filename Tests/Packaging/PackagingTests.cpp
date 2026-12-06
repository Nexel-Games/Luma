#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

#include "Luma/Packaging/BootConfig.h"
#include "Luma/Packaging/Packaging.h"
#include "Luma/Project/Project.h"

namespace fs = std::filesystem;
using namespace Luma;

namespace {

fs::path MakeTempDir(const std::string& tag) {
    const auto stamp =
        std::chrono::high_resolution_clock::now().time_since_epoch().count();
    fs::path dir = fs::temp_directory_path() /
                   ("luma_pkg_" + tag + "_" + std::to_string(stamp));
    fs::create_directories(dir);
    return dir;
}

void WriteFile(const fs::path& p, std::string_view content) {
    fs::create_directories(p.parent_path());
    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
}

// Builds a fake engine install with the files the cook stages.
fs::path MakeFakeInstall(const fs::path& root) {
    const fs::path install = root / "install";
    WriteFile(install / "LumaEngine.exe", "MZ fake-exe");
    WriteFile(install / "LumaCore.dll", "fake-dll");
    WriteFile(install / "shaders" / "ui.vert.spv", "spv");
    WriteFile(install / "shaders" / "ui.frag.spv", "spv");
    WriteFile(install / "Content" / "skybox" / "sky.hdr", "hdr");
    WriteFile(install / "Config" / "Engine.ini", "[Window]\nwidth=1280\n");
    return install;
}

}  // namespace

TEST_CASE("PackageProject stages a self-contained, runnable folder", "[packaging]") {
    const fs::path tmp = MakeTempDir("stage");
    const fs::path install = MakeFakeInstall(tmp);

    // A real project with a startup scene and an extra asset.
    ProjectDesc desc;
    desc.name = "MyGame";
    desc.parentDirectory = tmp / "src";
    fs::create_directories(desc.parentDirectory);
    std::string err;
    auto project = Project::Create(desc, &err);
    REQUIRE(project.has_value());

    project->SetStartupScene("Assets/Scenes/Main.lscene");
    REQUIRE(project->Save(&err));
    WriteFile(project->ScenesDir() / "Main.lscene", "{\"entities\":[]}");
    WriteFile(project->AssetsDir() / "Textures" / "note.txt", "asset");
    // Authoring-only data that must NOT be cooked.
    WriteFile(project->IntermediateDir() / "cache.bin", "scratch");

    Packaging::PackageOptions opts;
    opts.projectFile = project->ProjectFile();
    opts.outputDir = tmp / "out";
    opts.runtimeExe = install / "LumaEngine.exe";
    opts.engineRoot = install;
    opts.shaderDir = install / "shaders";

    Packaging::PackageResult result;
    REQUIRE(Packaging::PackageProject(*project, opts, &result, &err));

    const fs::path out = opts.outputDir;
    CHECK(fs::is_regular_file(out / "LumaEngine.exe"));
    CHECK(fs::is_regular_file(out / "LumaCore.dll"));
    CHECK(fs::is_regular_file(out / "shaders" / "ui.vert.spv"));
    CHECK(fs::is_regular_file(out / "Content" / "skybox" / "sky.hdr"));
    CHECK(fs::is_regular_file(out / "Config" / "Engine.ini"));
    CHECK(fs::is_regular_file(out / "MyGame" / "MyGame.luma"));
    CHECK(fs::is_regular_file(out / "MyGame" / "Assets" / "Scenes" / "Main.lscene"));
    CHECK(fs::is_regular_file(out / "MyGame" / "Assets" / "Textures" / "note.txt"));
    CHECK(fs::is_regular_file(out / Packaging::kBootManifestName));

    // Authoring scratch is excluded.
    CHECK_FALSE(fs::exists(out / "MyGame" / "Intermediate"));

    CHECK(result.fileCount > 0);
    CHECK(result.runtimeExe == out / "LumaEngine.exe");

    // The boot manifest round-trips and points at the cooked project + scene.
    auto boot = Packaging::ReadBootConfigFile(out / Packaging::kBootManifestName, &err);
    REQUIRE(boot.has_value());
    CHECK(boot->projectName == "MyGame");
    CHECK(boot->project == "MyGame/MyGame.luma");
    CHECK(boot->startupScene == "Assets/Scenes/Main.lscene");

    std::error_code rmEc; fs::remove_all(tmp, rmEc);
}

TEST_CASE("PackageProject refuses to clean a source tree", "[packaging]") {
    const fs::path tmp = MakeTempDir("guard");
    const fs::path install = MakeFakeInstall(tmp);

    ProjectDesc desc;
    desc.name = "Guard";
    desc.parentDirectory = tmp / "src";
    fs::create_directories(desc.parentDirectory);
    std::string err;
    auto project = Project::Create(desc, &err);
    REQUIRE(project.has_value());

    // An output dir that looks like a working tree must be rejected.
    const fs::path out = tmp / "out";
    WriteFile(out / "CMakeLists.txt", "project(x)");

    Packaging::PackageOptions opts;
    opts.projectFile = project->ProjectFile();
    opts.outputDir = out;
    opts.runtimeExe = install / "LumaEngine.exe";
    opts.engineRoot = install;
    opts.shaderDir = install / "shaders";
    opts.cleanOutput = true;

    CHECK_FALSE(Packaging::PackageProject(*project, opts, nullptr, &err));
    CHECK(fs::exists(out / "CMakeLists.txt"));  // untouched

    std::error_code rmEc; fs::remove_all(tmp, rmEc);
}

TEST_CASE("PackageProject stages only selected scenes when cookAllScenes is false",
          "[packaging]") {
    const fs::path tmp = MakeTempDir("scenes");
    const fs::path install = MakeFakeInstall(tmp);

    ProjectDesc desc;
    desc.name = "Scenes";
    desc.parentDirectory = tmp / "src";
    fs::create_directories(desc.parentDirectory);
    std::string err;
    auto project = Project::Create(desc, &err);
    REQUIRE(project.has_value());

    project->SetStartupScene("Assets/Scenes/Main.lscene");
    REQUIRE(project->Save(&err));
    WriteFile(project->ScenesDir() / "Main.lscene", "{}");
    WriteFile(project->ScenesDir() / "Second.lscene", "{}");
    WriteFile(project->ScenesDir() / "Third.lscene", "{}");
    WriteFile(project->AssetsDir() / "Textures" / "keep.txt", "asset");

    Packaging::PackageOptions opts;
    opts.projectFile = project->ProjectFile();
    opts.outputDir = tmp / "out";
    opts.runtimeExe = install / "LumaEngine.exe";
    opts.engineRoot = install;
    opts.shaderDir = install / "shaders";
    opts.cookAllScenes = false;
    opts.includedScenes = {"Assets/Scenes/Second.lscene"};  // Main is the startup scene

    REQUIRE(Packaging::PackageProject(*project, opts, nullptr, &err));

    const fs::path scenes = opts.outputDir / "Scenes" / "Assets" / "Scenes";
    CHECK(fs::is_regular_file(scenes / "Main.lscene"));    // always kept (startup)
    CHECK(fs::is_regular_file(scenes / "Second.lscene"));  // explicitly included
    CHECK_FALSE(fs::exists(scenes / "Third.lscene"));      // excluded
    // Non-scene assets are staged regardless of scene filtering.
    CHECK(fs::is_regular_file(opts.outputDir / "Scenes" / "Assets" / "Textures" / "keep.txt"));

    std::error_code rmEc; fs::remove_all(tmp, rmEc);
}

TEST_CASE("FindCompiledShaderDir locates shaders beside the exe", "[packaging]") {
    const fs::path tmp = MakeTempDir("find");
    WriteFile(tmp / "bin" / "shaders" / "ui.vert.spv", "spv");
    CHECK(Packaging::FindCompiledShaderDir(tmp / "bin", {}) == tmp / "bin" / "shaders");
    CHECK(Packaging::FindCompiledShaderDir(tmp / "nope", {}).empty());
    std::error_code rmEc; fs::remove_all(tmp, rmEc);
}
