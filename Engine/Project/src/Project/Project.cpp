#include "Luma/Project/Project.h"

#include <array>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <random>
#include <system_error>

#include "Luma/Core/Config.h"
#include "Luma/Core/Log.h"
#include "Luma/Core/Version.h"
#include "Luma/Serialization/Json.h"

namespace Luma {
namespace fs = std::filesystem;

const char* ToString(GameTemplate tmpl) {
    switch (tmpl) {
        case GameTemplate::Empty:       return "Empty";
        case GameTemplate::FirstPerson: return "FirstPerson";
        case GameTemplate::ThirdPerson: return "ThirdPerson";
        case GameTemplate::TopDown:     return "TopDown";
    }
    return "Empty";
}

GameTemplate GameTemplateFromString(std::string_view text,
                                    GameTemplate fallback) {
    if (text == "Empty") return GameTemplate::Empty;
    if (text == "FirstPerson") return GameTemplate::FirstPerson;
    if (text == "ThirdPerson") return GameTemplate::ThirdPerson;
    if (text == "TopDown") return GameTemplate::TopDown;
    return fallback;
}

namespace {
// Reserved Windows device names: invalid as a file/folder name on their own or
// before an extension, case-insensitively.
bool IsReservedDeviceName(std::string_view name) {
    // The stem (text before the first dot) is what Windows reserves.
    std::string stem(name.substr(0, name.find('.')));
    for (char& c : stem) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    static const std::array<std::string_view, 22> kReserved = {
        "CON", "PRN", "AUX", "NUL", "COM1", "COM2", "COM3", "COM4", "COM5",
        "COM6", "COM7", "COM8", "COM9", "LPT1", "LPT2", "LPT3", "LPT4", "LPT5",
        "LPT6", "LPT7", "LPT8", "LPT9"};
    for (std::string_view r : kReserved)
        if (stem == r) return true;
    return false;
}
}  // namespace

bool IsValidProjectName(std::string_view name) {
    if (name.empty() || name.size() > 128) return false;
    for (char c : name) {
        switch (c) {
            case '/':
            case '\\':
            case ':':
            case '*':
            case '?':
            case '"':
            case '<':
            case '>':
            case '|':
                return false;
            default:
                // Control characters are illegal in filenames.
                if (static_cast<unsigned char>(c) < 0x20) return false;
                break;
        }
    }
    // No leading/trailing spaces or dots (Windows-hostile).
    if (name.front() == ' ' || name.back() == ' ' || name.back() == '.') {
        return false;
    }
    if (IsReservedDeviceName(name)) return false;
    return true;
}

std::string GenerateProjectId() {
    // UUID v4 (random). Not cryptographic — just a stable unique project id.
    std::random_device rd;
    std::mt19937_64 gen(((static_cast<u64>(rd()) << 32) ^ rd()) ^
                        std::chrono::steady_clock::now().time_since_epoch().count());
    std::uniform_int_distribution<u32> dist(0, 0xFFFFFFFFu);
    u8 b[16];
    for (int i = 0; i < 16; i += 4) {
        const u32 v = dist(gen);
        b[i] = static_cast<u8>(v);
        b[i + 1] = static_cast<u8>(v >> 8);
        b[i + 2] = static_cast<u8>(v >> 16);
        b[i + 3] = static_cast<u8>(v >> 24);
    }
    b[6] = static_cast<u8>((b[6] & 0x0F) | 0x40);  // version 4
    b[8] = static_cast<u8>((b[8] & 0x3F) | 0x80);  // variant
    char out[37];
    std::snprintf(out, sizeof(out),
                  "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
                  b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7], b[8], b[9], b[10], b[11],
                  b[12], b[13], b[14], b[15]);
    return std::string(out);
}

