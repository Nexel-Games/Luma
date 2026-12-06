#include "Luma/Plugins/PluginPackaging.h"

#include <algorithm>
#include <fstream>
#include <system_error>

#include "Luma/Project/Project.h"
#include "Luma/Serialization/Json.h"

namespace Luma::Plugins {
namespace {

PackagingRole RoleForModule(ModuleType type) {
    switch (type) {
        case ModuleType::Runtime: return PackagingRole::RuntimeModule;
        case ModuleType::Developer: return PackagingRole::DeveloperModule;
        case ModuleType::Editor: return PackagingRole::EditorModule;
        case ModuleType::UncookedOnly: return PackagingRole::UncookedOnlyModule;
    }
    return PackagingRole::Other;
}

bool ModuleGoesInGame(ModuleType type) {
    return type == ModuleType::Runtime;
}

void AddItem(GamePackagePlan& plan, const std::string& plugin, std::filesystem::path relative,
             PackagingRole role, bool inGame) {
    PackagingItem item;
    item.plugin = plugin;
    item.relative = std::move(relative);
    item.role = role;
    item.inPackagedGame = inGame;
    plan.items.push_back(std::move(item));
}

bool CopyFile(const std::filesystem::path& source, const std::filesystem::path& target,
              std::vector<std::filesystem::path>& staged, std::string* error) {
    std::error_code ec;
    std::filesystem::create_directories(target.parent_path(), ec);
    if (ec) { if (error) *error = "Could not create '" + target.parent_path().string() + "': " + ec.message(); return false; }
    std::filesystem::copy_file(source, target, std::filesystem::copy_options::overwrite_existing, ec);
    if (ec) { if (error) *error = "Could not copy '" + source.string() + "': " + ec.message(); return false; }
    staged.push_back(target);
    return true;
}

bool CopyTree(const std::filesystem::path& source, const std::filesystem::path& target,
              bool skipProjectScratch, std::vector<std::filesystem::path>& staged, std::string* error) {
    std::error_code ec;
    if (!std::filesystem::exists(source, ec)) return true;
    for (std::filesystem::recursive_directory_iterator it(source, ec), end; !ec && it != end; it.increment(ec)) {
        const auto relative = it->path().lexically_relative(source);
        if (skipProjectScratch && !relative.empty() &&
            (relative.begin()->string() == "Intermediate" || relative.begin()->string() == "Saved")) {
            if (it->is_directory(ec)) it.disable_recursion_pending();
            continue;
        }
        if (it->is_directory(ec)) continue;
        if (!it->is_regular_file(ec) || !CopyFile(it->path(), target / relative, staged, error)) return false;
    }
    if (ec && error) *error = "Could not enumerate '" + source.string() + "': " + ec.message();
    return !ec;
}

bool CopyRuntimeDependencies(const std::filesystem::path& runtime, const std::filesystem::path& destination,
                             std::vector<std::filesystem::path>& staged, std::string* error) {
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(runtime.parent_path(), ec)) {
        if (ec) break;
        if (!entry.is_regular_file(ec) || entry.path().extension() != ".dll") continue;
        if (!CopyFile(entry.path(), destination / entry.path().filename(), staged, error)) return false;
    }
    if (ec && error) *error = "Could not enumerate runtime dependencies: " + ec.message();
    return !ec;
}

void Fail(std::string* outError, std::string message) { if (outError) *outError = std::move(message); }

}  // namespace

const char* ToString(PackagingRole role) {
    switch (role) {
        case PackagingRole::RuntimeModule: return "RuntimeModule";
        case PackagingRole::DeveloperModule: return "DeveloperModule";
        case PackagingRole::EditorModule: return "EditorModule";
        case PackagingRole::UncookedOnlyModule: return "UncookedOnlyModule";
        case PackagingRole::Content: return "Content";
        case PackagingRole::Config: return "Config";
        case PackagingRole::Source: return "Source";
        case PackagingRole::Icon: return "Icon";
        case PackagingRole::Other: return "Other";
    }
    return "Other";
}

