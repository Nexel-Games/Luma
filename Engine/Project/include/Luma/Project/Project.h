#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "Luma/Core/Types.h"
#include "Luma/Serialization/SerialValue.h"

// The Luma project system. A project is a folder containing a `<Name>.luma`
// descriptor plus standard subdirectories. Content lives directly at the
// project root: source assets (meshes, textures, materials, scenes, source
// code and scripts) in `Assets/`, scratch/cache data (thumbnails, logs,
// derived files) in `Intermediate/`, plus `Config/`. There is no `Content/`
// or `Saved/` folder inside a project.
//
// The `.luma` file is a JSON document (Luma::Serialization), file version 2:
//
//   { "fileVersion": 2, "name": "MyGame", "engineVersion": "0.1.0",
//     "template": "Empty", "startupScene": "Assets/Scenes/Main.lscene",
//     ...any other sections, e.g. "plugins": {...} }
//
// Keys the engine doesn't know are kept (in their order) and written back on
// Save, so tools and plugins can store their own sections. Older descriptors
// load and are converted in memory (written as version 2 on the next Save):
// the INI form ([Project] name / engine_version / template / startup_scene)
// and the version-1 JSON form (projectName / engineVersion / defaultScene).
// Files with a newer fileVersion are rejected.

namespace Luma {

enum class GameTemplate : u8 {
    Empty = 0,
    FirstPerson,
    ThirdPerson,
    TopDown,
};

const char* ToString(GameTemplate tmpl);
GameTemplate GameTemplateFromString(std::string_view text,
                                    GameTemplate fallback = GameTemplate::Empty);

// Parameters for creating a new project.
struct ProjectDesc {
    std::string name;
    std::filesystem::path parentDirectory;  // project folder is created here
    GameTemplate gameTemplate = GameTemplate::ThirdPerson;

    // Optional shipped template content folder, e.g.
    // <editorContent>/Editor/Templates/ThirdPerson/. When set and
    // generateContent is true, Create copies the folder's Assets/ (and Config/)
    // into the new project and reads the startup scene from its template.json.
    // Empty means a bare project (directories + descriptor only), the old
    // behavior. The caller (e.g. the project browser) resolves this path
    // engine-relative so it works from a packaged install, not just the build
    // tree.
    std::filesystem::path templateContentDir;
    bool generateContent = true;  // honors the browser's "Generate starter content"
};

// A loaded project descriptor and its on-disk layout.
class Project {
public:
    static constexpr const char* kExtension = ".luma";
    static constexpr const char* kSceneExtension = ".lscene";
    static constexpr int kFileVersion = 2;

    const std::string& Name() const { return m_name; }
    GameTemplate Template() const { return m_template; }
    const std::string& EngineVersion() const { return m_engineVersion; }
    // Stable unique project identifier (UUID string). Generated once at Create,
    // persisted in the descriptor, and never regenerated on save/rename/relocate.
    // A legacy project without one is assigned an id on first load.
    const std::string& Id() const { return m_id; }

    const std::filesystem::path& ProjectFile() const { return m_projectFile; }
    std::filesystem::path RootDir() const { return m_projectFile.parent_path(); }

    // Content root — assets and all source/script files live under `Assets/`.
    std::filesystem::path AssetsDir() const { return RootDir() / "Assets"; }
    std::filesystem::path ConfigDir() const { return RootDir() / "Config"; }
    std::filesystem::path SourceDir() const { return AssetsDir() / "Source"; }
    std::filesystem::path ScriptsDir() const { return AssetsDir() / "Scripts"; }
    // Scratch/cache area at the project root: thumbnails, logs, screenshots,
    // derived data. The engine's legacy "Saved" concept maps here too.
    std::filesystem::path IntermediateDir() const { return RootDir() / "Intermediate"; }
    std::filesystem::path SavedDir() const { return IntermediateDir(); }
    std::filesystem::path ScenesDir() const { return AssetsDir() / "Scenes"; }