namespace {

std::string CurrentEngineVersionString() {
    return EngineVersion().ToString();
}

void SetError(std::string* out, std::string message) {
    LUMA_LOG_ERROR("Project", "{}", message);
    if (out) *out = std::move(message);
}

// True when `text` looks like a JSON object (first non-whitespace char '{').
bool LooksLikeJson(std::string_view text) {
    for (char c : text) {
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r') continue;
        return c == '{';
    }
    return false;
}

constexpr std::string_view kReservedKeys[] = {"fileVersion", "name", "engineVersion",
                                              "template", "startupScene", "id"};

// Reads an optional string field; false (with *error) when present but not a string.
bool ReadString(const SerialValue& doc, std::string_view key, std::string& out,
                const fs::path& file, std::string* error) {
    const SerialValue* v = doc.Find(key);
    if (!v) return true;
    if (!v->IsString()) {
        SetError(error, file.string() + ": field '" + std::string(key) + "' must be a string");
        return false;
    }
    out = v->AsString();
    return true;
}

// Applies a shipped template content folder to a freshly created project:
// copies its Assets/ (and Config/, if present) into `projectRoot` and reads the
// startup scene (project-relative) from template.json. Returns false with
// *error on a copy failure; a missing template.json or missing startupScene is
// not an error (the caller keeps the default startup scene). `outStartupScene`
// is set only when the manifest names one.
bool MaterializeTemplate(const fs::path& templateDir, const fs::path& projectRoot,
                         std::string& outStartupScene, std::string* error) {
    std::error_code ec;
    if (!fs::is_directory(templateDir, ec)) {
        SetError(error, "template content folder not found: " + templateDir.string());
        return false;
    }

    // Copy Assets/ and Config/ (both optional) into the project, merging with the
    // directories Create already made and overwriting any name clash.
    const auto copyOpts = fs::copy_options::recursive | fs::copy_options::overwrite_existing;
    for (const char* sub : {"Assets", "Config"}) {
        const fs::path src = templateDir / sub;
        if (!fs::is_directory(src, ec)) continue;
        fs::copy(src, projectRoot / sub, copyOpts, ec);
        if (ec) {
            SetError(error, "failed to copy template " + std::string(sub) + " from " +
                                src.string() + ": " + ec.message());
            return false;
        }
    }

    // Read the startup scene from template.json (best effort; absence is fine).
    const fs::path manifest = templateDir / "template.json";
    std::ifstream in(manifest, std::ios::binary);
    if (in) {
        std::string contents((std::istreambuf_iterator<char>(in)),
                             std::istreambuf_iterator<char>());
        std::string parseError;
        auto doc = ParseJson(contents, &parseError);
        if (doc && doc->IsObject()) {
            if (const SerialValue* s = doc->Find("startupScene");
                s && s->IsString() && !s->AsString().empty()) {
                outStartupScene = s->AsString();
            }
        } else {
            LUMA_LOG_WARN("Project", "{}: ignoring invalid template manifest: {}",
                          manifest.string(), parseError);
        }
    }
    return true;
}

// Moves a version-1 JSON key to its version-2 name (keeping its position).
void RenameKey(SerialValue& doc, std::string_view from, std::string_view to) {
    const SerialValue* old = doc.Find(from);
    if (!old) return;
    SerialValue rebuilt = SerialValue::MakeObject();
    for (const auto& [key, value] : doc.Members()) {
        if (key == from) {
            if (!doc.Contains(to)) rebuilt[to] = value;
        } else {
            rebuilt[key] = value;
        }
    }
    doc = std::move(rebuilt);
}

}  // namespace

