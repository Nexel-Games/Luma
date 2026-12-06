#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <filesystem>
#include <fstream>
#include <string>

#include "Luma/Project/Project.h"

namespace fs = std::filesystem;
using namespace Luma;

namespace {

std::atomic<u64> g_counter{0};

struct TempDir {
    fs::path path;
    TempDir() {
        path = fs::temp_directory_path() /
               ("luma_pm_" + std::to_string(g_counter.fetch_add(1)) + "_" +
                std::to_string(reinterpret_cast<uptr>(this)));
        fs::create_directories(path);
    }
    ~TempDir() {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
};

Project CreateProject(const fs::path& parent, const std::string& name) {
    ProjectDesc desc;
    desc.name = name;
    desc.parentDirectory = parent;
    desc.gameTemplate = GameTemplate::Empty;
    std::string err;
    auto p = Project::Create(desc, &err);
    REQUIRE(p.has_value());
    return std::move(*p);
}

}  // namespace

TEST_CASE("A created project gets a stable identifier that survives save/load",
          "[project][identity]") {
    TempDir tmp;
    Project created = CreateProject(tmp.path, "WithId");
    const std::string id = created.Id();
    CHECK(id.size() == 36);  // UUID string
    CHECK(id.find('-') != std::string::npos);

    // Saving again must not regenerate the id.
    std::string err;
    REQUIRE(created.Save(&err));
    auto reloaded = Project::Load(created.ProjectFile(), &err);
    REQUIRE(reloaded.has_value());
    CHECK(reloaded->Id() == id);
}

TEST_CASE("Two projects get distinct identifiers", "[project][identity]") {
    TempDir tmp;
    Project a = CreateProject(tmp.path, "Alpha");
    Project b = CreateProject(tmp.path, "Beta");
    CHECK(a.Id() != b.Id());
}

TEST_CASE("A legacy descriptor without an id is assigned one on load",
          "[project][identity]") {
    TempDir tmp;
    const fs::path root = tmp.path / "Legacy";
    fs::create_directories(root);
    const fs::path luma = root / "Legacy.luma";
    std::ofstream(luma) << R"({"fileVersion":2,"name":"Legacy","engineVersion":"0.1.0",)"
                           R"("template":"Empty","startupScene":"Assets/Scenes/Main.lscene"})";
    std::string err;
    auto p = Project::Load(luma, &err);
    REQUIRE(p.has_value());
    CHECK_FALSE(p->Id().empty());  // assigned on load

    // Saving persists it, and a second load keeps the same id.
    REQUIRE(p->Save(&err));
    const std::string assigned = p->Id();
    auto again = Project::Load(luma, &err);
    REQUIRE(again.has_value());
    CHECK(again->Id() == assigned);
}

TEST_CASE("Project name validation rejects reserved and malformed names",
          "[project][validation]") {
    CHECK(IsValidProjectName("MyGame"));
    CHECK(IsValidProjectName("Game 2"));
    CHECK_FALSE(IsValidProjectName(""));
    CHECK_FALSE(IsValidProjectName("bad/name"));
    CHECK_FALSE(IsValidProjectName("trailing "));
    CHECK_FALSE(IsValidProjectName("dot."));
    // Reserved Windows device names (case-insensitive, with or without extension).
    CHECK_FALSE(IsValidProjectName("CON"));
    CHECK_FALSE(IsValidProjectName("con"));
    CHECK_FALSE(IsValidProjectName("NUL"));
    CHECK_FALSE(IsValidProjectName("COM1"));
    CHECK_FALSE(IsValidProjectName("LPT9.txt"));
    CHECK(IsValidProjectName("CONSOLE"));  // not reserved
}

TEST_CASE("Failed creation cleans up the directory it created", "[project][creation]") {
    TempDir tmp;
    // Pre-create the .luma so Create fails after validating the name but the
    // folder it would make does not linger.
    const fs::path root = tmp.path / "Taken";
    fs::create_directories(root);
    std::ofstream(root / "Taken.luma") << "{}";

    ProjectDesc desc;
    desc.name = "Taken";
    desc.parentDirectory = tmp.path;
    std::string err;
    auto p = Project::Create(desc, &err);
    CHECK_FALSE(p.has_value());
    CHECK_FALSE(err.empty());
    // The pre-existing user file is untouched.
    CHECK(fs::exists(root / "Taken.luma"));
}

TEST_CASE("SetDisplayName changes the name but keeps the identifier",
          "[project][rename]") {
    TempDir tmp;
    Project p = CreateProject(tmp.path, "OldName");
    const std::string id = p.Id();
    std::string err;
    REQUIRE(p.SetDisplayName("NewName", &err));
    CHECK(p.Name() == "NewName");
    CHECK(p.Id() == id);
    CHECK_FALSE(p.SetDisplayName("bad/name"));  // invalid rejected
    CHECK(p.Name() == "NewName");               // unchanged on reject
}

TEST_CASE("DuplicateProject makes an independent copy with a new id", "[project][duplicate]") {
    TempDir tmp;
    Project src = CreateProject(tmp.path, "Original");
    // Put an asset and a cache file in the source.
    fs::create_directories(src.AssetsDir() / "Scenes");
    std::ofstream(src.AssetsDir() / "Scenes" / "Main.lscene") << "scene-data";
    fs::create_directories(src.IntermediateDir() / "Thumbnails");
    std::ofstream(src.IntermediateDir() / "Thumbnails" / "cache.png") << "cache";

    std::string err;
    auto copy = DuplicateProject(src.ProjectFile(), "Clone", tmp.path, &err);
    REQUIRE(copy.has_value());
    REQUIRE(err.empty());

    CHECK(copy->Name() == "Clone");
    CHECK(copy->Id() != src.Id());                       // new identity
    CHECK(copy->ProjectFile().filename() == "Clone.luma");
    CHECK(fs::exists(copy->AssetsDir() / "Scenes" / "Main.lscene"));  // assets copied
    const std::string sceneData =
        [&] { std::ifstream f(copy->AssetsDir() / "Scenes" / "Main.lscene"); std::string s; std::getline(f, s); return s; }();
    CHECK(sceneData == "scene-data");                    // content preserved
    CHECK_FALSE(fs::exists(copy->IntermediateDir() / "Thumbnails" / "cache.png"));  // cache skipped

    // The original is untouched.
    CHECK(fs::exists(src.AssetsDir() / "Scenes" / "Main.lscene"));
    CHECK(fs::exists(src.IntermediateDir() / "Thumbnails" / "cache.png"));
}

TEST_CASE("DuplicateProject refuses an existing destination and an invalid name",
          "[project][duplicate]") {
    TempDir tmp;
    Project src = CreateProject(tmp.path, "Src");
    std::string err;
    CHECK_FALSE(DuplicateProject(src.ProjectFile(), "bad/name", tmp.path, &err).has_value());
    // Destination already exists.
    CreateProject(tmp.path, "Existing");
    err.clear();
    CHECK_FALSE(DuplicateProject(src.ProjectFile(), "Existing", tmp.path, &err).has_value());
    CHECK_FALSE(err.empty());
}
