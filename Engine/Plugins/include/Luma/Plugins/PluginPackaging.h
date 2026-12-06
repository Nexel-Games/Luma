#pragma once

#include <filesystem>
#include <span>
#include <string>
#include <vector>

#include "Luma/Plugins/PluginDescriptor.h"

// The packaging plan describes the runtime-safe subset of each plugin.  The
// staging API below copies a project and its runtime prerequisites into a
// self-contained folder; it deliberately never copies editor-only modules or
// regenerable project data.

namespace Luma::Plugins {

enum class PackagingRole : u8 {
    RuntimeModule,
    DeveloperModule,
    EditorModule,
    UncookedOnlyModule,
    Content,
    Config,
    Source,
    Icon,
    Other,
};

const char* ToString(PackagingRole role);

struct PackagingItem {
    std::string plugin;
    std::filesystem::path relative;
    PackagingRole role = PackagingRole::Other;
    bool inPackagedGame = false;
};

struct GamePackagePlan {
    bool blocked = false;
    std::string blockedReason;
    std::vector<PackagingItem> items;
};

// Walks each enabled plugin folder (descriptorPath's parent). Runtime modules,
// Content/, and Config/ are marked inPackagedGame; Editor/Developer/UncookedOnly
// modules, Source/, and editor DLLs are not.
GamePackagePlan PlanGamePackage(std::span<const PluginDescriptor> enabled);

// Input for the deterministic, uncooked Windows staging format.  The package
// layout is intentionally transparent: the game executable sits at the root,
// engine runtime data is under Engine/, Config/ and Content/, and the copied
// project is under Project/.  This is a safe first shipping format until an
// asset cooker replaces it.
struct GamePackageRequest {
    std::filesystem::path projectFile;
    std::filesystem::path runtimeExecutable;
    std::filesystem::path engineRoot;
    std::filesystem::path destination;
    bool overwriteDestination = false;
};

struct GamePackageResult {
    std::filesystem::path executable;
    std::filesystem::path projectFile;
    std::filesystem::path manifest;
    std::vector<std::filesystem::path> stagedFiles;
};

// Validates the descriptor and startup scene, then stages an independently
// runnable folder.  On failure the destination is left untouched unless
// overwriteDestination was explicitly requested.
bool StageGamePackage(const GamePackageRequest& request, GamePackageResult* outResult = nullptr,
                      std::string* outError = nullptr);

}  // namespace Luma::Plugins