std::optional<Project> Project::Create(const ProjectDesc& desc,
                                       std::string* outError) {
    if (!IsValidProjectName(desc.name)) {
        SetError(outError, "invalid project name: '" + desc.name + "'");
        return std::nullopt;
    }
    if (desc.parentDirectory.empty()) {
        SetError(outError, "no parent directory specified");
        return std::nullopt;
    }

    std::error_code ec;
    fs::path root = desc.parentDirectory / desc.name;
    fs::path lumaFile = root / (desc.name + kExtension);

    if (fs::exists(lumaFile)) {
        SetError(outError, "a project already exists at " + lumaFile.string());
        return std::nullopt;
    }
    // Remember whether the project folder already existed: on failure we only
    // remove directories this operation created, never pre-existing user files.
    const bool rootExisted = fs::exists(root, ec);
    auto cleanup = [&] {
        if (!rootExisted) {
            std::error_code rmEc;
            fs::remove_all(root, rmEc);
        }
    };

    for (const char* sub : {"", "Assets", "Assets/Scenes", "Assets/Source",
                           "Assets/Scripts", "Assets/Scripts/Python", "Config", "Intermediate"}) {
        fs::create_directories(root / sub, ec);
        if (ec) {
            SetError(outError, "failed to create " + (root / sub).string() +
                                   ": " + ec.message());
            cleanup();
            return std::nullopt;
        }
    }

    // Default startup scene path, stored project-relative with forward slashes.
    std::string startupScene = std::string("Assets/Scenes/Main") + kSceneExtension;

    // Apply the selected template's shipped content (scene + gameplay assets),
    // when the caller resolved one and the user asked for starter content.
    if (desc.generateContent && !desc.templateContentDir.empty()) {
        std::string manifestScene;
        std::string templateError;
        if (!MaterializeTemplate(desc.templateContentDir, root, manifestScene,
                                 &templateError)) {
            SetError(outError, "failed to apply template content: " + templateError);
            cleanup();
            return std::nullopt;
        }
        if (!manifestScene.empty()) startupScene = manifestScene;
    }

    Project created;
    created.m_projectFile = fs::absolute(lumaFile, ec);
    created.m_name = desc.name;
    created.m_engineVersion = CurrentEngineVersionString();
    created.m_template = desc.gameTemplate;
    created.m_id = GenerateProjectId();
    created.m_startupScene = startupScene;
    if (!created.Save(outError)) {
        cleanup();
        return std::nullopt;
    }

    LUMA_LOG_INFO("Project", "created project '{}' ({}) at {} [id {}]", desc.name,
                  ToString(desc.gameTemplate), root.string(), created.m_id);
    return Load(lumaFile, outError);
}

std::optional<Project> Project::Load(const fs::path& lumaFile,
                                     std::string* outError) {
    std::error_code ec;
    if (!fs::exists(lumaFile, ec)) {
        SetError(outError, "project file not found: " + lumaFile.string());
        return std::nullopt;
    }

    Project project;
    project.m_projectFile = fs::absolute(lumaFile, ec);
    const std::string nameFallback = lumaFile.stem().string();

    std::ifstream in(lumaFile, std::ios::binary);
    if (!in) {
        SetError(outError, "failed to read project file: " + lumaFile.string());
        return std::nullopt;
    }
    std::string contents((std::istreambuf_iterator<char>(in)),
                         std::istreambuf_iterator<char>());

    if (!LooksLikeJson(contents)) {
        // Legacy INI descriptor: converted to a version-2 document in memory.
        Config config;
        if (!config.LoadFromFile(lumaFile.string())) {
            SetError(outError, "failed to read project file: " + lumaFile.string());
            return std::nullopt;
        }
        project.m_name = config.GetString("Project.name", nameFallback);
        project.m_engineVersion = config.GetString("Project.engine_version", "0.0.0");
        project.m_template = GameTemplateFromString(config.GetString("Project.template", "Empty"));
        project.m_startupScene = config.GetString("Project.startup_scene", "");
        project.m_id = GenerateProjectId();  // legacy INI projects had no id
        LUMA_LOG_INFO("Project", "loaded project '{}' (engine {}, template {}, INI descriptor)",
                      project.m_name, project.m_engineVersion, ToString(project.m_template));
        return project;
    }

    std::string parseError;
    auto doc = ParseJson(contents, &parseError);
    if (!doc || !doc->IsObject()) {
        SetError(outError, lumaFile.string() + ": invalid project file: " +
                               (doc ? std::string("not a JSON object") : parseError));
        return std::nullopt;
    }

    i64 version = 1;  // the first JSON form had no fileVersion
    if (const SerialValue* v = doc->Find("fileVersion")) {
        if (!v->IsInt() || v->AsInt() < 1) {
            SetError(outError, lumaFile.string() + ": field 'fileVersion' must be a positive "
                                                   "integer");
            return std::nullopt;
        }
        version = v->AsInt();
    }
    if (version > kFileVersion) {
        SetError(outError, lumaFile.string() + ": project file version " +
                               std::to_string(version) + " is newer than this engine supports (" +
                               std::to_string(kFileVersion) + "); update the engine to open it");
        return std::nullopt;
    }
    if (version == 1) {
        // 1 -> 2: projectName -> name, defaultScene -> startupScene.
        RenameKey(*doc, "projectName", "name");
        RenameKey(*doc, "defaultScene", "startupScene");
    }

    project.m_name = nameFallback;
    std::string templateName = ToString(GameTemplate::Empty);
    if (!ReadString(*doc, "name", project.m_name, lumaFile, outError) ||
        !ReadString(*doc, "engineVersion", project.m_engineVersion, lumaFile, outError) ||
        !ReadString(*doc, "template", templateName, lumaFile, outError) ||
        !ReadString(*doc, "id", project.m_id, lumaFile, outError) ||
        !ReadString(*doc, "startupScene", project.m_startupScene, lumaFile, outError)) {
        return std::nullopt;
    }
    if (project.m_name.empty()) project.m_name = nameFallback;
    if (project.m_id.empty()) project.m_id = GenerateProjectId();  // assign once for pre-id projects
    project.m_template = GameTemplateFromString(templateName);
    project.m_document = std::move(*doc);
    LUMA_LOG_INFO("Project", "loaded project '{}' (engine {}, template {})", project.m_name,
                  project.m_engineVersion, ToString(project.m_template));
    return project;
}

