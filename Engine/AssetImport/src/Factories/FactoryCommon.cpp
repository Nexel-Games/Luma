#include "Luma/AssetImport/Factories/FactoryCommon.h"

#include "Luma/Asset/AssetId.h"
#include "Luma/Asset/AssetTypeRegistry.h"
#include "Luma/Core/Log.h"
#include "Luma/AssetImport/Factories/AnimationFactory.h"
#include "Luma/AssetImport/Factories/MaterialFactory.h"
#include "Luma/AssetImport/Factories/MeshFactory.h"
#include "Luma/AssetImport/Factories/SkeletalFactory.h"
#include "Luma/AssetImport/Factories/SoundFactory.h"
#include "Luma/AssetImport/Factories/TextureFactory.h"
#include "Luma/AssetImport/ImportMetadata.h"
#include "Luma/AssetImport/SourceWatch.h"
#include "Luma/Serialization/Json.h"

#include <fstream>
#include <vector>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace Luma::Import {
namespace {

FactoryResult Failed(std::string error) {
    FactoryResult result;
    result.error = std::move(error);
    return result;
}

const ImportNode* NodeAt(const ImportScene& scene, NodeId id) {
    if (id >= scene.nodes.size()) {
        return nullptr;
    }
    return &scene.nodes[id];
}

std::string TextureExtension(const ImportNode& node) {
    std::string ext = node.textureEmbedded.empty() ? node.textureFile.extension().string() : node.textureEmbeddedExt;
    if (!ext.empty() && ext.front() != '.') {
        ext.insert(ext.begin(), '.');
    }
    for (char& c : ext) {
        if (c >= 'A' && c <= 'Z') {
            c = static_cast<char>(c - 'A' + 'a');
        }
    }
    if (ext.empty() || ext == ".psd") {
        return ".png";
    }
    return ext;
}

}  // namespace

bool ImportCancelled(const FactoryContext& context) {
    return context.cancelled && context.cancelled();
}

std::filesystem::path ImportTempPath(const std::filesystem::path& dest) {
    return std::filesystem::path(dest.string() + ".tmp");
}

bool ReplaceFileAtomic(const std::filesystem::path& from, const std::filesystem::path& to, std::string* err) {
    std::error_code error;
    std::filesystem::create_directories(to.parent_path(), error);
    if (MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING) != 0) {
        return true;
    }
    std::filesystem::remove(from, error);
    if (err != nullptr) {
        *err = "Could not replace '" + to.string() + "'";
    }
    return false;
}

bool WriteFileAtomic(const std::filesystem::path& dest, const void* data, std::size_t size, std::string* err) {
    const std::filesystem::path temp = ImportTempPath(dest);
    std::error_code error;
    std::filesystem::create_directories(dest.parent_path(), error);
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        if (!out) {
            if (err != nullptr) {
                *err = "Could not write '" + temp.string() + "'";
            }
            return false;
        }
        if (size > 0) {
            out.write(static_cast<const char*>(data), static_cast<std::streamsize>(size));
        }
        if (!out) {
            std::filesystem::remove(temp, error);
            if (err != nullptr) {
                *err = "Could not write '" + temp.string() + "'";
            }
            return false;
        }
    }
    return ReplaceFileAtomic(temp, dest, err);
}

std::string VirtualPathFor(const FactoryContext& context, const std::filesystem::path& file) {
    if (const auto path = context.paths.ToVirtual(file)) {
        return *path;
    }
    return {};
}

std::filesystem::path PlannedAssetFile(const FactoryContext& context, const AssetRequest& request,
                                       const ImportNode& node) {
    const bool subfolders = context.settings.Common().GetBool("subfolders");
    std::filesystem::path dest = request.destFile.parent_path();
    if (subfolders) {
        dest = dest.parent_path();
    }
    const SettingsBlock& common = context.settings.Common();
    switch (node.kind) {
        case NodeKind::Mesh:
            return PlannedFile(dest, subfolders, SubfolderFor(common, AssetType::Mesh),
                               PrefixedName(common.GetString("prefixMesh"), node.name), ".lmesh");
        case NodeKind::SkeletalMesh:
            return PlannedFile(dest, subfolders, SubfolderFor(common, AssetType::SkeletalMesh),
                               PrefixedName("SK_", node.name), ".lskmesh");
        case NodeKind::Skeleton:
            return PlannedFile(dest, subfolders, SubfolderFor(common, AssetType::Skeleton),
                               PrefixedName("SKEL_", node.name), ".lskeleton");
        case NodeKind::AnimationClip:
            return PlannedFile(dest, subfolders, SubfolderFor(common, AssetType::AnimationClip),
                               PrefixedName(common.GetString("prefixAnimation"), node.name), ".lanim");
        case NodeKind::Material:
            return PlannedFile(dest, subfolders, SubfolderFor(common, AssetType::Material),
                               PrefixedName(common.GetString("prefixMaterial"), node.name), ".lmat");
        case NodeKind::Texture:
            return PlannedFile(dest, subfolders, SubfolderFor(common, AssetType::Texture),
                               PrefixedName(common.GetString("prefixTexture"), node.name), TextureExtension(node));
        case NodeKind::Sound: {
            std::string ext = node.sourceFile.extension().string();
            for (char& c : ext) {
                if (c >= 'A' && c <= 'Z') {
                    c = static_cast<char>(c - 'A' + 'a');
                }
            }
            if (ext.empty()) {
                ext = ".wav";
            }
            return PlannedFile(dest, subfolders, SubfolderFor(common, AssetType::Sound), PrefixedName(common.GetString("prefixSound"), node.name),
                               ext);
        }
        case NodeKind::File:
            break;
    }
    return request.destFile;
}

