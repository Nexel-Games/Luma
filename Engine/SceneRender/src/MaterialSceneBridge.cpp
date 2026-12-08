#include "Luma/SceneRender/MaterialSceneBridge.h"

#include <atomic>
#include <cstdio>

#include "Luma/Jobs/JobSystem.h"
#include "Luma/Mesh/MeshLodCache.h"
#include "Luma/Mesh/MeshSimplify.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <optional>
#include <thread>
#include <unordered_set>

#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4505)
#endif
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

#include "Luma/Asset/LumaMesh.h"
#include "Luma/Asset/TextureColorSpace.h"
#include "Luma/Core/Log.h"
#include "Luma/SceneRender/MaterialGpuCompile.h"
#include "Luma/MaterialCompiler/Preshader.h"
#include "Luma/Mesh/MeshConversion.h"
#include "Luma/ProMesh/RenderMesh.h"
#include "Luma/Rig/Migration.h"
#include "Luma/Rig/Retarget.h"
#include "Luma/Scene/AnimationSystem.h"
#include "Luma/Scene/Components.h"
#include "Luma/Scene/Hierarchy.h"
#include "Luma/ShaderCompiler/ShaderCompiler.h"

namespace Luma::SceneRender {
namespace {


constexpr std::array<std::string_view, 7> kImageExtensions = {"png", "jpg", "jpeg", "tga",
                                                             "bmp", "psd", "gif"};

// FNV-1a: stable across runs and platforms (keys only need to be unique).
u64 Hash(std::string_view text, u64 seed = 1469598103934665603ull) {
    u64 h = seed;
    for (unsigned char c : text) {
        h ^= c;
        h *= 1099511628211ull;
    }
    return h;
}

u64 MaterialKey(const std::string& slotKey) {
    if (slotKey.empty()) return kDefaultMaterialKey;
    const u64 h = Hash(slotKey);
    return h == kDefaultMaterialKey ? 1 : h;
}

u64 TextureKey(const std::string& path) { return Hash(path, 0x9e3779b97f4a7c15ull); }

u64 MeshKey(std::string_view path) { return Hash(path, 0x6a09e667f3bcc909ull); }

// Render-mesh cache key for a ProMesh actor (stable per entity).
u64 ProMeshKey(Entity entity) {
    return 0x50524f4d00000000ull | static_cast<u64>(static_cast<u32>(entity) + 1);
}

Material::AssetBlendSettings AssetBlendSettingsOf(const LandscapeAssetBlendComponent& ab) {
    return {ab.distance, ab.strength, ab.falloff, ab.baseColor, ab.roughness, ab.terrainColor};
}

// Identifies an asset-blend material variant: base material + blend settings +
// the current height-cache mapping (so a variant is reused across instances and
// recompiled when any of these change).
// A change-detecting hash of the terrain surface the asset blends toward.
u64 TerrainSpecHash(const Material::LandscapeMaterialSpec* terrain, bool valid) {
    if (!terrain || !valid) return 0;
    u64 h = 0xD00Dull;
    auto mixf = [&](f32 v) {
        u32 b = 0;
        std::memcpy(&b, &v, sizeof(b));
        h = h * 1099511628211ull + b;
    };
    mixf(terrain->mappingScale);
    for (const auto& L : terrain->layers) {
        h = Hash(L.baseColorTexture, h);
        h = h * 1099511628211ull + (L.enabled ? 1u : 0u);
        mixf(L.slopeMin);
        mixf(L.heightMin);
        mixf(L.curvatureMin);
    }
    return h;
}

u64 AssetBlendKey(const std::string& basePath, const Material::AssetBlendSettings& s,
                  const Material::LandscapeHeightCacheParams& c, u64 terrainHash) {
    u64 h = Hash(basePath, 0xA55E7B1E'D00DF00Dull);
    h = h * 1099511628211ull + terrainHash;
    auto mix = [&](f32 v) {
        u32 b = 0;
        std::memcpy(&b, &v, sizeof(b));
        h = h * 1099511628211ull + b;
    };
    mix(s.distance);
    mix(s.strength);
    mix(s.falloff);
    h = h * 1099511628211ull + (s.baseColor ? 1u : 0u);
    h = h * 1099511628211ull + (s.roughness ? 2u : 0u);
    mix(s.terrainColor.x);
    mix(s.terrainColor.y);
    mix(s.terrainColor.z);
    mix(c.originX);
    mix(c.originZ);
    mix(c.sizeX);
    mix(c.sizeZ);
    mix(c.heightBase);
    mix(c.heightRange);
    return h;
}

// Inspector label for a section: the material asset's name without its
// M_/MI_ prefix ("/Game/M_Paint" -> "Paint"), the raw source name for
// non-asset names ("lambert1"), else "Element N".
std::string SlotNameFor(const std::string& materialName, u32 index) {
    if (materialName.empty()) return "Element " + std::to_string(index);
    if (materialName.front() != '/') return materialName;
    std::string stem = materialName.substr(materialName.find_last_of('/') + 1);
    for (std::string_view prefix : {std::string_view("MI_"), std::string_view("M_")}) {
        if (stem.size() > prefix.size() && stem.compare(0, prefix.size(), prefix) == 0) {
            stem.erase(0, prefix.size());
            break;
        }
    }
    return stem.empty() ? "Element " + std::to_string(index) : stem;
}

// One CPU image ready for upload.
struct LoadedImage {
    TextureUploadDesc desc;
    std::vector<u8> bytes;
};

std::optional<LoadedImage> LoadImage(const std::filesystem::path& file) {
    const std::string name = file.string();
    int w = 0, h = 0, comp = 0;
    if (!stbi_info(name.c_str(), &w, &h, &comp)) return std::nullopt;
    LoadedImage img;
    if (stbi_is_16_bit(name.c_str())) {
        const int want = comp == 1 ? 1 : 4;
        stbi_us* px = stbi_load_16(name.c_str(), &w, &h, &comp, want);
        if (!px) return std::nullopt;
        img.desc.format = want == 1 ? TexturePixelFormat::R16 : TexturePixelFormat::RGBA16;
        img.bytes.assign(reinterpret_cast<u8*>(px),
                         reinterpret_cast<u8*>(px) + static_cast<usize>(w) * h * want * 2);
        stbi_image_free(px);
    } else {
        const int want = comp <= 2 ? comp : 4;
        stbi_uc* px = stbi_load(name.c_str(), &w, &h, &comp, want);
        if (!px) return std::nullopt;
        img.desc.format = want == 1   ? TexturePixelFormat::R8
                          : want == 2 ? TexturePixelFormat::RG8
                                      : TexturePixelFormat::RGBA8;
        img.bytes.assign(px, px + static_cast<usize>(w) * h * want);
        stbi_image_free(px);
    }
    img.desc.width = static_cast<u32>(w);
    img.desc.height = static_cast<u32>(h);
    return img;
}

}  // namespace

std::string MaterialSceneBridge::SlotKey(std::string_view path) {
    if (path.empty() || path == Material::kDefaultMaterialPath) return {};
    return std::string(path);
}

struct MaterialSceneBridge::LodBuild {
    std::string path;          // mesh virtual path
    MeshHandle handle = kInvalidHandle;
    std::atomic<bool> done{false};
    std::vector<MeshLodData> lods;
    bool fromCache = false;
};

void MaterialSceneBridge::EnableMeshLods(Jobs::JobSystem* jobs, std::filesystem::path cacheDir) {
    m_lodJobs = jobs;
    m_lodCacheDir = std::move(cacheDir);
}

void MaterialSceneBridge::PollLodBuilds(SceneRenderer& renderer) {
    std::erase_if(m_lodBuilds, [&](const std::shared_ptr<LodBuild>& build) {
        if (!build->done.load(std::memory_order_acquire)) return false;
        // Applies only if the mesh is still the one the build started from
        // (a reload / file change uploads a new handle and a new build).
        const auto it = m_meshes.find(build->path);
        if (it != m_meshes.end() && it->second.handle == build->handle && !build->lods.empty() &&
            renderer.SetMeshLods(build->handle, build->lods)) {
            LUMA_LOG_INFO("Meshes", "'{}': {} LOD(s) {}", build->path, build->lods.size(),
                          build->fromCache ? "loaded from cache" : "built");
        }
        return true;
    });
}

void MaterialSceneBridge::Sync(const Scene& scene, SceneRenderer& renderer,
                               Material::MaterialLibrary& library, const AssetRegistry* assets) {
    PollLodBuilds(renderer);
    ProcessCompiles(renderer, library);
    // Changed texture files: drop the GPU copy; materials sampling it rebuild.
    for (const std::string& path : m_staleTextures) {
        if (auto it = m_textures.find(path); it != m_textures.end()) {
            if (it->second.handle != kInvalidHandle) renderer.ReleaseTexture(it->second.handle);
            m_textures.erase(it);
        }
        for (auto& [key, material] : m_materials) {
            if (std::find(material.textures.begin(), material.textures.end(), path) !=
                material.textures.end()) {
                material.uploaded = false;
            }
        }
    }
    m_staleTextures.clear();
    for (const std::string& path : m_staleMeshes) {
        if (auto it = m_meshes.find(path); it != m_meshes.end()) {
            if (it->second.handle != kInvalidHandle) renderer.ReleaseMesh(it->second.handle);
            m_meshes.erase(it);
        }
    }
    m_staleMeshes.clear();
    for (const std::string& path : m_staleAnimations) {
        m_animations.erase(path);
    }
    m_staleAnimations.clear();

    std::vector<std::string> used{std::string{}};  // the Default Material, always
    if (m_preview) {
        const bool skeletal = library.Paths().ToFile(m_preview->first, {"lskmesh"}).has_value();
        SyncMesh(m_preview->first, renderer, library.Paths(), assets, skeletal);
        if (const auto* sections = Sections(m_preview->first)) {
            for (const MeshSectionInfo& s : *sections) used.push_back(SlotKey(s.defaultMaterial));
        }
    }
    auto view = scene.Registry().view<const TransformComponent, const MeshRendererComponent>();
    for (Entity e : view) {
        const auto& mr = view.get<const MeshRendererComponent>(e);
        const bool primarySkeletal =
            mr.skeletal ||
            (mr.UsesMeshAsset() && library.Paths().ToFile(mr.mesh, {"lskmesh"}).has_value());
        auto syncMesh = [&](const std::string& path, bool skeletal) {
            SyncMesh(path, renderer, library.Paths(), assets, skeletal);
            // The mesh's own materials are the defaults for empty slots.
            if (const auto* sections = Sections(path)) {
                for (const MeshSectionInfo& s : *sections) used.push_back(SlotKey(s.defaultMaterial));
            }
        };
        if (mr.UsesMeshAsset()) {
            syncMesh(mr.mesh, primarySkeletal);
        }
        if (primarySkeletal) {
            for (const std::string& path : mr.additionalSkeletalMeshes) {
                if (!path.empty() && path != mr.mesh) syncMesh(path, true);
            }
        }
        for (const std::string& slot : mr.materials) used.push_back(SlotKey(slot));
        if (const auto* player = scene.Registry().try_get<AnimationPlayerComponent>(e);
            player != nullptr && !player->clip.empty()) {
            SyncAnimation(player->clip, library.Paths(), assets);
        }
    }
    // Native ProMesh actors: evaluate their editable topology into the renderer's
    // vertex format and keep the uploaded copy in sync with the mesh revision.
    {
        std::unordered_set<u32> live;
        auto proMeshes = scene.Registry().view<const ProMeshComponent>();
        for (Entity e : proMeshes) {
            const auto& pm = proMeshes.get<const ProMeshComponent>(e);
            const u32 id = static_cast<u32>(e);
            live.insert(id);
            for (const std::string& slot : pm.mesh.materials) used.push_back(SlotKey(slot));
            auto& entry = m_proMeshes[id];
            if (pm.mesh.Empty()) {
                if (entry.handle != kInvalidHandle) {
                    renderer.ReleaseMesh(entry.handle);
                    entry.handle = kInvalidHandle;
                }
                entry.revision = pm.mesh.revision;
                entry.sectionCount = 0;
                entry.materials.clear();
                entry.failed = false;
                continue;
            }
            if (entry.handle != kInvalidHandle && entry.revision == pm.mesh.revision && !entry.failed) {
                continue;
            }
            const MeshData data = ProMesh::BuildRenderMesh(pm.mesh);
            if (data.indices.empty()) {
                if (entry.handle != kInvalidHandle) {
                    renderer.ReleaseMesh(entry.handle);
                    entry.handle = kInvalidHandle;
                }
                entry.revision = pm.mesh.revision;
                entry.sectionCount = 0;
                entry.materials.clear();
                entry.failed = true;
                continue;
            }
            bool updated = false;
            if (entry.handle != kInvalidHandle) {
                updated = renderer.UpdateDynamicMesh(entry.handle, data);
                if (!updated) {
                    renderer.ReleaseMesh(entry.handle);
                    entry.handle = kInvalidHandle;
                }
            }
            if (entry.handle == kInvalidHandle) entry.handle = renderer.UploadMesh(ProMeshKey(e), data);
            entry.revision = pm.mesh.revision;
            entry.failed = entry.handle == kInvalidHandle;
            entry.sectionCount = static_cast<u32>(data.sections.size());
            entry.materials.clear();
            for (const MeshSection& section : data.sections) entry.materials.push_back(section.materialName);
        }
        for (auto it = m_proMeshes.begin(); it != m_proMeshes.end();) {
            if (live.count(it->first)) {
                ++it;
                continue;
            }
            if (it->second.handle != kInvalidHandle) renderer.ReleaseMesh(it->second.handle);
            it = m_proMeshes.erase(it);
        }
    }

    // Post-process volumes' material stacks.
    auto volumes = scene.Registry().view<const PostProcessComponent>();
    for (Entity e : volumes) {
        for (const PostProcessMaterial& m : volumes.get<const PostProcessComponent>(e).materials) {
            if (!m.material.empty()) used.push_back(SlotKey(m.material));
        }
    }
    // Landscape materials (the landscape draws its streamed components with
    // the component's material, and paint layers may name their own).
    auto landscapes = scene.Registry().view<const LandscapeComponent>();
    for (Entity e : landscapes) {
        const auto& ls = landscapes.get<const LandscapeComponent>(e);
        if (!ls.material.empty()) used.push_back(SlotKey(ls.material));
    }
    std::sort(used.begin(), used.end());
    used.erase(std::unique(used.begin(), used.end()), used.end());
    for (const std::string& path : used) SyncMaterial(path, renderer, library);

    // Landscape asset-blend variants: a blended copy of each asset-blend mesh's
    // materials (routed to in BuildInstances). Only when the height cache exists.
    if (m_landscapeCacheResident) {
        for (Entity e : view) {
            const auto* ab = scene.Registry().try_get<const LandscapeAssetBlendComponent>(e);
            if (!ab) continue;
            const auto& mr = view.get<const MeshRendererComponent>(e);
            const Material::AssetBlendSettings s = AssetBlendSettingsOf(*ab);
            const std::vector<MeshSectionInfo>* sections = mr.UsesMeshAsset() ? Sections(mr.mesh) : nullptr;
            const u32 slots = sections ? static_cast<u32>(sections->size()) : 1;
            for (u32 i = 0; i < slots; ++i) {
                std::string base;
                if (i < mr.materials.size() && !mr.materials[i].empty())
                    base = mr.materials[i];
                else if (sections && i < sections->size())
                    base = (*sections)[i].defaultMaterial;
                EnsureAssetBlendMaterial(SlotKey(base), s, renderer, library);
            }
        }
    }
}

MaterialSceneBridge::MaterialSceneBridge() : m_shaderInclude(LUMA_SHADER_SOURCE_DIR) {}
MaterialSceneBridge::~MaterialSceneBridge() = default;

void MaterialSceneBridge::SetShaderPaths(std::filesystem::path includeDir, std::filesystem::path cacheDir) {
    m_shaderInclude = std::move(includeDir);
    m_shaderCache = std::move(cacheDir);
    m_shaders.reset();
}

ShaderCompiler::Compiler& MaterialSceneBridge::Shaders(const Material::MaterialLibrary& library) {
    if (!m_shaders) {
        std::filesystem::path cache = m_shaderCache;
        if (cache.empty()) {
            const std::filesystem::path game = library.Paths().GameRoot();
            cache = game.empty() ? std::filesystem::temp_directory_path() / "LumaShaderCache"
                                 : game.parent_path() / "Saved" / "ShaderCache";
        }
        m_shaders = std::make_unique<ShaderCompiler::Compiler>(m_shaderInclude, cache, 2);
    }
    return *m_shaders;
}

namespace {

// Combined versions of every Material Function a graph calls (recursively),
// so editing a function recompiles exactly the materials that use it.
u64 FunctionVersions(const MaterialGraph::Graph& graph, Material::MaterialLibrary& library, u32 depth) {
    u64 v = 0;
    if (depth > 16) return v;
    for (const MaterialGraph::Node& n : graph.Nodes()) {
        if (n.type != "MaterialFunctionCall") continue;
        const auto prop = n.properties.find("function");
        if (prop == n.properties.end()) continue;
        const std::string path = prop->second.AsString();
        v = v * 1099511628211ull + library.GraphVersion(path) + 1;
        if (const Material::MaterialFunction* f = library.GetFunction(path)) {
            v = v * 1099511628211ull + FunctionVersions(f->graph, library, depth + 1);
            v = v * 1099511628211ull + library.GraphVersion(path) + 1;  // loaded now
        }
    }
    return v;
}

// The graph material behind a slot path plus the overrides of every instance
// on the way (child over parent). False when nothing loadable is there.
bool ResolveGraph(const std::string& path, Material::MaterialLibrary& library, Material::GraphMaterial& material,
                  std::vector<Material::ParameterOverride>& overrides, std::optional<f32>& clip,
                  std::optional<bool>& twoSided, u64& version) {
    version = 0;
    if (path.empty()) {
        material = Material::GraphMaterial::MakeDefault();
        return true;
    }
    std::string current = path;
    for (u32 depth = 0; depth < 16; ++depth) {
        if (const Material::GraphMaterialInstance* inst = library.GetGraphInstance(current)) {
            version = version * 1099511628211ull + library.GraphVersion(current) + 1;
            for (const Material::ParameterOverride& o : inst->overrides) {
                const bool known = std::any_of(overrides.begin(), overrides.end(),
                                               [&](const Material::ParameterOverride& e) { return e.name == o.name; });
                if (!known) overrides.push_back(o);
            }
            if (!clip && inst->opacityMaskClip) clip = inst->opacityMaskClip;
            if (!twoSided && inst->twoSided) twoSided = inst->twoSided;
            current = inst->parent;
            continue;
        }
        // The Default Material is the engine's graph (its BaseColor / Roughness
        // are parameters instances override); the v3 file is Phase-1 legacy.
        if (current.empty() || current == Material::kDefaultMaterialPath) {
            material = Material::GraphMaterial::MakeDefault();
            return true;
        }
        if (const Material::GraphMaterial* m = library.GetGraphMaterial(current)) {
            version = version * 1099511628211ull + library.GraphVersion(current) + 1;
            material = *m;
            version = version * 1099511628211ull + FunctionVersions(material.graph, library, 0);
            return true;
        }
        return false;
    }
    return false;
}

}  // namespace

void MaterialSceneBridge::ReportErrors(MaterialEntry& entry, const std::string& errors) {
    if (errors == entry.reportedErrors) return;  // once per distinct error set
    entry.reportedErrors = errors;
    LUMA_USER_ERROR("Materials", "{}: {}", entry.label, errors);
}

bool MaterialSceneBridge::BindTextures(MaterialEntry& entry, GpuMaterialBuild& build, SceneRenderer& renderer,
                                       Material::MaterialLibrary& library) {
    entry.textures.clear();
    for (usize i = 0; i < build.gpu.textures.size(); ++i) {
        const std::string& texture = build.texturePaths[i];
        if (texture.empty()) continue;
        entry.textures.push_back(texture);
        build.gpu.textures[i].texture = SyncTexture(texture, renderer, library.Paths()).handle;
    }
    const auto& a = build.gpu.textures;
    const auto& b = entry.gpu.textures;
    if (a.size() != b.size()) return true;
    for (usize i = 0; i < a.size(); ++i) {
        if (a[i].slot != b[i].slot || a[i].texture != b[i].texture || a[i].srgb != b[i].srgb ||
            a[i].sampler != b[i].sampler || a[i].cube != b[i].cube) {
            return true;
        }
    }
    return false;
}

void MaterialSceneBridge::SyncMaterial(const std::string& path, SceneRenderer& renderer,
                                       Material::MaterialLibrary& library) {
    MaterialEntry& entry = m_materials[path];
    entry.label = path.empty() ? std::string(Material::kDefaultMaterialPath) : path;
    Material::GraphMaterial material;
    std::vector<Material::ParameterOverride> overrides;
    std::optional<f32> clip;
    std::optional<bool> twoSided;
    u64 version = 0;
    if (!ResolveGraph(path, library, material, overrides, clip, twoSided, version)) {
        if (!entry.uploaded || entry.version != ~0ull) {
            LUMA_USER_WARN("Materials", "'{}' is not a loadable material; using the Default Material", path);
        }
        entry.handle = kDefaultMaterialHandle;
        entry.version = ~0ull;
        entry.uploaded = true;
        entry.pending.reset();
        return;
    }
    if (entry.uploaded && entry.version == version) {
        // Same graph. Collections it reads may have new values (re-evaluate
        // the block, no recompile) or be gone (recompile: reports the error
        // and keeps the last good shaders).
        bool missing = false, changed = false;
        for (auto& [collection, revision] : entry.collectionRevisions) {
            const Material::ParameterCollection* pc = library.GetCollection(collection);
            if (!pc) {
                missing = true;
            } else if (pc->revision != revision) {
                revision = pc->revision;
                changed = true;
            }
        }
        if (!missing) {
            if (changed && !entry.fingerprint.empty()) {
                MaterialParameterBlock block;
                block.values = MaterialCompiler::EvaluatePreshader(entry.preshader, entry.layout, entry.overrides,
                                                                   MaterialCompiler::CollectionValues(library), nullptr);
                renderer.UpdateMaterialParameters(entry.handle, block);
            }
            return;
        }
    }
    entry.version = version;
    entry.uploaded = true;

    GpuMaterialBuild build = PrepareGpuMaterial(material, &library, overrides, clip, twoSided);
    if (!build.ok) {
        ReportErrors(entry, build.errors);
        entry.pending.reset();
        return;  // the previous shaders (or the Default Material) stay on screen
    }
    entry.overrides = overrides;

    if (!entry.fingerprint.empty() && build.fingerprint == entry.fingerprint) {
        // Same shaders (an instance's parameters, textures or settings that
        // need no pipelines): new block, textures and state only.
        entry.reportedErrors.clear();
        entry.pending.reset();
        const bool texturesChanged = BindTextures(entry, build, renderer, library);
        entry.preshader = std::move(build.preshader);
        entry.layout = std::move(build.layout);
        const CompiledMaterialGpu& g = build.gpu;
        // Per-material state derived from parameters (ray-tracing albedo,
        // particle shading) lives outside the parameter block: it travels via
        // UpdateMaterial's same-shaders path (no pipelines).
        const auto vec4Differs = [](const Math::Vec4& a, const Math::Vec4& b) {
            return a.x != b.x || a.y != b.y || a.z != b.z || a.w != b.w;
        };
        const GpuParticleMaterialParams& pa = g.particleParams;
        const GpuParticleMaterialParams& pb = entry.gpu.particleParams;
        const bool particleChanged = vec4Differs(pa.baseColor, pb.baseColor) || vec4Differs(pa.emissive, pb.emissive) ||
                                     pa.roughness != pb.roughness || pa.metallic != pb.metallic ||
                                     pa.density != pb.density || pa.absorption != pb.absorption ||
                                     pa.scattering != pb.scattering || pa.anisotropy != pb.anisotropy ||
                                     pa.isVolumeDomain != pb.isVolumeDomain;
        if (texturesChanged || particleChanged || g.rayAlbedo.x != entry.gpu.rayAlbedo.x || g.rayAlbedo.y != entry.gpu.rayAlbedo.y || g.rayAlbedo.z != entry.gpu.rayAlbedo.z || g.opacityMaskClip != entry.gpu.opacityMaskClip || g.twoSided != entry.gpu.twoSided) {
            build.gpu.passes = entry.gpu.passes;
            build.gpu.shaderKey = entry.gpu.shaderKey;
            entry.gpu = build.gpu;
            entry.handle = renderer.UpdateMaterial(MaterialKey(path), entry.gpu, build.block);
        } else {
            renderer.UpdateMaterialParameters(entry.handle, build.block);
        }
        return;
    }

    // New shaders: compile the set (or join one already compiling / done).
    const std::string fingerprint = build.fingerprint;
    auto [it, created] = m_sets.try_emplace(fingerprint);
    if (created) {
        ShaderSet& set = it->second;
        set.sources = build.sources;
        set.spirv.resize(set.sources.size());
        set.keys.resize(set.sources.size());
        set.remaining = static_cast<u32>(set.sources.size());
        ShaderCompiler::Compiler& shaders = Shaders(library);
        for (u32 s = 0; s < set.sources.size(); ++s) {
            ShaderCompiler::CompileRequest request;
            request.source = set.sources[s].source;
            request.stage = set.sources[s].vertex ? ShaderCompiler::ShaderStage::Vertex
                                                  : ShaderCompiler::ShaderStage::Fragment;
            request.name = entry.label + (set.sources[s].vertex ? ".vert" : ".frag");
            m_tickets[shaders.Submit(std::move(request))] = {fingerprint, s};
        }
        ++m_setsCompiled;
        if (entry.fingerprint.empty()) LUMA_USER_INFO("Materials", "Compiling {}...", entry.label);
    }
    entry.pending = std::move(build);
    if (it->second.remaining == 0) {
        if (it->second.failed) {
            ReportErrors(entry, it->second.errors);
            entry.pending.reset();
        } else {
            Finalize(path, entry, it->second, renderer, library);
        }
    }
}

void MaterialSceneBridge::Finalize(const std::string& path, MaterialEntry& entry, const ShaderSet& set,
                                   SceneRenderer& renderer, Material::MaterialLibrary& library) {
    GpuMaterialBuild build = std::move(*entry.pending);
    entry.pending.reset();
    u64 key = kShaderKeySeed;
    for (usize s = 0; s < set.sources.size(); ++s) {
        auto& pass = build.gpu.passes[static_cast<usize>(set.sources[s].pass)];
        if (!pass) pass.emplace();
        (set.sources[s].vertex ? pass->vertex : pass->fragment) = set.spirv[s];
        key = FoldShaderKey(key, set.keys[s]);
        pass->key = key;
    }
    build.gpu.shaderKey = key;
    const bool first = entry.fingerprint.empty();
    BindTextures(entry, build, renderer, library);
    entry.gpu = build.gpu;
    entry.fingerprint = build.fingerprint;
    entry.reportedErrors.clear();
    entry.preshader = std::move(build.preshader);
    entry.layout = std::move(build.layout);
    entry.collectionRevisions.clear();
    for (const auto& [collection, parameter] : entry.preshader.collectionValues) {
        if (const Material::ParameterCollection* pc = library.GetCollection(collection)) {
            entry.collectionRevisions[collection] = pc->revision;
        }
    }
    entry.handle = renderer.UpdateMaterial(MaterialKey(path), entry.gpu, build.block);
    if (first) LUMA_USER_INFO("Materials", "Compiled {} ({} instructions)", entry.label, set.instructions);
}

void MaterialSceneBridge::ProcessCompiles(SceneRenderer& renderer, Material::MaterialLibrary& library) {
    if (!m_shaders) return;
    for (auto& [ticket, result] : m_shaders->Poll()) {
        const auto t = m_tickets.find(ticket);
        if (t == m_tickets.end()) continue;
        const auto [fingerprint, index] = t->second;
        m_tickets.erase(t);
        const auto s = m_sets.find(fingerprint);
        if (s == m_sets.end()) continue;
        ShaderSet& set = s->second;
        if (result.ok) {
            set.instructions += ShaderCompiler::Compiler::Stats(result.spirv).instructions;
            set.spirv[index] = std::move(result.spirv);
            set.keys[index] = result.key;
        } else if (!set.failed) {
            set.failed = true;
            set.errors = "shader compile failed: " +
                         (result.errors.empty() ? result.log : result.errors.front().second);
        }
        if (set.remaining > 0) --set.remaining;
    }
    for (auto& [path, entry] : m_materials) {
        if (!entry.pending) continue;
        const auto s = m_sets.find(entry.pending->fingerprint);
        if (s == m_sets.end() || s->second.remaining > 0) continue;
        if (s->second.failed) {
            ReportErrors(entry, s->second.errors);
            entry.pending.reset();
        } else {
            Finalize(path, entry, s->second, renderer, library);
        }
    }
}

void MaterialSceneBridge::FinishCompiles(SceneRenderer& renderer, Material::MaterialLibrary& library) {
    while (PendingCompiles() > 0) {
        ProcessCompiles(renderer, library);
        if (PendingCompiles() > 0) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}

u32 MaterialSceneBridge::PendingCompiles() const {
    u32 n = 0;
    for (const auto& [path, entry] : m_materials) n += entry.pending ? 1 : 0;
    return n;
}

std::string_view MaterialSceneBridge::Errors(std::string_view materialPath) const {
    const auto it = m_materials.find(SlotKey(materialPath));
    return it == m_materials.end() ? std::string_view{} : std::string_view(it->second.reportedErrors);
}

GpuTextureHandle MaterialSceneBridge::SetRuntimeTexture(const std::string& path,
                                                        const TextureUploadDesc& descIn, bool srgb,
                                                        SceneRenderer& renderer) {
    auto [it, inserted] = m_textures.try_emplace(path);
    TextureEntry& entry = it->second;
    if (!inserted && entry.handle != kInvalidHandle) return entry.handle;  // already resident
    TextureUploadDesc desc = descIn;
    desc.srgb = srgb;
    entry.srgb = srgb;
    entry.handle = renderer.UploadTexture(TextureKey(path), desc);
    entry.failed = entry.handle == kInvalidHandle;
    return entry.handle;
}

GpuTextureHandle MaterialSceneBridge::EnsureTexture(const std::string& path, SceneRenderer& renderer,
                                                    const AssetPathResolver& paths, bool* srgb) {
    if (path.empty()) return kInvalidHandle;
    const TextureEntry& entry = SyncTexture(path, renderer, paths);
    if (srgb) *srgb = entry.srgb;
    return entry.failed ? kInvalidHandle : entry.handle;
}

const MaterialSceneBridge::TextureEntry& MaterialSceneBridge::SyncTexture(
    const std::string& path, SceneRenderer& renderer, const AssetPathResolver& paths) {
    auto [it, inserted] = m_textures.try_emplace(path);
    TextureEntry& entry = it->second;
    if (!inserted) return entry;

    const auto file = paths.ToFileAny(path, kImageExtensions);
    std::optional<LoadedImage> image;
    if (file) image = LoadImage(*file);
    if (!image) {
        entry.failed = true;
        LUMA_USER_WARN("Materials", "Texture '{}' could not be loaded; sampling white instead", path);
        return entry;
    }
    entry.srgb = IsTextureSRGB(*file, nullptr);
    image->desc.srgb = entry.srgb;
    image->desc.pixels = image->bytes.data();
    entry.handle = renderer.UploadTexture(TextureKey(path), image->desc);
    entry.failed = entry.handle == kInvalidHandle;
    if (entry.failed) {
        LUMA_USER_WARN("Materials",
                       "Texture '{}' ({}x{}) could not be uploaded to the GPU (out of memory or "
                       "texture slots); sampling white instead",
                       path, image->desc.width, image->desc.height);
    }
    return entry;
}

namespace {
// Luma-rig slot mapping from the ".lrig" sidecar beside a skeleton package.
std::vector<Rig::BoneMappingSlot> LoadRigSlots(const std::filesystem::path& skeletonPackage) {
    std::filesystem::path lrig = skeletonPackage;
    lrig.replace_extension(".lrig");
    if (auto migration = Rig::ReadRigDocument(lrig)) return std::move(migration->slots);
    return {};
}
}  // namespace

void MaterialSceneBridge::SyncMesh(const std::string& path, SceneRenderer& renderer,
                                   const AssetPathResolver& paths, const AssetRegistry* assets,
                                   bool skeletal) {
    auto [it, inserted] = m_meshes.try_emplace(path);
    if (!inserted && it->second.skeletal == skeletal) return;
    if (!inserted) {
        if (it->second.handle != kInvalidHandle) renderer.ReleaseMesh(it->second.handle);
        it->second = MeshEntry{};
    }
    MeshEntry& entry = it->second;
    entry.skeletal = skeletal;
    std::optional<LumaMeshData> source;
    std::optional<std::filesystem::path> file;
    if (skeletal) {
        file = paths.ToFile(path, {"lskmesh"});
        std::string error;
        if (file) entry.skinnedData = LumaSkinnedMeshIO::ReadSkinnedMesh(*file, &error);
        if (!entry.skinnedData) {
            entry.failed = true;
            LUMA_USER_WARN("Meshes", "Skeletal mesh '{}' could not be loaded: {}", path,
                           file ? error : "asset file not found");
            return;
        }
        const AssetData* skeletonAsset = assets != nullptr
                                             ? assets->LookupByMetadataGuid(
                                                   entry.skinnedData->skin.skeletonAsset)
                                             : nullptr;
        if (skeletonAsset == nullptr && assets != nullptr) {
            skeletonAsset = assets->Lookup(entry.skinnedData->skin.skeletonAsset);
        }
        if (skeletonAsset == nullptr || skeletonAsset->type != AssetType::Skeleton) {
            entry.failed = true;
            LUMA_USER_WARN("Meshes", "Skeletal mesh '{}' references a skeleton that is not "
                                    "available in the asset registry",
                           path);
            return;
        }
        entry.skeleton = LumaSkeletonIO::ReadSkeleton(skeletonAsset->packagePath);
        entry.skeletonAssetPath = paths.ToVirtual(skeletonAsset->packagePath).value_or(std::string{});
        entry.rigSlots = LoadRigSlots(skeletonAsset->packagePath);
        if (!entry.skeleton ||
            !entry.skinnedData->IsValid(*entry.skeleton, &error)) {
            entry.failed = true;
            LUMA_USER_WARN("Meshes", "Skeletal mesh '{}' has an invalid skeleton binding: {}",
                           path, error.empty() ? "skeleton file could not be loaded" : error);
            return;
        }
        source = entry.skinnedData->mesh;
    } else {
        file = paths.ToFile(path, {"lmesh"});
        if (file) source = LumaMeshIO::ReadMesh(*file);
    }
    if (!source || !source->IsValid()) {
        entry.failed = true;
        LUMA_USER_WARN("Meshes", "Mesh '{}' could not be loaded; drawing its primitive instead", path);
        return;
    }
    for (u32 s = 0; s < source->submeshes.size(); ++s) {
        const std::string& name = source->submeshes[s].materialName;
        MeshSectionInfo info;
        info.slotName = SlotNameFor(name, s);
        if (!name.empty() && name.front() == '/') info.defaultMaterial = name;
        entry.sections.push_back(std::move(info));
    }
    const MeshData mesh = ConvertLumaMesh(*source);
    entry.handle = renderer.UploadMesh(MeshKey(path), mesh);
    entry.failed = entry.handle == kInvalidHandle;
    if (!entry.failed && m_lodJobs != nullptr && file && !m_lodCacheDir.empty()) {
        auto build = std::make_shared<LodBuild>();
        build->path = path;
        build->handle = entry.handle;
        char name[32];
        std::snprintf(name, sizeof(name), "%016llx.lods", static_cast<unsigned long long>(MeshKey(path)));
        auto lodSource = std::make_shared<MeshData>(mesh);
        Jobs::JobDesc desc;
        desc.name = "Mesh LODs: " + path;
        desc.priority = Jobs::Priority::Low;
        m_lodJobs->Schedule(std::move(desc), [build, lodSource, meshFile = *file, cacheFile = m_lodCacheDir / name] {
            const auto key = Mesh::MakeLodCacheKey(meshFile, *lodSource);
            if (key) {
                if (auto cached = Mesh::ReadLodCache(cacheFile, *key)) {
                    build->lods = std::move(*cached);
                    build->fromCache = true;
                }
            }
            if (!build->fromCache) {
                build->lods = Mesh::BuildMeshLods(*lodSource);
                if (key && !Mesh::WriteLodCache(cacheFile, *key, build->lods)) {
                    LUMA_LOG_WARN("Meshes", "Could not write the LOD cache {}", cacheFile.string());
                }
            }
            build->done.store(true, std::memory_order_release);
        });
        m_lodBuilds.push_back(std::move(build));
    }
    entry.sectionCount = static_cast<u32>(std::max<usize>(mesh.sections.size(), 1));
    if (!mesh.vertices.empty()) {
        entry.bounds.min = entry.bounds.max = mesh.vertices.front().position;
        for (const MeshVertex& v : mesh.vertices) {
            entry.bounds.min = {std::min(entry.bounds.min.x, v.position.x),
                                std::min(entry.bounds.min.y, v.position.y),
                                std::min(entry.bounds.min.z, v.position.z)};
            entry.bounds.max = {std::max(entry.bounds.max.x, v.position.x),
                                std::max(entry.bounds.max.y, v.position.y),
                                std::max(entry.bounds.max.z, v.position.z)};
        }
    }
}

void MaterialSceneBridge::SyncAnimation(const std::string& path,
                                        const AssetPathResolver& paths,
                                        const AssetRegistry* assets) {
    auto [it, inserted] = m_animations.try_emplace(path);
    if (!inserted) return;
    const auto file = paths.ToFile(path, {"lanim"});
    if (!file) {
        it->second.failed = true;
        LUMA_USER_WARN("Animation", "Animation clip '{}' could not be resolved", path);
        return;
    }
    std::string error;
    const auto clip = LumaAnimationIO::ReadAnimation(*file, &error);
    if (!clip) {
        it->second.failed = true;
        LUMA_USER_WARN("Animation", "Animation clip '{}' could not be loaded: {}", path, error);
        return;
    }
    it->second.clip = *clip;
    if (assets != nullptr) {
        const AssetData* skeletonAsset = assets->LookupByMetadataGuid(clip->skeletonAsset);
        if (skeletonAsset == nullptr) skeletonAsset = assets->Lookup(clip->skeletonAsset);
        if (skeletonAsset != nullptr && skeletonAsset->type == AssetType::Skeleton) {
            it->second.skeleton = LumaSkeletonIO::ReadSkeleton(skeletonAsset->packagePath);
            it->second.rigSlots = LoadRigSlots(skeletonAsset->packagePath);
        }
        if (!it->second.skeleton)
            LUMA_USER_WARN("Animation", "Source skeleton for clip '{}' could not be loaded; only exact skeleton matches can play",
                           path);
    }
}

void MaterialSceneBridge::BuildInstances(const Scene& scene, std::span<const Entity> selection,
                                         std::vector<SceneInstance>& out) const {
    out.clear();
    m_rootMotionDeltas.clear();  // rebuilt below for Drive-mode actors
    auto isSelected = [&](Entity e) {
        for (Entity s : selection)
            if (s == e) return true;
        return false;
    };
    auto view = scene.Registry().view<const TransformComponent, const MeshRendererComponent>();
    for (Entity e : view) {
        if (scene.Registry().all_of<EditorHiddenComponent>(e)) continue;
        const auto& mr = view.get<const MeshRendererComponent>(e);
        bool skeletalActor = mr.skeletal;
        if (mr.UsesMeshAsset()) {
            if (const auto primary = m_meshes.find(mr.mesh); primary != m_meshes.end()) {
                skeletalActor = skeletalActor || primary->second.skeletal;
            }
        }
        auto appendMesh = [&](const std::string& meshPath, bool primary,
                              const std::vector<std::string>& materialOverrides) {
            SceneInstance inst;
            inst.model = view.get<const TransformComponent>(e).Matrix();
            inst.primitive = mr.primitive;
            inst.selected = isSelected(e);
            inst.sectionCount = 1;
            const std::vector<MeshSectionInfo>* sections = nullptr;
            const MeshEntry* meshEntry = nullptr;
            if (!meshPath.empty()) {
                if (auto it = m_meshes.find(meshPath); it != m_meshes.end() && !it->second.failed) {
                    inst.mesh = it->second.handle;
                    inst.sectionCount = it->second.sectionCount;
                    sections = &it->second.sections;
                    meshEntry = &it->second;
                } else if (!primary) {
                    return;
                }
            }
            const u32 slots = std::min(inst.sectionCount, kMaxSectionMaterials);
            const auto* ab =
                m_landscapeCacheResident ? scene.Registry().try_get<const LandscapeAssetBlendComponent>(e) : nullptr;
            for (u32 s = 0; s < slots; ++s) {
                // Override > the mesh's own material > the Default Material.
                std::string base;
                if (s < materialOverrides.size() && !materialOverrides[s].empty())
                    base = materialOverrides[s];
                else if (sections && s < sections->size())
                    base = (*sections)[s].defaultMaterial;
                MaterialHandle handle = base.empty() ? kDefaultMaterialHandle : HandleFor(base);
                if (ab) {
                    const MaterialHandle variant = AssetBlendHandle(SlotKey(base), AssetBlendSettingsOf(*ab));
                    if (variant != kInvalidHandle) handle = variant;
                }
                inst.sectionMaterials[s] = handle;
            }
            if (meshEntry != nullptr && meshEntry->skeletal &&
                meshEntry->skinnedData && meshEntry->skeleton) {
                inst.skinInfluenceRanges.reserve(
                    meshEntry->skinnedData->skin.vertexInfluenceRanges.size());
                for (const LumaVertexInfluenceRange& range :
                     meshEntry->skinnedData->skin.vertexInfluenceRanges) {
                    inst.skinInfluenceRanges.push_back({range.offset, range.count});
                }
                inst.skinInfluences.reserve(meshEntry->skinnedData->skin.influences.size());
                for (const LumaBoneInfluence& influence : meshEntry->skinnedData->skin.influences) {
                    inst.skinInfluences.push_back({influence.jointIndex, influence.weight});
                }
                const auto* player = scene.Registry().try_get<AnimationPlayerComponent>(e);
                const LumaAnimationClipData* animation = nullptr;
                LumaAnimationClipData retargetedAnimation;
                std::string retargetError;
                if (player != nullptr && !player->clip.empty()) {
                    const auto clip = m_animations.find(player->clip);
                    if (clip != m_animations.end() && !clip->second.failed) {
                        if (clip->second.clip.skeletonAsset ==
                            meshEntry->skinnedData->skin.skeletonAsset) {
                            animation = &clip->second.clip;
                        } else if (clip->second.skeleton) {
                            // Same-named skeleton: retarget by bone name (lossless).
                            // Otherwise route through the shared Luma rig so a
                            // differently-named clip (e.g. Mixamo) still plays.
                            std::string nameError;
                            if (RetargetAnimationToSkeleton(*clip->second.skeleton,
                                                            *meshEntry->skeleton,
                                                            clip->second.clip, retargetedAnimation,
                                                            &nameError)) {
                                animation = &retargetedAnimation;
                            } else if (!clip->second.rigSlots.empty() &&
                                       !meshEntry->rigSlots.empty() &&
                                       Rig::RetargetClipThroughRig(
                                           *clip->second.skeleton, *meshEntry->skeleton,
                                           clip->second.rigSlots, meshEntry->rigSlots,
                                           clip->second.clip, retargetedAnimation, &retargetError)) {
                                animation = &retargetedAnimation;
                            } else {
                                LUMA_USER_WARN("Animation", "Clip '{}' cannot play on mesh '{}': {}",
                                               player->clip, meshPath,
                                               retargetError.empty() ? nameError : retargetError);
                            }
                        } else {
                            LUMA_USER_WARN("Animation", "Clip '{}' uses a different skeleton than mesh '{}' and its source rig could not be loaded",
                                           player->clip, meshPath);
                        }
                    }
                }
                const f64 poseTime = player != nullptr ? player->timeSeconds : 0.0;
                const bool looping = player == nullptr || player->looping;
                std::vector<Math::Mat4> localPose;
                std::string error;
                const auto* poseOverride = scene.Registry().try_get<AnimationPoseOverrideComponent>(e);
                if (poseOverride != nullptr &&
                    poseOverride->localTransforms.size() == meshEntry->skeleton->joints.size()) {
                    localPose = poseOverride->localTransforms;
                }
                const bool fromOverride = !localPose.empty();
                const bool poseReady = fromOverride ||
                    EvaluateSkeletalLocalPose(*meshEntry->skeleton, animation, poseTime, looping,
                                              localPose, &error);
                // Root motion: keep the hips in place so a "with motion" clip
                // animates on the spot instead of sliding the character forward.
                // (Drive also strips here; moving the actor by it comes next.)
                if (poseReady && !fromOverride && player != nullptr &&
                    player->rootMotion != RootMotionMode::None) {
                    // Keep the hips over their rest position so a "with motion"
                    // clip animates on the spot. The hips are the "pelvis" rig
                    // slot, or the skeleton's root bone when there is no mapping.
                    int pelvisJoint = -1;
                    for (const Rig::BoneMappingSlot& s : meshEntry->rigSlots)
                        if (s.key == "pelvis") { pelvisJoint = s.jointIndex; break; }
                    if (pelvisJoint < 0) {
                        for (usize j = 0; j < meshEntry->skeleton->joints.size(); ++j)
                            if (meshEntry->skeleton->joints[j].parentIndex < 0) {
                                pelvisJoint = static_cast<int>(j);
                                break;
                            }
                    }
                    // Drive: record this frame's hips travel so ApplyRootMotion
                    // can move the actor by it (the pin keeps the hips planted on
                    // the moving actor).
                    if (player->rootMotion == RootMotionMode::Drive && animation != nullptr) {
                        const u32 id = static_cast<u32>(entt::to_integral(e));
                        const auto prev = m_rootMotionTime.find(id);
                        const f64 last = prev != m_rootMotionTime.end() ? prev->second : poseTime;
                        const Math::Vec3 delta = SampleRootMotionModelDelta(
                            *meshEntry->skeleton, *animation, pelvisJoint, last, poseTime, looping);
                        m_rootMotionDeltas.emplace_back(e, delta);
                        m_rootMotionTime[id] = poseTime;
                    }
                    PinRootMotionInPlace(*meshEntry->skeleton, localPose, pelvisJoint);
                }
                if (poseReady) {
                    for (Entity jointEntity : DescendantsOf(scene, e)) {
                        const auto* joint = scene.Registry().try_get<SkeletonJointComponent>(jointEntity);
                        const auto* transform = scene.Registry().try_get<TransformComponent>(jointEntity);
                        if (joint == nullptr || transform == nullptr ||
                            joint->skeletonAsset != meshEntry->skeletonAssetPath ||
                            joint->jointIndex >= localPose.size() || !joint->overrideAnimation) {
                            continue;
                        }
                        localPose[joint->jointIndex] = transform->Matrix();
                    }
                    if (!BuildSkeletalSkinMatrices(*meshEntry->skeleton,
                                                   meshEntry->skinnedData->skin, localPose,
                                                   inst.skinMatrices, &error)) {
                        LUMA_USER_WARN("Animation", "Could not build skin pose for mesh '{}': {}",
                                       meshPath, error);
                    }
                } else {
                    LUMA_USER_WARN("Animation", "Could not evaluate pose for mesh '{}': {}",
                                   meshPath, error);
                }
            }
            out.push_back(std::move(inst));
        };
        if (mr.UsesMeshAsset()) {
            appendMesh(mr.mesh, true, mr.materials);
        } else {
            appendMesh({}, true, mr.materials);
        }
        if (skeletalActor) {
            for (const std::string& path : mr.additionalSkeletalMeshes) {
                if (!path.empty() && path != mr.mesh) appendMesh(path, false, {});
            }
        }
    }
    // Native ProMesh actors (editable topology evaluated by Sync).
    auto proMeshes = scene.Registry().view<const TransformComponent, const ProMeshComponent>();
    for (Entity e : proMeshes) {
        if (scene.Registry().all_of<EditorHiddenComponent>(e)) continue;
        const auto it = m_proMeshes.find(static_cast<u32>(e));
        if (it == m_proMeshes.end() || it->second.failed || it->second.handle == kInvalidHandle ||
            it->second.sectionCount == 0) {
            continue;
        }
        SceneInstance inst;
        inst.model = proMeshes.get<const TransformComponent>(e).Matrix();
        inst.mesh = it->second.handle;
        inst.selected = isSelected(e);
        inst.sectionCount = it->second.sectionCount;
        const u32 slots = std::min(inst.sectionCount, kMaxSectionMaterials);
        for (u32 s = 0; s < slots; ++s) {
            const std::string base =
                s < it->second.materials.size() ? it->second.materials[s] : std::string{};
            inst.sectionMaterials[s] = base.empty() ? kDefaultMaterialHandle : HandleFor(base);
        }
        out.push_back(std::move(inst));
    }
    if (m_preview) {
        auto it = m_meshes.find(m_preview->first);
        if (it != m_meshes.end() && !it->second.failed) {
            SceneInstance inst;
            inst.model = m_preview->second;
            inst.mesh = it->second.handle;
            inst.selected = true;  // outlined, like Unreal's drop preview
            inst.sectionCount = it->second.sectionCount;
            const u32 slots = std::min(inst.sectionCount, kMaxSectionMaterials);
            for (u32 s = 0; s < slots; ++s) {
                inst.sectionMaterials[s] = s < it->second.sections.size()
                                               ? HandleFor(it->second.sections[s].defaultMaterial)
                                               : kDefaultMaterialHandle;
            }
            out.push_back(inst);
        }
    }
}

void MaterialSceneBridge::ApplyRootMotion(Scene& scene) {
    // Each delta is the hips' horizontal travel this frame in the clip's own
    // space; rotate it into the actor's facing (yaw) and add it to the actor's
    // position. The pin (PinRootMotionInPlace) keeps the hips planted on the
    // actor, so the character appears to walk forward rather than slide.
    for (const auto& [e, delta] : m_rootMotionDeltas) {
        if (!scene.IsValid(e)) continue;
        auto* transform = scene.Registry().try_get<TransformComponent>(e);
        if (transform == nullptr) continue;
        const f32 yaw = Math::Radians(transform->rotationEuler.y);
        const f32 c = std::cos(yaw), s = std::sin(yaw);
        // world = RotateY(yaw) * delta  (matches Math::RotateY, column-major).
        transform->position.x += delta.x * c + delta.z * s;
        transform->position.z += -delta.x * s + delta.z * c;
    }
    m_rootMotionDeltas.clear();
}

void MaterialSceneBridge::ResetRootMotion() {
    m_rootMotionDeltas.clear();
    m_rootMotionTime.clear();
}

void MaterialSceneBridge::SetPlacementPreview(std::string meshPath, const Math::Mat4& model) {
    m_preview.emplace(std::move(meshPath), model);
}

void MaterialSceneBridge::ClearPlacementPreview() { m_preview.reset(); }

void MaterialSceneBridge::OnTextureFileChanged(std::string_view virtualPath) {
    m_staleTextures.emplace_back(virtualPath);
}

void MaterialSceneBridge::OnMeshFileChanged(std::string_view meshPath) {
    // Released (the renderer frees it once no frame draws it) and re-read on
    // the next Sync.
    m_staleMeshes.emplace_back(meshPath);
}

void MaterialSceneBridge::OnSkeletonFileChanged() {
    for (const auto& [path, mesh] : m_meshes) {
        if (mesh.skeletal) m_staleMeshes.push_back(path);
    }
}

void MaterialSceneBridge::OnAnimationFileChanged(std::string_view animationPath) {
    m_staleAnimations.emplace_back(animationPath);
}

const MeshBounds* MaterialSceneBridge::Bounds(std::string_view meshPath) const {
    auto it = m_meshes.find(std::string(meshPath));
    return it != m_meshes.end() && !it->second.failed ? &it->second.bounds : nullptr;
}

const std::vector<MeshSectionInfo>* MaterialSceneBridge::Sections(std::string_view meshPath) const {
    auto it = m_meshes.find(std::string(meshPath));
    return it != m_meshes.end() && !it->second.failed ? &it->second.sections : nullptr;
}

const LumaSkeletonData* MaterialSceneBridge::LoadedSkeleton(std::string_view meshPath) const {
    auto it = m_meshes.find(std::string(meshPath));
    if (it == m_meshes.end() || it->second.failed || !it->second.skeleton) return nullptr;
    return &*it->second.skeleton;
}

const std::string* MaterialSceneBridge::LoadedSkeletonAssetPath(std::string_view meshPath) const {
    auto it = m_meshes.find(std::string(meshPath));
    if (it == m_meshes.end() || it->second.failed || it->second.skeletonAssetPath.empty())
        return nullptr;
    return &it->second.skeletonAssetPath;
}

void MaterialSceneBridge::EnsureMesh(std::string_view meshPath, SceneRenderer& renderer,
                                     const AssetPathResolver& paths,
                                     const AssetRegistry* assets) {
    if (!meshPath.empty()) {
        const bool skeletal = paths.ToFile(meshPath, {"lskmesh"}).has_value();
        SyncMesh(std::string(meshPath), renderer, paths, assets, skeletal);
    }
}

MeshHandle MaterialSceneBridge::MeshHandleFor(std::string_view meshPath) const {
    const auto it = m_meshes.find(std::string(meshPath));
    return it != m_meshes.end() && !it->second.failed ? it->second.handle : kInvalidHandle;
}

void MaterialSceneBridge::EnsureMaterial(std::string_view materialPath, SceneRenderer& renderer,
                                         Material::MaterialLibrary& library) {
    if (!materialPath.empty()) SyncMaterial(std::string(materialPath), renderer, library);
}

u32 MaterialSceneBridge::SectionCount(const MeshRendererComponent& mesh) const {
    if (!mesh.UsesMeshAsset()) return 1;
    auto it = m_meshes.find(mesh.mesh);
    return it != m_meshes.end() && !it->second.failed ? it->second.sectionCount : 1u;
}

MaterialHandle MaterialSceneBridge::HandleFor(std::string_view materialPath) const {
    auto it = m_materials.find(SlotKey(materialPath));
    return it != m_materials.end() && it->second.uploaded ? it->second.handle
                                                          : kDefaultMaterialHandle;
}

MaterialHandle MaterialSceneBridge::EnsureFlatMaterial(SceneRenderer& renderer,
                                                       Material::MaterialLibrary& library,
                                                       const Math::Vec3& color) {
    auto ch = [](f32 v) { return static_cast<u32>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); };
    const u32 key = (ch(color.x) << 16) | (ch(color.y) << 8) | ch(color.z);
    if (auto it = m_flatMaterials.find(key); it != m_flatMaterials.end()) return it->second;

    // A copy of the Default Material graph with its BaseColor overridden.
    Material::GraphMaterial mat = Material::GraphMaterial::MakeDefault();
    Material::ParameterOverride o;
    o.name = "BaseColor";
    o.kind = Material::ParameterOverride::Kind::Vector;
    o.vector = {color.x, color.y, color.z, 1.0f};
    std::vector<Material::ParameterOverride> overrides{o};

    GpuMaterialBuild build = BuildGpuMaterial(mat, &library, overrides, std::nullopt, std::nullopt,
                                              Shaders(library), "EditorFlat");
    MaterialHandle handle = kDefaultMaterialHandle;
    if (build.ok) {
        handle = renderer.UpdateMaterial(0xF1A7'0000'0000'0000ULL | key, build.gpu, build.block);
    } else {
        LUMA_LOG_WARN("Materials", "Flat editor material compile failed: {}", build.errors);
    }
    m_flatMaterials.emplace(key, handle);
    return handle;
}

void MaterialSceneBridge::SetLandscapeCacheParams(const Material::LandscapeHeightCacheParams& params,
                                                  bool resident,
                                                  const Material::LandscapeMaterialSpec* terrain) {
    m_landscapeCache = params;
    m_landscapeCacheResident = resident;
    m_landscapeTerrainSpecValid = terrain != nullptr;
    if (terrain) m_landscapeTerrainSpec = *terrain;
}

MaterialHandle MaterialSceneBridge::EnsureAssetBlendMaterial(const std::string& basePath,
                                                             const Material::AssetBlendSettings& settings,
                                                             SceneRenderer& renderer,
                                                             Material::MaterialLibrary& library) {
    const u64 key = AssetBlendKey(basePath, settings, m_landscapeCache,
                                  TerrainSpecHash(&m_landscapeTerrainSpec, m_landscapeTerrainSpecValid));
    if (auto it = m_assetBlendMaterials.find(key); it != m_assetBlendMaterials.end()) return it->second;

    // The base material wrapped with the contact blend toward the landscape.
    Material::GraphMaterial material;
    std::vector<Material::ParameterOverride> overrides;
    std::optional<f32> clip;
    std::optional<bool> twoSided;
    u64 version = 0;
    if (!ResolveGraph(basePath, library, material, overrides, clip, twoSided, version))
        material = Material::GraphMaterial::MakeDefault();
    Material::WrapMaterialWithAssetBlend(material, settings, m_landscapeCache,
                                         std::string(Material::kLandscapeHeightCachePath),
                                         m_landscapeTerrainSpecValid ? &m_landscapeTerrainSpec : nullptr);

    GpuMaterialBuild build = BuildGpuMaterial(material, &library, overrides, clip, twoSided,
                                              Shaders(library), "AssetBlend");
    MaterialHandle handle = kDefaultMaterialHandle;
    if (build.ok) {
        for (usize i = 0; i < build.gpu.textures.size(); ++i) {
            const std::string& texture = build.texturePaths[i];
            if (!texture.empty())
                build.gpu.textures[i].texture = SyncTexture(texture, renderer, library.Paths()).handle;
        }
        handle = renderer.UpdateMaterial(0xAB1E'0000'0000'0000ULL ^ key, build.gpu, build.block);
    } else {
        LUMA_LOG_WARN("Materials", "Asset-blend material compile failed for '{}': {}",
                      basePath.empty() ? std::string(Material::kDefaultMaterialPath) : basePath, build.errors);
    }
    m_assetBlendMaterials.emplace(key, handle);
    return handle;
}

MaterialHandle MaterialSceneBridge::AssetBlendHandle(const std::string& basePath,
                                                     const Material::AssetBlendSettings& settings) const {
    const auto it = m_assetBlendMaterials.find(
        AssetBlendKey(basePath, settings, m_landscapeCache,
                      TerrainSpecHash(&m_landscapeTerrainSpec, m_landscapeTerrainSpecValid)));
    return it == m_assetBlendMaterials.end() ? kInvalidHandle : it->second;
}

MaterialHandle MaterialSceneBridge::EnsureWaterscapeLitMaterial(SceneRenderer& renderer,
                                                                  const Material::MaterialLibrary& library,
                                                                  const MaterialParameterBlock& params) {
    if (m_waterscapeLitFailed) return kDefaultMaterialHandle;
    if (m_waterscapeLitMaterial != kInvalidHandle) {
        if (params != m_waterscapeLitParams) {
            m_waterscapeLitParams = params;
            renderer.UpdateMaterialParameters(m_waterscapeLitMaterial, params);
        }
        return m_waterscapeLitMaterial;
    }

    ShaderCompiler::Compiler& shaders = Shaders(library);
    auto buildSource = [](const char* passDefine, const char* stageDefine, const char* templateInclude) {
        std::string src;
        src += "#version 450\n";
        src += "#extension GL_GOOGLE_include_directive : require\n";
        src += "#extension GL_EXT_nonuniform_qualifier : require\n";
        src += std::string("#define ") + passDefine + " 1\n";
        src += std::string("#define ") + stageDefine + " 1\n";
        src += "#define LUMA_SHADING_MODEL 0\n";
        src += "#define LUMA_BLEND_TRANSLUCENT 1\n";
        src += "#define LUMA_TWO_SIDED 1\n";
        src += "#define LUMA_REFRACTION 1\n";
        src += "#include \"waterscape/WaterscapeLit.glsl\"\n";
        src += std::string("#include \"") + templateInclude + "\"\n";
        return src;
    };

    auto compileStage = [&](const std::string& source, ShaderCompiler::ShaderStage stage,
                            const char* name, std::vector<u32>& outSpirv, u64& outKey) -> bool {
        ShaderCompiler::CompileRequest req;
        req.source = source;
        req.stage = stage;
        req.name = name;
        ShaderCompiler::CompileResult res = shaders.CompileSync(req);
        if (!res.ok) {
            LUMA_LOG_WARN("Waterscape", "Waterscape Lit shader compile failed ({}): {}",
                          name, res.errors.empty() ? res.log : res.errors.front().second);
            return false;
        }
        outSpirv = std::move(res.spirv);
        outKey = res.key;
        return true;
    };

    CompiledMaterialGpu gpu;
    gpu.blend = GpuBlendMode::Translucent;
    gpu.shading = GpuShadingModel::DefaultLit;
    gpu.twoSided = true;
    gpu.usesRefraction = true;

    GpuShaderPair forwardPass;
    u64 k0 = 0, k1 = 0;
    if (!compileStage(buildSource("LUMA_PASS_FORWARD", "LUMA_STAGE_VERTEX", "material_template.vert"),
                      ShaderCompiler::ShaderStage::Vertex, "WaterscapeLit_Forward.vert",
                      forwardPass.vertex, k0) ||
        !compileStage(buildSource("LUMA_PASS_FORWARD", "LUMA_STAGE_PIXEL", "material_forward.frag"),
                      ShaderCompiler::ShaderStage::Fragment, "WaterscapeLit_Forward.frag",
                      forwardPass.fragment, k1)) {
        m_waterscapeLitFailed = true;
        return kDefaultMaterialHandle;
    }
    forwardPass.key = k0 ^ (k1 * 1099511628211ull);
    gpu.passes[static_cast<usize>(GpuPass::Forward)] = std::move(forwardPass);

    GpuShaderPair selPass;
    u64 sk0 = 0, sk1 = 0;
    if (compileStage(buildSource("LUMA_PASS_SELECTION", "LUMA_STAGE_VERTEX", "material_template.vert"),
                     ShaderCompiler::ShaderStage::Vertex, "WaterscapeLit_Selection.vert",
                     selPass.vertex, sk0) &&
        compileStage(buildSource("LUMA_PASS_SELECTION", "LUMA_STAGE_PIXEL", "material_selection.frag"),
                     ShaderCompiler::ShaderStage::Fragment, "WaterscapeLit_Selection.frag",
                     selPass.fragment, sk1)) {
        selPass.key = sk0 ^ (sk1 * 1099511628211ull);
        gpu.passes[static_cast<usize>(GpuPass::SelectionMask)] = std::move(selPass);
    }

    gpu.shaderKey = gpu.passes[static_cast<usize>(GpuPass::Forward)]->key;
    m_waterscapeLitParams = params;
    m_waterscapeLitMaterial = renderer.UpdateMaterial(0x7A7E'1170'0000'0001ull, gpu, params);
    if (m_waterscapeLitMaterial == kInvalidHandle) m_waterscapeLitMaterial = kDefaultMaterialHandle;
    return m_waterscapeLitMaterial;
}

MaterialHandle MaterialSceneBridge::EnsureWaterscapeUnderwaterMaterial(SceneRenderer& renderer,
                                                                         const Material::MaterialLibrary& library,
                                                                         const MaterialParameterBlock& params) {
    if (m_waterscapeUnderwaterFailed) return kInvalidHandle;
    if (m_waterscapeUnderwaterMaterial != kInvalidHandle) {
        if (params != m_waterscapeUnderwaterParams) {
            m_waterscapeUnderwaterParams = params;
            renderer.UpdateMaterialParameters(m_waterscapeUnderwaterMaterial, params);
        }
        return m_waterscapeUnderwaterMaterial;
    }

    ShaderCompiler::Compiler& shaders = Shaders(library);
    auto buildSource = [](const char* stageDefine, const char* templateInclude) {
        std::string src;
        src += "#version 450\n";
        src += "#extension GL_GOOGLE_include_directive : require\n";
        src += "#extension GL_EXT_nonuniform_qualifier : require\n";
        src += "#define LUMA_PASS_POSTPROCESS 1\n";
        src += std::string("#define ") + stageDefine + " 1\n";
        src += "#define LUMA_SHADING_MODEL 0\n";
        src += "#define LUMA_BLEND_OPAQUE 1\n";
        src += "#include \"material_params.glsl\"\n";
        src += "#include \"material_functions.glsl\"\n";
        src += "#include \"waterscape/WaterscapeUnderwater.glsl\"\n";
        src += std::string("#include \"") + templateInclude + "\"\n";
        return src;
    };

    auto compileStage = [&](const std::string& source, ShaderCompiler::ShaderStage stage,
                            const char* name, std::vector<u32>& outSpirv, u64& outKey) -> bool {
        ShaderCompiler::CompileRequest req;
        req.source = source;
        req.stage = stage;
        req.name = name;
        ShaderCompiler::CompileResult res = shaders.CompileSync(req);
        if (!res.ok) {
            LUMA_LOG_WARN("Waterscape", "Waterscape Underwater shader compile failed ({}): {}",
                          name, res.errors.empty() ? res.log : res.errors.front().second);
            return false;
        }
        outSpirv = std::move(res.spirv);
        outKey = res.key;
        return true;
    };

    CompiledMaterialGpu gpu;
    gpu.blend = GpuBlendMode::Opaque;
    gpu.shading = GpuShadingModel::DefaultLit;
    gpu.ppLocation = GpuPostProcessLocation::BeforeTonemapping;
    gpu.ppPriority = 100;

    GpuShaderPair ppPass;
    u64 k0 = 0, k1 = 0;
    if (!compileStage(buildSource("LUMA_STAGE_VERTEX", "material_template.vert"),
                      ShaderCompiler::ShaderStage::Vertex, "WaterscapeUnderwater.vert",
                      ppPass.vertex, k0) ||
        !compileStage(buildSource("LUMA_STAGE_PIXEL", "material_postprocess.frag"),
                      ShaderCompiler::ShaderStage::Fragment, "WaterscapeUnderwater.frag",
                      ppPass.fragment, k1)) {
        m_waterscapeUnderwaterFailed = true;
        return kInvalidHandle;
    }
    ppPass.key = k0 ^ (k1 * 1099511628211ull);
    gpu.passes[static_cast<usize>(GpuPass::PostProcess)] = std::move(ppPass);
    gpu.shaderKey = gpu.passes[static_cast<usize>(GpuPass::PostProcess)]->key;

    m_waterscapeUnderwaterParams = params;
    m_waterscapeUnderwaterMaterial = renderer.UpdateMaterial(0x7A7E'1170'0000'0002ull, gpu, params);
    return m_waterscapeUnderwaterMaterial;
}

void MaterialSceneBridge::Clear(SceneRenderer& renderer) {
    for (auto& [id, mesh] : m_meshes) {
        if (mesh.handle != kInvalidHandle) renderer.ReleaseMesh(mesh.handle);
    }
    for (auto& [id, mesh] : m_proMeshes) {
        if (mesh.handle != kInvalidHandle) renderer.ReleaseMesh(mesh.handle);
    }
    for (auto& [path, tex] : m_textures) {
        if (tex.handle != kInvalidHandle) renderer.ReleaseTexture(tex.handle);
    }
    for (auto& [path, material] : m_materials) {
        if (material.uploaded && material.handle != kDefaultMaterialHandle) {
            renderer.ReleaseMaterial(material.handle);
        }
    }
    for (auto& [key, handle] : m_assetBlendMaterials) {
        if (handle != kDefaultMaterialHandle && handle != kInvalidHandle) renderer.ReleaseMaterial(handle);
    }
    if (m_waterscapeLitMaterial != kInvalidHandle && m_waterscapeLitMaterial != kDefaultMaterialHandle) {
        renderer.ReleaseMaterial(m_waterscapeLitMaterial);
    }
    m_waterscapeLitMaterial = kInvalidHandle;
    m_waterscapeLitFailed = false;
    if (m_waterscapeUnderwaterMaterial != kInvalidHandle && m_waterscapeUnderwaterMaterial != kDefaultMaterialHandle) {
        renderer.ReleaseMaterial(m_waterscapeUnderwaterMaterial);
    }
    m_waterscapeUnderwaterMaterial = kInvalidHandle;
    m_waterscapeUnderwaterFailed = false;
    m_assetBlendMaterials.clear();
    m_meshes.clear();
    m_proMeshes.clear();
    m_textures.clear();
    m_materials.clear();
    m_staleTextures.clear();
    m_staleMeshes.clear();
    m_animations.clear();
    m_staleAnimations.clear();
}

}  // namespace Luma::SceneRender