bool Project::IsReservedKey(std::string_view key) {
    for (std::string_view k : kReservedKeys) {
        if (k == key) return true;
    }
    return false;
}

const SerialValue* Project::Find(std::string_view key) const { return m_document.Find(key); }

bool Project::Set(std::string_view key, SerialValue value, std::string* error) {
    if (key.empty()) {
        SetError(error, "project section rejected: the key is empty");
        return false;
    }
    if (IsReservedKey(key)) {
        SetError(error, "project section '" + std::string(key) +
                            "' is reserved; use the Project API to change it");
        return false;
    }
    m_document[key] = std::move(value);
    return true;
}

void Project::SetStartupScene(std::string path) { m_startupScene = std::move(path); }

bool Project::SetDisplayName(std::string name, std::string* error) {
    if (!IsValidProjectName(name)) {
        SetError(error, "invalid project name: '" + name + "'");
        return false;
    }
    m_name = std::move(name);  // identifier, file and directory are unchanged
    return true;
}

SerialValue Project::Document() const {
    // The refreshed value of a reserved key (from the live fields).
    auto reserved = [&](std::string_view k) -> SerialValue {
        if (k == "fileVersion") return SerialValue{kFileVersion};
        if (k == "name") return SerialValue{m_name};
        if (k == "engineVersion") return SerialValue{m_engineVersion};
        if (k == "template") return SerialValue{std::string(ToString(m_template))};
        if (k == "startupScene") return SerialValue{m_startupScene};
        if (k == "id") return SerialValue{m_id};
        return SerialValue{};
    };
    // Keep every loaded key in its original position (reserved values refreshed,
    // unknown sections untouched), then append any reserved key the document did
    // not already have — so a freshly-assigned id never reorders unknown keys.
    SerialValue out = SerialValue::MakeObject();
    for (const auto& [key, value] : m_document.Members()) {
        out[key] = IsReservedKey(key) ? reserved(key) : value;
    }
    for (std::string_view k : kReservedKeys) {
        if (!out.Contains(k)) out[k] = reserved(k);
    }
    return out;
}

bool Project::IsWritable() const {
    std::error_code ec;
    const fs::file_status st = fs::status(m_projectFile, ec);
    if (ec || !fs::exists(st)) return false;
    return (st.permissions() & fs::perms::owner_write) != fs::perms::none;
}

bool Project::Save(std::string* outError) const {
    std::error_code ec;
    if (fs::exists(m_projectFile, ec) && !IsWritable()) {
        SetError(outError, "project file is read-only: " + m_projectFile.string());
        return false;
    }
    const fs::path temp = m_projectFile.string() + ".tmp";
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        if (!out || !(out << WriteJson(Document(), true))) {
            SetError(outError, "failed to write " + temp.string());
            return false;
        }
    }
    fs::rename(temp, m_projectFile, ec);
    if (ec) {
        fs::remove(temp, ec);
        SetError(outError, "failed to replace " + m_projectFile.string());
        return false;
    }
    return true;
}