FactoryResult FinishAsset(const FactoryContext& context, const AssetRequest& request,
                          const std::filesystem::path& file, const ImportNode* node, std::string importer,
                          SerialValue settings) {
    if (ImportCancelled(context)) {
        std::error_code error;
        std::filesystem::remove(file, error);
        std::filesystem::remove(ImportTempPath(file), error);
        return Failed("Import was cancelled");
    }

    ImportMetadata meta;
    meta.guid = MakeAssetIdFromKey(std::filesystem::absolute(file).string());
    if (const auto existing = ReadMetadata(file)) {
        if (existing->guid.IsValid()) {
            meta.guid = existing->guid;
        }
        meta.placement = existing->placement;  // the asset's placement survives a reimport
    }
    meta.type = request.type;
    meta.importer = std::move(importer);
    meta.importerVersion = 1;
    meta.settings = std::move(settings);
    if (node != nullptr) {
        meta.sourceFile = node->sourceFile.string();
        meta.sourceHash = HashFileCached(node->sourceFile);
        meta.sourceNodeName = node->name;
        std::error_code error;
        const auto stamp = std::filesystem::last_write_time(node->sourceFile, error);
        if (!error) {
            meta.sourceMtime = static_cast<i64>(stamp.time_since_epoch().count());
        }
        const auto size = std::filesystem::file_size(node->sourceFile, error);
        if (!error) {
            meta.sourceSize = static_cast<i64>(size);
        }
    }

    SerialValue root = SerialValue::MakeObject();
    root["guid"] = ToString(meta.guid);
    root["type"] = AssetTypeName(meta.type);
    root["sourceFile"] = meta.sourceFile;
    root["sourceHash"] = meta.sourceHash;
    root["sourceMtime"] = meta.sourceMtime;
    root["sourceSize"] = meta.sourceSize;
    root["importer"] = meta.importer;
    root["importerVersion"] = static_cast<i64>(meta.importerVersion);
    root["sourceNodeName"] = meta.sourceNodeName;
    root["settings"] = meta.settings;
    if (!meta.placement.IsIdentity()) root["placement"] = WritePlacement(meta.placement);

    const std::string json = WriteJson(root, true);
    std::string error;
    if (!WriteFileAtomic(MetadataPathFor(file), json.data(), json.size(), &error)) {
        return Failed(error.empty() ? "Could not write metadata" : error);
    }

    FactoryResult result;
    result.ok = true;
    result.file = file;
    return result;
}

FactoryResult CreateAsset(const AssetRequest& request, const FactoryContext& context) {
    if (ImportCancelled(context)) {
        return Failed("Import was cancelled");
    }
    if (request.policy == ConflictPolicy::Skip && request.exists) {
        FactoryResult result;
        result.ok = true;
        result.skipped = true;
        result.file = request.destFile;
        return result;
    }
    std::string id = request.typeId;
    if (id.empty()) {
        if (auto desc = AssetTypes().FindBuiltin(request.type)) id = desc->id;
    }
    const AssetFactory factory = AssetFactories().Find(id);
    if (!factory) return Failed("This asset type cannot be imported");
    return factory(request, context);
}

RegistrationToken AssetFactoryRegistry::Register(std::string typeId, AssetFactory factory, std::string owner,
                                                 std::string* error) {
    auto reject = [&](std::string reason) {
        if (error) *error = reason;
        LUMA_LOG_ERROR("Import", "{}", reason);
        return RegistrationToken{};
    };
    if (typeId.empty() || owner.empty() || !factory)
        return reject("An asset factory requires a type id, an owner and a factory function");
    std::lock_guard lock(m_entries->mutex);
    for (const auto& entry : m_entries->items)
        if (entry.id == typeId) return reject("Duplicate asset factory for type '" + typeId + "'");
    m_entries->items.push_back({typeId, std::move(owner), std::move(factory)});
    return RegistrationToken(m_entries, [entries = m_entries.get(), typeId] {
        std::lock_guard guard(entries->mutex);
        std::erase_if(entries->items, [&](const Entry& entry) { return entry.id == typeId; });
    });
}

AssetFactory AssetFactoryRegistry::Find(std::string_view typeId) const {
    std::lock_guard lock(m_entries->mutex);
    for (const auto& entry : m_entries->items)
        if (entry.id == typeId) return entry.factory;
    return {};
}

std::vector<std::string> AssetFactoryRegistry::TypeIds() const {
    std::lock_guard lock(m_entries->mutex);
    std::vector<std::string> ids;
    for (const auto& entry : m_entries->items) ids.push_back(entry.id);
    return ids;
}

RegistrationSet RegisterBuiltinAssetFactories(AssetFactoryRegistry& registry) {
    RegistrationSet tokens;
    tokens.Add(registry.Register("mesh", &CreateMeshAsset, "Engine"));
    tokens.Add(registry.Register("skeleton", &CreateSkeletonAsset, "Engine"));
    tokens.Add(registry.Register("skeletal-mesh", &CreateSkeletalMeshAsset, "Engine"));
    tokens.Add(registry.Register("animation-clip", &CreateAnimationAsset, "Engine"));
    tokens.Add(registry.Register("material", &CreateMaterialAsset, "Engine"));
    tokens.Add(registry.Register("texture", &CreateTextureAsset, "Engine"));
    tokens.Add(registry.Register("sound", &CreateSoundAsset, "Engine"));
    return tokens;
}

AssetFactoryRegistry& AssetFactories() {
    static AssetFactoryRegistry registry;
    static RegistrationSet builtins = RegisterBuiltinAssetFactories(registry);
    return registry;
}

}  // namespace Luma::Import
