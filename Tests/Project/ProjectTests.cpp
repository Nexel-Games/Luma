#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <filesystem>
#include <fstream>
#include <string>

#include "Luma/Project/Project.h"

namespace fs = std::filesystem;

namespace {

std::atomic<Luma::u64> g_tempCounter{0};

// A unique temp directory for each test, cleaned up on scope exit.
struct TempDir {
    fs::path path;
    TempDir() {
        path = fs::temp_directory_path() /
               ("luma_test_" + std::to_string(g_tempCounter.fetch_add(1)) + "_" +
                std::to_string(reinterpret_cast<Luma::uptr>(this)));
        fs::create_directories(path);
    }
    ~TempDir() {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
};

}  // namespace

TEST_CASE("Project::Create builds the folder layout and .luma", "[project]") {
    TempDir tmp;
    Luma::ProjectDesc desc;
    desc.name = "AncientSimulation";
    desc.parentDirectory = tmp.path;
    desc.gameTemplate = Luma::GameTemplate::ThirdPerson;

    std::string err;
    auto project = Luma::Project::Create(desc, &err);
    REQUIRE(project.has_value());
    REQUIRE(err.empty());

    REQUIRE(project->Name() == "AncientSimulation");
    REQUIRE(project->Template() == Luma::GameTemplate::ThirdPerson);
    REQUIRE(fs::exists(project->ProjectFile()));
    REQUIRE(project->ProjectFile().filename() == "AncientSimulation.luma");
    REQUIRE(fs::is_directory(project->AssetsDir()));
    REQUIRE(fs::is_directory(project->ConfigDir()));
    REQUIRE(fs::is_directory(project->SourceDir()));
    REQUIRE(fs::is_directory(project->ScriptsDir()));
    REQUIRE(fs::is_directory(project->ScriptsDir() / "Python"));
    REQUIRE_FALSE(fs::exists(project->RootDir() / "Source"));
    REQUIRE(fs::is_directory(project->IntermediateDir()));
}

TEST_CASE("Project::Load round-trips a created project", "[project]") {
    TempDir tmp;
    Luma::ProjectDesc desc;
    desc.name = "MyGame";
    desc.parentDirectory = tmp.path;
    desc.gameTemplate = Luma::GameTemplate::TopDown;

    auto created = Luma::Project::Create(desc);
    REQUIRE(created.has_value());

    auto loaded = Luma::Project::Load(created->ProjectFile());
    REQUIRE(loaded.has_value());
    REQUIRE(loaded->Name() == "MyGame");
    REQUIRE(loaded->Template() == Luma::GameTemplate::TopDown);
    REQUIRE_FALSE(loaded->EngineVersion().empty());
}

TEST_CASE("Project::Create rejects duplicates and bad names", "[project]") {
    TempDir tmp;
    Luma::ProjectDesc desc;
    desc.name = "Dup";
    desc.parentDirectory = tmp.path;

    REQUIRE(Luma::Project::Create(desc).has_value());
    std::string err;
    REQUIRE_FALSE(Luma::Project::Create(desc, &err).has_value());  // duplicate
    REQUIRE_FALSE(err.empty());

    Luma::ProjectDesc bad;
    bad.name = "bad/name";
    bad.parentDirectory = tmp.path;
    REQUIRE_FALSE(Luma::Project::Create(bad).has_value());
}

TEST_CASE("DiscoverProjects finds projects one level down", "[project]") {
    TempDir tmp;
    Luma::ProjectDesc a{"Alpha", tmp.path, Luma::GameTemplate::Empty};
    Luma::ProjectDesc b{"Beta", tmp.path, Luma::GameTemplate::FirstPerson};
    REQUIRE(Luma::Project::Create(a).has_value());
    REQUIRE(Luma::Project::Create(b).has_value());

    auto found = Luma::DiscoverProjects(tmp.path);
    REQUIRE(found.size() == 2);
}

TEST_CASE("Project::Create sets up a Scenes dir and startup scene", "[project]") {
    TempDir tmp;
    Luma::ProjectDesc desc;
    desc.name = "SceneGame";
    desc.parentDirectory = tmp.path;

    auto project = Luma::Project::Create(desc);
    REQUIRE(project.has_value());

    REQUIRE(fs::is_directory(project->ScenesDir()));
    REQUIRE(project->ScenesDir() == project->AssetsDir() / "Scenes");
    REQUIRE_FALSE(project->StartupScene().empty());
    // The startup scene resolves under the project's Scenes dir.
    fs::path scenePath = project->StartupScenePath();
    REQUIRE(scenePath.extension() == ".lscene");
    REQUIRE(scenePath.parent_path() == project->ScenesDir());
}

TEST_CASE("Project::Load reads back the startup scene", "[project]") {
    TempDir tmp;
    Luma::ProjectDesc desc{"SceneLoad", tmp.path, Luma::GameTemplate::Empty};
    auto created = Luma::Project::Create(desc);
    REQUIRE(created.has_value());

    auto loaded = Luma::Project::Load(created->ProjectFile());
    REQUIRE(loaded.has_value());
    REQUIRE(loaded->StartupScene() == created->StartupScene());
    REQUIRE_FALSE(loaded->StartupScene().empty());
}

namespace {
// Writes a minimal shipped-template folder under `dir`: template.json naming a
// startup scene, that scene, and one extra gameplay asset.
void WriteFakeTemplate(const fs::path& dir) {
    fs::create_directories(dir / "Assets" / "Scenes");
    fs::create_directories(dir / "Assets" / "Input");
    {
        std::ofstream(dir / "template.json")
            << "{ \"templateVersion\": 1, \"displayName\": \"Demo\", "
               "\"startupScene\": \"Assets/Scenes/Level.lscene\" }";
    }
    { std::ofstream(dir / "Assets" / "Scenes" / "Level.lscene") << "{ \"version\": 1, \"entities\": [] }"; }
    { std::ofstream(dir / "Assets" / "Input" / "Controls.linput") << "{}"; }
}
}  // namespace

TEST_CASE("Project::Create seeds content from a template folder", "[project]") {
    TempDir tmp;
    const fs::path templateDir = tmp.path / "Template";
    WriteFakeTemplate(templateDir);

    Luma::ProjectDesc desc;
    desc.name = "Seeded";
    desc.parentDirectory = tmp.path;
    desc.gameTemplate = Luma::GameTemplate::ThirdPerson;
    desc.templateContentDir = templateDir;

    std::string err;
    auto project = Luma::Project::Create(desc, &err);
    REQUIRE(project.has_value());
    REQUIRE(err.empty());

    // The template's assets were copied into the new project.
    REQUIRE(fs::is_regular_file(project->ScenesDir() / "Level.lscene"));
    REQUIRE(fs::is_regular_file(project->AssetsDir() / "Input" / "Controls.linput"));
    // The manifest's startup scene overrode the default (Main.lscene).
    REQUIRE(project->StartupScene() == "Assets/Scenes/Level.lscene");
    REQUIRE(project->StartupScenePath() == project->ScenesDir() / "Level.lscene");
    // The manifest itself is not copied into the project.
    REQUIRE_FALSE(fs::exists(project->RootDir() / "template.json"));

    // The choice round-trips on reload.
    auto loaded = Luma::Project::Load(project->ProjectFile());
    REQUIRE(loaded.has_value());
    REQUIRE(loaded->StartupScene() == "Assets/Scenes/Level.lscene");
}

TEST_CASE("Project::Create skips template content when disabled", "[project]") {
    TempDir tmp;
    const fs::path templateDir = tmp.path / "Template";
    WriteFakeTemplate(templateDir);

    Luma::ProjectDesc desc;
    desc.name = "Bare";
    desc.parentDirectory = tmp.path;
    desc.templateContentDir = templateDir;
    desc.generateContent = false;  // user unchecked "Generate starter content"

    auto project = Luma::Project::Create(desc);
    REQUIRE(project.has_value());
    REQUIRE_FALSE(fs::exists(project->ScenesDir() / "Level.lscene"));
    // Falls back to the default startup scene.
    REQUIRE(project->StartupScene() == "Assets/Scenes/Main.lscene");
}

TEST_CASE("Project::Create fails cleanly on a missing template folder", "[project]") {
    TempDir tmp;
    Luma::ProjectDesc desc;
    desc.name = "NoTemplate";
    desc.parentDirectory = tmp.path;
    desc.templateContentDir = tmp.path / "does_not_exist";

    std::string err;
    auto project = Luma::Project::Create(desc, &err);
    REQUIRE_FALSE(project.has_value());
    REQUIRE_FALSE(err.empty());
    // The half-created project directory was cleaned up.
    REQUIRE_FALSE(fs::exists(tmp.path / "NoTemplate"));
}

TEST_CASE("Project name validation", "[project]") {
    REQUIRE(Luma::IsValidProjectName("Ancient Simulation"));
    REQUIRE(Luma::IsValidProjectName("MyGame"));
    REQUIRE_FALSE(Luma::IsValidProjectName(""));
    REQUIRE_FALSE(Luma::IsValidProjectName("bad/name"));
    REQUIRE_FALSE(Luma::IsValidProjectName("bad:name"));
    REQUIRE_FALSE(Luma::IsValidProjectName(" leadingspace"));
}