std::optional<Project> DuplicateProject(const fs::path& sourceLumaFile,
                                        const std::string& newName,
                                        const fs::path& destParent,
                                        std::string* outError) {
    if (!IsValidProjectName(newName)) {
        SetError(outError, "invalid project name: '" + newName + "'");
        return std::nullopt;
    }
    std::error_code ec;
    if (!fs::exists(sourceLumaFile, ec)) {
        SetError(outError, "source project not found: " + sourceLumaFile.string());
        return std::nullopt;
    }
    const fs::path sourceRoot = fs::absolute(sourceLumaFile, ec).parent_path();
    const fs::path destRoot = destParent / newName;
    const fs::path destLuma = destRoot / (newName + Project::kExtension);
    if (fs::exists(destRoot, ec)) {
        SetError(outError, "a directory already exists at " + destRoot.string());
        return std::nullopt;
    }

    // Copy the source tree, skipping the regenerable cache (Intermediate/) and any
    // stray .tmp descriptor. A partial copy is removed on failure.
    fs::create_directories(destRoot, ec);
    if (ec) {
        SetError(outError, "failed to create " + destRoot.string() + ": " + ec.message());
        return std::nullopt;
    }
    auto fail = [&](std::string msg) -> std::optional<Project> {
        std::error_code rmEc;
        fs::remove_all(destRoot, rmEc);
        SetError(outError, std::move(msg));
        return std::nullopt;
    };
    const fs::path sourceIntermediate = sourceRoot / "Intermediate";
    for (auto it = fs::recursive_directory_iterator(sourceRoot, ec);
         !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        const fs::path& src = it->path();
        // Skip the cache directory entirely.
        if (src == sourceIntermediate) {
            it.disable_recursion_pending();
            continue;
        }
        const fs::path rel = fs::relative(src, sourceRoot, ec);
        if (ec) return fail("failed to map " + src.string());
        const fs::path dst = destRoot / rel;
        std::error_code copyEc;
        if (it->is_directory()) {
            fs::create_directories(dst, copyEc);
        } else {
            // Rename the descriptor file to <newName>.luma; copy everything else.
            if (src.extension() == Project::kExtension &&
                src.parent_path() == sourceRoot) {
                continue;  // the descriptor is written fresh below
            }
            if (src.extension() == ".tmp") continue;
            fs::create_directories(dst.parent_path(), copyEc);
            fs::copy_file(src, dst, fs::copy_options::overwrite_existing, copyEc);
        }
        if (copyEc) return fail("failed to copy " + src.string() + ": " + copyEc.message());
    }

    // Load the source descriptor, give the copy a new identity + name, and write
    // it as the new project's .luma (preserving any unknown sections / plugins).
    std::optional<Project> source = Project::Load(sourceLumaFile, outError);
    if (!source) return fail(outError && !outError->empty() ? *outError
                                                            : "failed to read source project");
    SerialValue doc = source->Document();  // every section, in order
    doc["name"] = newName;
    doc["id"] = GenerateProjectId();       // a duplicate is a new, independent project
    {
        std::ofstream out(destLuma, std::ios::binary | std::ios::trunc);
        if (!out || !(out << WriteJson(doc, true)))
            return fail("failed to write " + destLuma.string());
    }

    // Validate the duplicate by loading it back before returning it.
    std::optional<Project> loaded = Project::Load(destLuma, outError);
    if (!loaded) return fail(outError && !outError->empty() ? *outError
                                                           : "the duplicated project did not validate");
    LUMA_LOG_INFO("Project", "duplicated project as '{}' at {} [id {}]", newName,
                  destRoot.string(), loaded->Id());
    return loaded;
}

std::vector<fs::path> DiscoverProjects(const fs::path& searchRoot) {
    std::vector<fs::path> found;
    std::error_code ec;
    if (!fs::is_directory(searchRoot, ec)) return found;

    for (const auto& entry : fs::directory_iterator(searchRoot, ec)) {
        if (ec) break;
        if (!entry.is_directory()) continue;
        for (const auto& child :
             fs::directory_iterator(entry.path(), ec)) {
            if (child.is_regular_file() &&
                child.path().extension() == Project::kExtension) {
                found.push_back(child.path());
                break;
            }
        }
    }
    return found;
}

}  // namespace Luma