    // The startup scene, stored in the descriptor either as a project-relative
    // path (e.g. "Assets/Scenes/Main.lscene") or as a bare filename
    // (e.g. "Main.lscene"), which resolves under Assets/Scenes. May be empty
    // on older projects.
    const std::string& StartupScene() const { return m_startupScene; }

    // Absolute path to the startup scene; falls back to Assets/Scenes/Main.lscene
    // when the descriptor does not name one, so there is always a usable target.
    std::filesystem::path StartupScenePath() const {
        if (m_startupScene.empty()) {
            return ScenesDir() / (std::string("Main") + kSceneExtension);
        }
        std::filesystem::path rel(m_startupScene);
        if (rel.has_parent_path()) return RootDir() / rel;
        return ScenesDir() / rel;
    }

    // Creates the project folder, standard subdirectories and the .luma file.
    // Returns the loaded project, or nullopt with *outError set on failure.
    static std::optional<Project> Create(const ProjectDesc& desc,
                                         std::string* outError = nullptr);

    // Loads an existing .luma file.
    static std::optional<Project> Load(const std::filesystem::path& lumaFile,
                                       std::string* outError = nullptr);

    // --- Document sections --------------------------------------------------
    // A top-level section of the descriptor (null when absent), e.g. "plugins".
    const SerialValue* Find(std::string_view key) const;
    // Sets a top-level section (written by the next Save). The engine's own
    // keys (fileVersion, name, engineVersion, template, startupScene) can't be
    // set this way; returns false with *error then.
    bool Set(std::string_view key, SerialValue value, std::string* error = nullptr);
    void SetStartupScene(std::string path);
    // Changes the display name (the reserved "name" field) in memory; the project
    // identifier, directory and file are unchanged. Rejects an invalid name.
    // Call Save() to persist. Returns false with *error on an invalid name.
    bool SetDisplayName(std::string name, std::string* error = nullptr);
    // The whole descriptor as it will be saved.
    SerialValue Document() const;

    // True when the descriptor file can be written (exists and not read-only).
    bool IsWritable() const;
    // Writes the descriptor (fileVersion 2) atomically (temp file + rename).
    bool Save(std::string* outError = nullptr) const;

    static bool IsReservedKey(std::string_view key);

private:
    std::string m_name;
    GameTemplate m_template = GameTemplate::Empty;
    std::string m_engineVersion;
    std::string m_id;            // stable UUID; generated at Create, preserved
    std::string m_startupScene;  // e.g. Assets/Scenes/Main.lscene or Main.lscene
    std::filesystem::path m_projectFile;
    // The loaded document (every key, in order); the reserved keys are
    // refreshed from the fields above when saving.
    SerialValue m_document = SerialValue::MakeObject();
};

// Finds `.luma` files one level below `searchRoot` (i.e. each direct child
// directory that contains a project). Returns their full paths.
std::vector<std::filesystem::path> DiscoverProjects(
    const std::filesystem::path& searchRoot);

// True if `name` is usable as a project/folder name (non-empty, within length,
// no path separators or characters illegal on Windows, no leading/trailing space
// or trailing dot, and not a reserved Windows device name like CON/NUL/COM1).
bool IsValidProjectName(std::string_view name);

// A fresh random UUID string ("xxxxxxxx-xxxx-4xxx-yxxx-xxxxxxxxxxxx").
std::string GenerateProjectId();

// Copies the project at `sourceLumaFile` into a new independent project named
// `newName` under `destParent`. Regenerable caches (Intermediate/) are skipped,
// a new project identifier is generated, the descriptor's display name is set to
// `newName`, and asset references inside the copy are preserved. Fails (nullopt +
// *outError) on an invalid name, a missing source, or an existing destination;
// a partial destination from a failed copy is cleaned up. The original is never
// modified.
std::optional<Project> DuplicateProject(const std::filesystem::path& sourceLumaFile,
                                        const std::string& newName,
                                        const std::filesystem::path& destParent,
                                        std::string* outError = nullptr);

}  // namespace Luma
