#include "Luma/Project/RecentProjects.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iterator>
#include <system_error>

#include "Luma/Core/Log.h"
#include "Luma/Serialization/Json.h"
#include "Luma/Serialization/SerialValue.h"

namespace Luma {
namespace fs = std::filesystem;

namespace {

std::string LowerCopy(std::string_view s) {
    std::string out(s);
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

bool ContainsCI(std::string_view haystack, std::string_view needle) {
    if (needle.empty()) return true;
    const std::string h = LowerCopy(haystack);
    const std::string n = LowerCopy(needle);
    return h.find(n) != std::string::npos;
}

}  // namespace

bool RecentProject::Exists() const {
    std::error_code ec;
    return fs::is_regular_file(file, ec);
}

fs::path NormalizeProjectPath(const fs::path& p) {
    std::error_code ec;
    fs::path abs = fs::absolute(p, ec);
    if (ec) abs = p;
    abs = abs.lexically_normal();
    // On Windows the drive letter's case is irrelevant; normalize it so two forms
    // of the same path de-duplicate.
    std::string s = abs.string();
    if (s.size() >= 2 && s[1] == ':')
        s[0] = static_cast<char>(std::tolower(static_cast<unsigned char>(s[0])));
    return fs::path(s);
}

RecentProjects::RecentProjects(fs::path storeFile) : m_store(std::move(storeFile)) {}

void RecentProjects::Load() {
    m_entries.clear();
    std::error_code ec;
    if (!fs::exists(m_store, ec)) return;
    std::ifstream in(m_store, std::ios::binary);
    if (!in) return;
    std::string contents((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::string parseError;
    auto doc = ParseJson(contents, &parseError);
    if (!doc) {
        LUMA_LOG_WARN("Project", "recent-projects file is corrupt ({}); starting empty",
                      parseError);
        return;
    }
    // Accept either a bare array or an object with a "projects" array.
    const SerialValue* arr = doc->IsArray() ? &*doc : doc->Find("projects");
    if (!arr || !arr->IsArray()) return;
    for (const SerialValue& e : arr->Elements()) {
        if (!e.IsObject()) continue;
        RecentProject rp;
        if (const SerialValue* v = e.Find("file"); v && v->IsString()) rp.file = v->AsString();
        if (const SerialValue* v = e.Find("name"); v && v->IsString()) rp.name = v->AsString();
        if (const SerialValue* v = e.Find("id"); v && v->IsString()) rp.id = v->AsString();
        if (const SerialValue* v = e.Find("engineVersion"); v && v->IsString())
            rp.engineVersion = v->AsString();
        if (const SerialValue* v = e.Find("lastOpened"); v && v->IsNumber())
            rp.lastOpened = v->AsInt();
        if (const SerialValue* v = e.Find("pinned"); v && v->IsBool()) rp.pinned = v->AsBool();
        if (rp.file.empty()) continue;
        m_entries.push_back(std::move(rp));
    }
}

bool RecentProjects::Save(std::string* error) const {
    std::error_code ec;
    if (!m_store.parent_path().empty()) fs::create_directories(m_store.parent_path(), ec);
    SerialValue arr = SerialValue::MakeArray();
    for (const RecentProject& rp : m_entries) {
        SerialValue e = SerialValue::MakeObject();
        e["file"] = rp.file.string();
        e["name"] = rp.name;
        e["id"] = rp.id;
        e["engineVersion"] = rp.engineVersion;
        e["lastOpened"] = rp.lastOpened;
        e["pinned"] = rp.pinned;
        arr.PushBack(std::move(e));
    }
    SerialValue doc = SerialValue::MakeObject();
    doc["version"] = 1;
    doc["projects"] = std::move(arr);
    // Atomic write: temp file + rename.
    const fs::path temp = m_store.string() + ".tmp";
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        if (!out || !(out << WriteJson(doc, true))) {
            if (error) *error = "failed to write " + temp.string();
            return false;
        }
    }
    fs::rename(temp, m_store, ec);
    if (ec) {
        fs::remove(temp, ec);
        if (error) *error = "failed to replace " + m_store.string();
        return false;
    }
    return true;
}

void RecentProjects::Register(const RecentProject& entry) {
    const fs::path key = NormalizeProjectPath(entry.file);
    auto match = [&](const RecentProject& e) {
        if (NormalizeProjectPath(e.file) == key) return true;
        return !entry.id.empty() && e.id == entry.id;
    };
    const auto it = std::find_if(m_entries.begin(), m_entries.end(), match);
    RecentProject updated = entry;
    if (it != m_entries.end()) {
        updated.pinned = it->pinned || entry.pinned;  // keep an existing pin
        m_entries.erase(it);
    }
    m_entries.insert(m_entries.begin(), std::move(updated));  // most-recent first
    EvictOverflow();
}

bool RecentProjects::Remove(const fs::path& file) {
    const fs::path key = NormalizeProjectPath(file);
    const auto it = std::remove_if(m_entries.begin(), m_entries.end(), [&](const RecentProject& e) {
        return NormalizeProjectPath(e.file) == key;
    });
    if (it == m_entries.end()) return false;
    m_entries.erase(it, m_entries.end());
    return true;
}

bool RecentProjects::SetPinned(const fs::path& file, bool pinned) {
    const fs::path key = NormalizeProjectPath(file);
    for (RecentProject& e : m_entries) {
        if (NormalizeProjectPath(e.file) == key) {
            e.pinned = pinned;
            return true;
        }
    }
    return false;
}

bool RecentProjects::Relocate(const fs::path& oldFile, const fs::path& newFile) {
    const fs::path key = NormalizeProjectPath(oldFile);
    for (RecentProject& e : m_entries) {
        if (NormalizeProjectPath(e.file) == key) {
            e.file = fs::absolute(newFile);
            return true;
        }
    }
    return false;
}

void RecentProjects::EvictOverflow() {
    if (m_entries.size() <= m_maxEntries) return;
    // Drop the oldest unpinned entries (from the back) until within the cap.
    for (auto it = m_entries.end(); it != m_entries.begin() && m_entries.size() > m_maxEntries;) {
        --it;
        if (!it->pinned) {
            it = m_entries.erase(it);
        }
    }
}

std::vector<RecentProject> RecentProjects::View(RecentSort sort, std::string_view search) const {
    std::vector<RecentProject> out;
    out.reserve(m_entries.size());
    for (const RecentProject& e : m_entries) {
        if (ContainsCI(e.name, search) || ContainsCI(e.file.string(), search)) out.push_back(e);
    }
    auto less = [sort](const RecentProject& a, const RecentProject& b) {
        switch (sort) {
            case RecentSort::RecentFirst:   return a.lastOpened > b.lastOpened;
            case RecentSort::OldestFirst:   return a.lastOpened < b.lastOpened;
            case RecentSort::NameAsc:       return LowerCopy(a.name) < LowerCopy(b.name);
            case RecentSort::NameDesc:      return LowerCopy(a.name) > LowerCopy(b.name);
            case RecentSort::EngineVersion: return a.engineVersion > b.engineVersion;
        }
        return false;
    };
    // Pinned first, then by the chosen order (stable so ties keep storage order).
    std::stable_sort(out.begin(), out.end(), [&](const RecentProject& a, const RecentProject& b) {
        if (a.pinned != b.pinned) return a.pinned;
        return less(a, b);
    });
    return out;
}

}  // namespace Luma
