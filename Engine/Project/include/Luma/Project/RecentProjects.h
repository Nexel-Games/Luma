#pragma once

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "Luma/Core/Types.h"

// Recent-projects list for the Project Browser: a small, persisted record of the
// projects a user has opened, with pinning, search, sorting and missing-project
// detection. Stored as a JSON file (by default under %LOCALAPPDATA%/LumaEngine).
// Removing an entry never touches the project's files on disk.

namespace Luma {

struct RecentProject {
    std::filesystem::path file;   // absolute path to the <Name>.luma descriptor
    std::string name;             // display name (from the descriptor)
    std::string id;               // stable project identifier (may be empty)
    std::string engineVersion;    // engine version recorded in the descriptor
    i64 lastOpened = 0;           // Unix epoch seconds of the last open (0 = unknown)
    bool pinned = false;

    // True when the descriptor file still exists on disk (a moved/deleted project
    // reads false — the browser shows it as unavailable).
    bool Exists() const;
};

enum class RecentSort : u8 {
    RecentFirst,  // most recently opened first (default)
    OldestFirst,
    NameAsc,
    NameDesc,
    EngineVersion,
};

class RecentProjects {
public:
    // `storeFile` is the JSON file the list persists to. Load() reads it (missing
    // or corrupt files start an empty list without throwing).
    explicit RecentProjects(std::filesystem::path storeFile);

    void Load();
    bool Save(std::string* error = nullptr) const;

    // Adds or updates a project: an existing entry (matched by normalized path,
    // else by non-empty id) is refreshed in place and moved to most-recent;
    // otherwise a new entry is prepended. Pinned entries are never evicted by the
    // size cap. Does not persist — call Save().
    void Register(const RecentProject& entry);
    // Removes the entry for `file` from the list (not from disk). False if absent.
    bool Remove(const std::filesystem::path& file);
    bool SetPinned(const std::filesystem::path& file, bool pinned);
    // Points an entry at a new path after the project directory moved, keeping its
    // id and pin. False if `oldFile` is not listed.
    bool Relocate(const std::filesystem::path& oldFile, const std::filesystem::path& newFile);

    // Storage order (most-recent first), unsorted/unfiltered.
    const std::vector<RecentProject>& Entries() const { return m_entries; }
    usize Count() const { return m_entries.size(); }

    // Pinned entries first, then ordered by `sort`; when `search` is non-empty,
    // only entries whose name or path contain it (case-insensitively) are kept.
    std::vector<RecentProject> View(RecentSort sort, std::string_view search = {}) const;

    void SetMaxEntries(usize n) { m_maxEntries = n == 0 ? 1 : n; }
    usize MaxEntries() const { return m_maxEntries; }

private:
    void EvictOverflow();

    std::filesystem::path m_store;
    std::vector<RecentProject> m_entries;  // most-recent first
    usize m_maxEntries = 50;
};

// Absolute, lexically-normalized path for de-duplication (drive letter lowered).
std::filesystem::path NormalizeProjectPath(const std::filesystem::path& p);

}  // namespace Luma