GamePackagePlan PlanGamePackage(std::span<const PluginDescriptor> enabled) {
    GamePackagePlan plan;
    for (const PluginDescriptor& plugin : enabled) {
        const std::filesystem::path root = plugin.descriptorPath.empty()
                                               ? std::filesystem::path{}
                                               : plugin.descriptorPath.parent_path();
        for (const ModuleDescriptor& module : plugin.modules) {
            const PackagingRole role = RoleForModule(module.type);
            AddItem(plan, plugin.name, std::filesystem::path("Source") / module.name, role,
                    ModuleGoesInGame(module.type));
        }
        if (plugin.canContainContent) {
            AddItem(plan, plugin.name, "Content", PackagingRole::Content, true);
            AddItem(plan, plugin.name, "Config", PackagingRole::Config, true);
        }
        AddItem(plan, plugin.name, "Source", PackagingRole::Source, false);
        AddItem(plan, plugin.name, std::filesystem::path("Resources") / "Icon128.png",
                PackagingRole::Icon, false);
        AddItem(plan, plugin.name, "Binaries", PackagingRole::Other, false);
        (void)root;
    }
    return plan;
}

bool StageGamePackage(const GamePackageRequest& request, GamePackageResult* outResult,
                      std::string* outError) {
    if (outResult) *outResult = {};
    std::error_code ec;
    const auto projectFile = std::filesystem::absolute(request.projectFile, ec);
    if (ec || !std::filesystem::is_regular_file(projectFile, ec)) { Fail(outError, "Project descriptor does not exist"); return false; }
    std::string projectError;
    const auto project = Project::Load(projectFile, &projectError);
    if (!project) { Fail(outError, "Invalid project descriptor: " + projectError); return false; }
    const auto startupScene = project->StartupScenePath();
    if (!std::filesystem::is_regular_file(startupScene, ec)) { Fail(outError, "Startup scene does not exist: " + startupScene.string()); return false; }
    const auto runtime = std::filesystem::absolute(request.runtimeExecutable, ec);
    if (ec || !std::filesystem::is_regular_file(runtime, ec)) { Fail(outError, "Runtime executable does not exist"); return false; }
    const auto engineRoot = std::filesystem::absolute(request.engineRoot, ec);
    if (ec || !std::filesystem::is_directory(engineRoot, ec)) { Fail(outError, "Engine root does not exist"); return false; }
    const auto destination = std::filesystem::absolute(request.destination, ec);
    if (ec || destination.empty()) { Fail(outError, "Invalid package destination"); return false; }
    if (std::filesystem::exists(destination, ec)) {
        if (!request.overwriteDestination) { Fail(outError, "Package destination already exists"); return false; }
        std::filesystem::remove_all(destination, ec);
        if (ec) { Fail(outError, "Could not clear package destination: " + ec.message()); return false; }
    }

    GamePackageResult result;
    std::filesystem::create_directories(destination, ec);
    if (ec) { Fail(outError, "Could not create package destination: " + ec.message()); return false; }
    const auto failCleanup = [&] { std::error_code cleanup; std::filesystem::remove_all(destination, cleanup); };
    if (!CopyFile(runtime, destination / runtime.filename(), result.stagedFiles, outError) ||
        !CopyRuntimeDependencies(runtime, destination, result.stagedFiles, outError) ||
        !CopyTree(engineRoot / "Config", destination / "Config", false, result.stagedFiles, outError) ||
        !CopyTree(engineRoot / "Content", destination / "Content", false, result.stagedFiles, outError) ||
        !CopyTree(engineRoot / "Engine" / "Rendering" / "Vulkan" / "shaders",
                  destination / "Engine" / "Rendering" / "Vulkan" / "shaders", false, result.stagedFiles, outError) ||
        !CopyTree(project->RootDir(), destination / "Project", true, result.stagedFiles, outError)) {
        failCleanup(); return false;
    }
    const auto packagedProject = destination / "Project" / projectFile.filename();
    const auto layout = destination / "LumaRuntime.layout";
    { std::ofstream layoutStream(layout, std::ios::binary | std::ios::trunc); if (!layoutStream) { Fail(outError, "Could not write runtime layout marker"); failCleanup(); return false; } }
    result.stagedFiles.push_back(layout);
    SerialValue manifest = SerialValue::MakeObject();
    manifest["format"] = "LumaUncookedPackage";
    manifest["version"] = 1;
    manifest["project"] = std::string("Project/") + projectFile.filename().generic_string();
    manifest["startupScene"] = project->StartupScene();
    manifest["runtime"] = runtime.filename().generic_string();
    const auto manifestPath = destination / "PackageManifest.json";
    std::ofstream manifestStream(manifestPath, std::ios::binary | std::ios::trunc);
    if (!manifestStream || !(manifestStream << WriteJson(manifest, true))) { Fail(outError, "Could not write package manifest"); failCleanup(); return false; }
    result.stagedFiles.push_back(manifestPath);
    result.executable = destination / runtime.filename();
    result.projectFile = packagedProject;
    result.manifest = manifestPath;
    if (outResult) *outResult = std::move(result);
    return true;
}

}  // namespace Luma::Plugins
