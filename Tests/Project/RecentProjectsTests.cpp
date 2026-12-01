#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <filesystem>
#include <fstream>
#include <string>

#include "Luma/Project/RecentProjects.h"

namespace fs = std::filesystem;
using namespace Luma;

namespace {

std::atomic<u64> g_counter{0};

struct TempDir {
    fs::path path;
    TempDir() {
        path = fs::temp_directory_path() /
               ("luma_recent_" + std::to_string(g_counter.fetch_add(1)) + "_" +
                std::to_string(reinterpret_cast<uptr>(this)));
        fs::create_directories(path);
    }
    ~TempDir() {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
};

RecentProject Make(const fs::path& file, const std::string& name, i64 when, const std::string& id = {}) {
    RecentProject rp;
    rp.file = file;
    rp.name = name;
    rp.id = id;
    rp.lastOpened = when;
    return rp;
}

}  // namespace

TEST_CASE("Registering the same path updates rather than duplicates", "[recent]") {
    TempDir tmp;
    RecentProjects recent(tmp.path / "recent.json");
    recent.Register(Make(tmp.path / "A" / "A.luma", "A", 100));
    recent.Register(Make(tmp.path / "B" / "B.luma", "B", 200));
    recent.Register(Make(tmp.path / "A" / "A.luma", "A renamed", 300));  // same path
    CHECK(recent.Count() == 2);
    // The updated entry moved to the front with its new metadata.
    CHECK(recent.Entries().front().name == "A renamed");
}

TEST_CASE("A different path with the same project id is deduplicated", "[recent]") {
    TempDir tmp;
    RecentProjects recent(tmp.path / "recent.json");
    recent.Register(Make(tmp.path / "Old" / "P.luma", "P", 100, "id-123"));
    recent.Register(Make(tmp.path / "New" / "P.luma", "P", 200, "id-123"));  // moved project
    CHECK(recent.Count() == 1);
    CHECK(recent.Entries().front().file == tmp.path / "New" / "P.luma");
}

TEST_CASE("Pinned entries sort first and survive eviction", "[recent]") {
    TempDir tmp;
    RecentProjects recent(tmp.path / "recent.json");
    recent.SetMaxEntries(2);
    recent.Register(Make(tmp.path / "Keep" / "K.luma", "Keep", 100));
    recent.SetPinned(tmp.path / "Keep" / "K.luma", true);
    recent.Register(Make(tmp.path / "B" / "B.luma", "B", 200));
    recent.Register(Make(tmp.path / "C" / "C.luma", "C", 300));  // would evict the oldest
    // Pinned "Keep" is not evicted even though it is the oldest.
    bool hasKeep = false;
    for (const auto& e : recent.Entries()) hasKeep = hasKeep || e.name == "Keep";
    CHECK(hasKeep);

    const auto view = recent.View(RecentSort::RecentFirst);
    CHECK(view.front().name == "Keep");  // pinned first
}

TEST_CASE("View sorts and filters without touching storage", "[recent]") {
    TempDir tmp;
    RecentProjects recent(tmp.path / "recent.json");
    recent.Register(Make(tmp.path / "Zebra" / "Z.luma", "Zebra", 100));
    recent.Register(Make(tmp.path / "Apple" / "A.luma", "Apple", 200));
    recent.Register(Make(tmp.path / "Mango" / "M.luma", "Mango", 150));

    auto byName = recent.View(RecentSort::NameAsc);
    REQUIRE(byName.size() == 3);
    CHECK(byName[0].name == "Apple");
    CHECK(byName[2].name == "Zebra");

    auto recentFirst = recent.View(RecentSort::RecentFirst);
    CHECK(recentFirst[0].name == "Apple");  // lastOpened 200

    auto filtered = recent.View(RecentSort::NameAsc, "an");  // "Mango"
    REQUIRE(filtered.size() == 1);
    CHECK(filtered[0].name == "Mango");

    CHECK(recent.Count() == 3);  // storage unchanged by View
}

TEST_CASE("Remove drops a recent entry without deleting files", "[recent]") {
    TempDir tmp;
    const fs::path file = tmp.path / "Proj" / "Proj.luma";
    fs::create_directories(file.parent_path());
    std::ofstream(file) << "{}";
    RecentProjects recent(tmp.path / "recent.json");
    recent.Register(Make(file, "Proj", 100));
    CHECK(recent.Remove(file));
    CHECK(recent.Count() == 0);
    CHECK(fs::exists(file));            // the project file is untouched
    CHECK_FALSE(recent.Remove(file));  // already gone
}

TEST_CASE("Missing projects are detected and can be relocated", "[recent]") {
    TempDir tmp;
    const fs::path moved = tmp.path / "There" / "P.luma";
    RecentProjects recent(tmp.path / "recent.json");
    recent.Register(Make(tmp.path / "Here" / "P.luma", "P", 100));
    CHECK_FALSE(recent.Entries().front().Exists());  // path does not exist

    fs::create_directories(moved.parent_path());
    std::ofstream(moved) << "{}";
    CHECK(recent.Relocate(tmp.path / "Here" / "P.luma", moved));
    CHECK(recent.Entries().front().Exists());
}

TEST_CASE("Recent list round-trips through its JSON store", "[recent]") {
    TempDir tmp;
    const fs::path store = tmp.path / "recent.json";
    {
        RecentProjects recent(store);
        recent.Register(Make(tmp.path / "A" / "A.luma", "A", 100, "id-a"));
        recent.Register(Make(tmp.path / "B" / "B.luma", "B", 200, "id-b"));
        recent.SetPinned(tmp.path / "A" / "A.luma", true);
        std::string err;
        REQUIRE(recent.Save(&err));
        REQUIRE(err.empty());
    }
    RecentProjects loaded(store);
    loaded.Load();
    REQUIRE(loaded.Count() == 2);
    bool pinnedA = false;
    for (const auto& e : loaded.Entries())
        if (e.name == "A") pinnedA = e.pinned;
    CHECK(pinnedA);
}

TEST_CASE("A corrupt recent-projects file loads as an empty list", "[recent]") {
    TempDir tmp;
    const fs::path store = tmp.path / "recent.json";
    std::ofstream(store) << "{ this is not valid json ";
    RecentProjects recent(store);
    recent.Load();  // must not throw
    CHECK(recent.Count() == 0);
}
