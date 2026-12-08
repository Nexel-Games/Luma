#include "MaterialPreview.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <map>

#include "Luma/Core/Log.h"
#include "Luma/LumeX/Runtime/LumeXRenderGeometry.h"
#include "Luma/LumeX/Settings/LumeXProjectSettings.h"
#include "Luma/Rendering/Vulkan/VulkanDeferredRenderer.h"
#include "Luma/Renderer/DeferredSceneView.h"
#include "Luma/Scene/Components.h"

#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4505)
#endif
#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

namespace Luma {
namespace {

constexpr f32 kFovY = 0.5f;          // thumbnails: narrow lens, little perspective distortion
constexpr f32 kPreviewFovY = 0.95f;  // interactive preview: wider lens, more depth (UE-like)
// Thumbnails view the actor slightly from above and to the side.
constexpr f32 kThumbnailYaw = 0.6f;
constexpr f32 kThumbnailPitch = 0.3f;
// The preview's default material (engine content,
// Content/Engine/Materials/M_GridBox_Default.lmat): the floor, and whatever
// is previewed without a material.
constexpr std::string_view kPreviewDefaultMaterial = "/Engine/Materials/M_GridBox_Default";
constexpr std::string_view kFloorMaterial = kPreviewDefaultMaterial;

std::string OrPreviewDefault(std::string_view materialPath) {
    return materialPath.empty() ? std::string(kPreviewDefaultMaterial) : std::string(materialPath);
}

MeshPrimitive ToPrimitive(PreviewShape shape) {
    switch (shape) {
        case PreviewShape::Cube: return MeshPrimitive::Cube;
        case PreviewShape::Plane: return MeshPrimitive::Plane;
        case PreviewShape::Cylinder: return MeshPrimitive::Cylinder;
        case PreviewShape::Sphere: break;
    }
    return MeshPrimitive::Sphere;
}

}  // namespace

MaterialPreview::MaterialPreview(Rendering::VulkanDeferredRenderer& renderer,
                                 Material::MaterialLibrary& library)
    : m_renderer(renderer), m_library(library) {
    m_actor = m_scene.CreateEntity("PreviewActor");
    m_scene.Registry().emplace<MeshRendererComponent>(m_actor);
    m_floor = m_scene.CreateEntity("PreviewFloor");

    m_view.sky.enabled = true;
    // A lone actor has nothing to shadow; cascades fitted to such a small
    // frustum only add self-shadowing artifacts.
    m_view.lighting.sunShadows = false;
    m_view.grid.enabled = false;
    // Auto exposure as in the viewport; captures snap it (delta time 0).
    m_view.viewMode = ViewMode::Lit;
    m_view.fovYRadians = m_fovY;
    m_view.nearZ = 0.05f;
    m_view.farZ = 200.0f;
}

bool MaterialPreview::RenderFrame(f32 yaw, f32 pitch, u32 width, u32 height,
                                  f32 deltaSeconds, u64 key, u64 requestHash,
                                  f32 zoom, f32 panX, f32 panY,
                                  const Math::Vec3* cameraEye, const Math::Vec3* cameraTarget) {
    width = std::max(width, 1u);
    height = std::max(height, 1u);
    // Skeletal meshes need the registry to resolve their skeleton GUID before
    // the preview bridge can accept and upload their geometry.
    m_bridge.Sync(m_scene, m_renderer, m_library, m_assetRegistry);

    // Frame the actor's bounding sphere.
    const auto& mr = m_scene.Registry().get<MeshRendererComponent>(m_actor);
    Math::Vec3 center{0.0f, 0.0f, 0.0f};
    f32 radius = 0.75f;  // unit primitives
    if (mr.UsesMeshAsset()) {
        if (const SceneRender::MeshBounds* b = m_bridge.Bounds(mr.mesh)) {
            center = (b->min + b->max) * 0.5f;
            const Math::Vec3 extent = (b->max - b->min) * 0.5f;
            radius = std::max(std::sqrt(Math::Dot(extent, extent)), 1e-3f);
        }
    }
    // Floor: a flat M_GridBox cube whose top touches the bottom of the actor.
    {
        auto& reg = m_scene.Registry();
        if (m_showFloor) {
            f32 bottom = center.y - 0.5f;  // unit primitives span [-0.5, 0.5]
            if (mr.UsesMeshAsset()) {
                if (const SceneRender::MeshBounds* b = m_bridge.Bounds(mr.mesh)) bottom = b->min.y;
            }
            const f32 size = radius * 14.0f, thickness = radius * 0.1f;
            auto& floorMesh = reg.emplace_or_replace<MeshRendererComponent>(m_floor);
            floorMesh.primitive = MeshPrimitive::Cube;
            floorMesh.materials = {std::string(kFloorMaterial)};
            auto& xf = reg.get_or_emplace<TransformComponent>(m_floor);
            xf.position = {center.x, bottom - thickness * 0.5f - 0.001f, center.z};
            xf.scale = {size, thickness, size};
        } else {
            reg.remove<MeshRendererComponent>(m_floor);
        }
    }
    // Again with the floor placed: its material becomes resident too.
    m_bridge.Sync(m_scene, m_renderer, m_library);
    m_bridge.FinishCompiles(m_renderer, m_library);  // a preview shows the material, not a placeholder
    m_bridge.BuildInstances(m_scene, kNullEntity, m_instances);
    if (m_hideActor) {
        // The actor draws mesh assets; the floor is a primitive (no mesh handle).
        std::erase_if(m_instances,
                      [](const SceneInstance& instance) { return instance.mesh != kInvalidHandle; });
    }
    // Camera for this framing. Computed here (before the cache early-out below)
    // and stored so LastView/LastProjection stay current even when the frame is
    // served from cache -- the Rig Builder projects/gizmos against these.
    const f32 aspectC = static_cast<f32>(width) / static_cast<f32>(height);
    const f32 halfFovC =
        std::min(m_fovY, 2.0f * std::atan(std::tan(m_fovY * 0.5f) * aspectC)) * 0.5f;
    const f32 distanceC = radius / std::sin(halfFovC) * 1.08f * std::clamp(zoom, 0.2f, 8.0f);
    const Math::Vec3 toEyeC = Math::Normalize(Math::Vec3(
        std::cos(pitch) * std::sin(yaw), std::sin(pitch), std::cos(pitch) * std::cos(yaw)));
    const Math::Vec3 rightC =
        Math::Normalize(Math::Cross(Math::Vec3(0.0f, 1.0f, 0.0f), toEyeC));
    const Math::Vec3 upC = Math::Normalize(Math::Cross(toEyeC, rightC));
    const Math::Vec3 targetC = (cameraEye && cameraTarget)
                                   ? *cameraTarget
                                   : (center + rightC * (panX * radius) + upC * (panY * radius));
    const Math::Vec3 eyeC = (cameraEye && cameraTarget)
                                ? *cameraEye
                                : (targetC + toEyeC * distanceC);
    const Math::Vec3 toEye = Math::Normalize(eyeC - targetC);
    const Math::Vec3 diffC = eyeC - targetC;
    const f32 distEff = std::sqrt(Math::Dot(diffC, diffC));
    const f32 nearC = cameraEye && cameraTarget
                          ? 0.05f
                          : std::max(distEff - radius * 4.0f, 0.05f);
    const f32 farC = std::max(distEff + radius * 8.0f + 50.0f, 200.0f);
    m_lastView = Math::LookAt(eyeC, targetC, Math::Vec3(0.0f, 1.0f, 0.0f));
    m_lastProj = Math::PerspectiveForViewport(m_fovY, static_cast<f32>(width),
                                              static_cast<f32>(height), nearC, farC);
    // World length that keeps the gizmo ~12% of the viewport height on screen.
    m_lastGizmoScale = std::max(2.0f * distEff * std::tan(m_fovY * 0.5f) * 0.12f, 1e-3f);
    if (key != 0) {
        // Content is synced now: any material / texture / mesh change bumped
        // the renderer's content revision.
        const u64 hash = requestHash ^ (m_renderer.ContentRevision() * 0x9E3779B97F4A7C15ull);
        KeyState& state = m_keys[key];
        if (state.hash != hash) {
            state.hash = hash;
            state.settle = kSettleFrames;
        }
        if (state.settle == 0 && m_renderer.SnapshotTexture(key) != 0) return false;
        if (state.settle > 0) --state.settle;
        m_renderer.SetSnapshotTarget(key);
    }
    // Reuse the camera computed above (stored in m_lastView/m_lastProj).
    const Math::Vec3 eye = eyeC;
    const Math::Vec3 target = targetC;
    m_view.view = m_lastView;
    // Studio key light that follows the camera: above and to the left of the
    // view, so the visible side is always lit (the captured sky fills in).
    {
        const Math::Vec3 right =
            Math::Normalize(Math::Cross(Math::Vec3(0.0f, 1.0f, 0.0f), toEye));
        const Math::Vec3 keyLight = Math::Normalize(toEye * 0.8f + Math::Vec3(0.0f, 0.9f, 0.0f) -
                                                    right * 0.6f);
        m_view.sky.sunDirection = keyLight;
        m_view.lighting.sunDirection = keyLight;
    }
    m_view.instances = m_instances.data();
    m_view.instanceCount = static_cast<u32>(m_instances.size());
    m_view.nearZ = nearC;
    m_view.farZ = farC;

    Renderer2::DeferredSceneView frame;
    frame.cameraPosition = eye;
    frame.cameraDirection = Math::Normalize(target - eye);
    frame.viewMatrix = m_view.view;
    frame.projectionMatrix = m_lastProj;
    frame.viewProjectionMatrix = frame.projectionMatrix * frame.viewMatrix;
    frame.fov = m_fovY;
    m_view.fovYRadians = m_fovY;
    frame.nearPlane = m_view.nearZ;
    frame.farPlane = m_view.farZ;
    frame.width = width;
    frame.height = height;
    frame.deltaTime = deltaSeconds;
    frame.sceneData = &m_view;
    frame.lightingParams = &m_view.lighting;

    m_renderer.SetViewportDimensions(static_cast<i32>(width), static_cast<i32>(height));
    m_renderer.PrepareScene();
    m_renderer.RenderScene(frame);
    ++m_renderedFrames;
    return true;
}

void MaterialPreview::Release(u64 key) {
    m_keys.erase(key);
    m_renderer.ReleaseSnapshot(key);
}

TextureHandle MaterialPreview::Render(std::string_view materialPath, PreviewShape shape,
                                      f32 yaw, f32 pitch, u32 width, u32 height, bool sky,
                                      bool floor, u64 key) {
    auto& mr = m_scene.Registry().get<MeshRendererComponent>(m_actor);
    mr.mesh.clear();
    mr.primitive = ToPrimitive(shape);
    mr.materials = {OrPreviewDefault(materialPath)};
    m_view.sky.enabled = sky;  // off: dark backdrop, hemisphere ambient
    m_showFloor = floor;
    m_fovY = kPreviewFovY;
    // Everything that decides the image besides content (revision added in
    // RenderFrame after syncing).
    u64 hash = std::hash<std::string_view>{}(materialPath);
    auto mix = [&hash](u64 v) { hash ^= v + 0x9E3779B97F4A7C15ull + (hash << 6) + (hash >> 2); };
    mix(static_cast<u64>(shape));
    mix(std::bit_cast<u32>(yaw));
    mix(std::bit_cast<u32>(pitch));
    mix((static_cast<u64>(width) << 32) | height);
    mix((sky ? 1u : 0u) | (floor ? 2u : 0u));
    // Interactive: exposure adapts over frames like the viewport.
    RenderFrame(yaw, pitch, width, height, 1.0f / 60.0f, key, hash);
    m_view.sky.enabled = true;  // thumbnails always use the sky
    m_showFloor = false;        // ... and no floor
    m_fovY = kFovY;             // ... and the narrow lens
    if (key != 0) {
        if (const TextureHandle snapshot = m_renderer.SnapshotTexture(key)) return snapshot;
    }
    return m_renderer.GetViewportTextureHandle();
}

TextureHandle MaterialPreview::RenderMesh(std::string_view meshPath, std::string_view animationPath,
                                          f64 animationTime, f32 yaw, f32 pitch,
                                          f32 zoom, f32 panX, f32 panY,
                                          u32 width, u32 height,
                                          bool showSky, bool showFloor,
                                          bool postProcessing, int lightingMode, u64 key,
                                          std::span<const Math::Mat4> localPose) {
    auto& mr = m_scene.Registry().get<MeshRendererComponent>(m_actor);
    mr.mesh = std::string(meshPath);
    mr.materials.clear();
    auto& registry = m_scene.Registry();
    if (!localPose.empty()) {
        registry.remove<AnimationPlayerComponent>(m_actor);
        auto& overridePose = registry.get_or_emplace<AnimationPoseOverrideComponent>(m_actor);
        overridePose.localTransforms.assign(localPose.begin(), localPose.end());
    } else {
        registry.remove<AnimationPoseOverrideComponent>(m_actor);
    }
    if (localPose.empty() && animationPath.empty()) {
        registry.remove<AnimationPlayerComponent>(m_actor);
    } else if (localPose.empty()) {
        auto& player = registry.get_or_emplace<AnimationPlayerComponent>(m_actor);
        player.clip = std::string(animationPath);
        player.timeSeconds = animationTime;
        player.looping = true;
    }
    m_view.sky.enabled = showSky;
    m_showFloor = showFloor;
    m_view.postProcess.bloomEnabled = postProcessing;
    m_view.postProcess.autoExposure = postProcessing;
    m_view.lighting.sunIntensity = lightingMode == 0 ? 3.0f : 5.0f;
    m_view.lighting.iblIntensity = lightingMode == 0 ? 1.0f : 1.35f;
    m_fovY = kPreviewFovY;
    u64 hash = std::hash<std::string_view>{}(meshPath);
    hash ^= std::hash<std::string_view>{}(animationPath) + 0x9E3779B97F4A7C15ull + (hash << 6) + (hash >> 2);
    hash ^= std::bit_cast<u64>(animationTime) + 0x9E3779B97F4A7C15ull + (hash << 6) + (hash >> 2);
    hash ^= std::bit_cast<u32>(yaw) + 0x9E3779B97F4A7C15ull + (hash << 6) + (hash >> 2);
    hash ^= std::bit_cast<u32>(pitch) + 0x9E3779B97F4A7C15ull + (hash << 6) + (hash >> 2);
    hash ^= std::bit_cast<u32>(zoom) + 0x9E3779B97F4A7C15ull + (hash << 6) + (hash >> 2);
    hash ^= std::bit_cast<u32>(panX) + 0x9E3779B97F4A7C15ull + (hash << 6) + (hash >> 2);
    hash ^= std::bit_cast<u32>(panY) + 0x9E3779B97F4A7C15ull + (hash << 6) + (hash >> 2);
    for (const Math::Mat4& transform : localPose)
        for (f32 value : transform.m)
            hash ^= std::bit_cast<u32>(value) + 0x9E3779B97F4A7C15ull + (hash << 6) + (hash >> 2);
    hash ^= static_cast<u64>(showSky) << 1;
    hash ^= static_cast<u64>(showFloor) << 2;
    hash ^= static_cast<u64>(postProcessing) << 3;
    hash ^= static_cast<u64>(lightingMode) << 4;
    hash ^= (static_cast<u64>(width) << 32) | height;
    RenderFrame(yaw, pitch, width, height, 1.0f / 60.0f, key, hash, zoom, panX, panY);
    if (key != 0) {
        if (const TextureHandle snapshot = m_renderer.SnapshotTexture(key)) return snapshot;
    }
    return m_renderer.GetViewportTextureHandle();
}

TextureHandle MaterialPreview::RenderFloor(std::string_view materialPath, f32 floorSize,
                                           const Math::Vec3& eye, const Math::Vec3& target,
                                           u32 width, u32 height, u64 key) {
    auto& registry = m_scene.Registry();
    auto& mesh = registry.get<MeshRendererComponent>(m_actor);
    mesh.mesh.clear();
    mesh.primitive = MeshPrimitive::Cube;
    mesh.materials = {std::string(materialPath)};
    auto& transform = registry.get_or_emplace<TransformComponent>(m_actor);
    transform.position = {0.0f, -0.05f, 0.0f};
    transform.scale = {std::max(floorSize, 0.1f), 0.1f, std::max(floorSize, 0.1f)};
    m_hideActor = false;
    m_showFloor = false;
    m_floorMaterial.clear();
    m_floorSize = std::max(floorSize, 0.1f);
    m_view.sky.enabled = true;
    m_fovY = 0.95f;
    u64 hash = std::hash<std::string_view>{}(materialPath);
    hash ^= std::bit_cast<u32>(floorSize) + 0x9E3779B97F4A7C15ull + (hash << 6) + (hash >> 2);
    for (f32 v : {eye.x, eye.y, eye.z, target.x, target.y, target.z})
        hash ^= std::bit_cast<u32>(v) + 0x9E3779B97F4A7C15ull + (hash << 6) + (hash >> 2);
    hash ^= (static_cast<u64>(width) << 32) | height;
    m_renderer.SetEnvironmentBlur(1.0f);
    RenderFrame(0.0f, 0.0f, width, height, 1.0f / 60.0f, key, hash,
                1.0f, 0.0f, 0.0f, &eye, &target);
    m_renderer.SetEnvironmentBlur(-1.0f);
    if (key != 0) {
        if (const TextureHandle snapshot = m_renderer.SnapshotTexture(key)) return snapshot;
    }
    return m_renderer.GetViewportTextureHandle();
}

TextureHandle MaterialPreview::RenderLumeXScene(std::span<const LumeX::RenderParticleSprite> particles,
                                                const AssetPathResolver& paths,
                                                const Math::Vec3& eye, const Math::Vec3& target,
                                                u32 width, u32 height, bool showFloor, u64 key) {
    auto& registry = m_scene.Registry();
    auto& mesh = registry.get<MeshRendererComponent>(m_actor);
    mesh.mesh.clear();
    mesh.primitive = MeshPrimitive::Cube;
    mesh.materials = {"/Engine/Materials/M_GridBox"};
    auto& transform = registry.get_or_emplace<TransformComponent>(m_actor);
    transform.position = {0.0f, -0.05f, 0.0f};
    transform.scale = {120.0f, 0.1f, 120.0f};
    m_hideActor = !showFloor;
    m_showFloor = false;
    m_floorMaterial.clear();
    m_floorSize = 120.0f;
    m_view.sky.enabled = true;
    m_fovY = 0.95f;

    m_lumexSprites.clear();
    m_lumexSpriteMaterials.Clear();
    m_lumexMeshes.clear();
    m_lumexSegments.clear();
    m_lumexVolumetric.clear();

    const auto& lps = LumeX::LumeXProjectSettings::Global();
    LumeXVolumetricSettings volSettings;
    volSettings.enabled = lps.enableVolumetricEffects;
    volSettings.volumeResolution = lps.volumetricMaxResolution;
    volSettings.resolutionScale = lps.volumetricResolutionScale;
    volSettings.temporalAccumulation = lps.enableVolumetricTemporal;
    volSettings.lodDistance = lps.volumetricLodDistance;
    volSettings.memoryBudgetMB = lps.volumetricMemoryBudgetMB;
    volSettings.gpuBudgetMs = lps.volumetricGpuBudgetMs;
    bool hasVolSettings = false;

    std::map<const LumeX::LumeXEmitterAsset*, std::pair<MeshHandle, MaterialHandle>> emitterAssets;
    auto resolveEmitter = [&](const LumeX::LumeXEmitterAsset* cfg, bool loadMesh) -> std::pair<MeshHandle, MaterialHandle> {
        if (!cfg) return {kInvalidHandle, kDefaultMaterialHandle};
        auto [it, inserted] = emitterAssets.try_emplace(cfg);
        if (inserted) {
            if (loadMesh && !cfg->meshPath.empty() && cfg->meshPath != "/Engine/BasicShapes/Cube.lumesh") {
                m_bridge.EnsureMesh(cfg->meshPath, m_renderer, paths, m_assetRegistry);
            }
            if (!cfg->materialPath.empty()) {
                m_bridge.EnsureMaterial(cfg->materialPath, m_renderer, m_library);
            }
            const MeshHandle mh = (!loadMesh || cfg->meshPath.empty() || cfg->meshPath == "/Engine/BasicShapes/Cube.lumesh")
                                      ? kInvalidHandle
                                      : m_bridge.MeshHandleFor(cfg->meshPath);
            const MaterialHandle math = cfg->materialPath.empty() ? kDefaultMaterialHandle
                                                                  : m_bridge.HandleFor(cfg->materialPath);
            it->second = {mh, math};
        }
        return it->second;
    };

    for (const auto& sp : particles) {
        const auto* cfg = sp.emitterConfig;
        if (sp.renderer == LumeX::RendererKind::Mesh) {
            if (!cfg || cfg->meshPath.empty() || m_lumexMeshes.size() >= 2048) continue;
            const auto [mh, math] = resolveEmitter(cfg, true);
            if (cfg->meshPath != "/Engine/BasicShapes/Cube.lumesh" && mh == kInvalidHandle) continue;
            LumeXMeshParticle inst;
            const Math::Vec3 scale{std::max(0.005f, sp.size.x),
                                   std::max(0.005f, sp.size.y),
                                   std::max(0.005f, sp.size.x)};
            inst.model = Math::Translate(sp.position) *
                         Math::RotateZ(sp.rotation3D.z) * Math::RotateY(sp.rotation3D.y) * Math::RotateX(sp.rotation3D.x) *
                         Math::Scale(scale);
            inst.mesh = mh;
            inst.primitive = MeshPrimitive::Cube;
            inst.material = math;
            inst.color = sp.color;
            inst.castShadows = cfg->meshCastShadows;
            inst.receiveLighting = cfg->meshReceiveLighting;
            m_lumexMeshes.push_back(inst);
            continue;
        }
        if (sp.renderer == LumeX::RendererKind::Volumetric && lps.enableVolumetricEffects) {
            const auto [mh, math] = resolveEmitter(cfg, false);
            LumeXVolumetricParticle vp;
            vp.position = sp.position;
            vp.radius = std::max(0.05f, std::max(sp.size.x, sp.size.y) * 0.5f * (cfg ? cfg->volumetricRadiusMultiplier : 1.0f));
            vp.anisotropicScale = sp.anisotropicScale;
            vp.density = sp.density;
            vp.color = sp.color;
            vp.emission = sp.emission;
            vp.temperature = sp.temperature;
            vp.normalizedAge = sp.normalizedAge;
            vp.falloffMode = cfg ? static_cast<u32>(cfg->volumetricDensityFalloff) : 0u;
            vp.noiseStrength = cfg ? cfg->volumetricNoiseStrength : 0.35f;
            vp.noiseFrequency = cfg ? cfg->volumetricNoiseFrequency : 1.5f;
            vp.material = math;
            m_lumexVolumetric.push_back(vp);
            if (cfg && !hasVolSettings) {
                hasVolSettings = true;
                volSettings.volumeResolution = std::min(lps.volumetricMaxResolution, cfg->volumetricResolution);
                volSettings.rayMarchSteps = cfg->volumetricRayMarchSteps;
                volSettings.maxRayDistance = cfg->volumetricMaxRayDistance;
                volSettings.scatteringStrength = cfg->volumetricScatteringStrength;
                volSettings.absorptionStrength = cfg->volumetricAbsorptionStrength;
                volSettings.emissionMultiplier = cfg->volumetricEmissionMultiplier;
                volSettings.anisotropy = cfg->volumetricAnisotropy;
                volSettings.shadowQuality = static_cast<u32>(cfg->volumetricShadowQuality);
                volSettings.noiseStrength = cfg->volumetricNoiseStrength;
                volSettings.noiseFrequency = cfg->volumetricNoiseFrequency;
                volSettings.temporalAccumulation = cfg->volumetricTemporalAccumulation && lps.enableVolumetricTemporal;
                volSettings.distanceLod = cfg->volumetricDistanceLod;
                volSettings.lodDistance = cfg->volumetricLodDistance;
            }
            continue;
        }
        if (sp.renderer == LumeX::RendererKind::Ribbon ||
            sp.renderer == LumeX::RendererKind::Trail ||
            sp.renderer == LumeX::RendererKind::Beam) {
            continue;
        }
        const auto [mh, math] = resolveEmitter(cfg, false);
        LumeXSpriteParticle rp;
        rp.position = sp.position;
        rp.normalizedAge = sp.normalizedAge;
        rp.color = sp.color;
        rp.size = sp.size;
        rp.rotation = sp.rotation;
        rp.material = math;
        rp.flipbookCols = cfg ? cfg->flipbookCols : 1u;
        rp.flipbookRows = cfg ? cfg->flipbookRows : 1u;
        rp.flipbookFps = cfg ? cfg->flipbookFps : 12.0f;
        rp.subImageIndex = sp.subImageIndex;
        if (cfg) rp.spriteMaterial = m_lumexSpriteMaterials.IndexFor(*cfg, math, m_bridge, m_renderer, paths);
        m_lumexSprites.push_back(rp);
    }

    std::vector<LumeX::RenderParticleSegment> segs;
    std::vector<LumeX::RenderParticleSprite> spVec(particles.begin(), particles.end());
    LumeX::BuildRenderSegments(spVec, segs);
    for (const auto& s : segs) {
        LumeXSegmentParticle lsp;
        lsp.start = s.start;
        lsp.end = s.end;
        lsp.color = s.color;
        lsp.width = s.width;
        m_lumexSegments.push_back(lsp);
    }

    m_view.particles = m_lumexSprites.data();
    m_view.particleCount = static_cast<u32>(m_lumexSprites.size());
    m_view.spriteMaterials = m_lumexSpriteMaterials.Materials().data();
    m_view.spriteMaterialCount = static_cast<u32>(m_lumexSpriteMaterials.Materials().size());
    m_view.meshParticles = m_lumexMeshes.data();
    m_view.meshParticleCount = static_cast<u32>(m_lumexMeshes.size());
    m_view.segmentParticles = m_lumexSegments.data();
    m_view.segmentParticleCount = static_cast<u32>(m_lumexSegments.size());
    m_view.volumetricParticles = m_lumexVolumetric.data();
    m_view.volumetricParticleCount = static_cast<u32>(m_lumexVolumetric.size());
    m_view.volumetricSettings = volSettings;

    static u64 s_lumexPreviewSeq = 0;
    const u64 hash = (++s_lumexPreviewSeq) ^ (static_cast<u64>(width) << 32) ^ height;
    m_renderer.SetEnvironmentBlur(1.0f);
    RenderFrame(0.0f, 0.0f, width, height, 1.0f / 60.0f, key, hash,
                1.0f, 0.0f, 0.0f, &eye, &target);
    m_renderer.SetEnvironmentBlur(-1.0f);

    m_view.particles = nullptr;
    m_view.particleCount = 0;
    m_view.meshParticles = nullptr;
    m_view.meshParticleCount = 0;
    m_view.segmentParticles = nullptr;
    m_view.segmentParticleCount = 0;
    m_view.volumetricParticles = nullptr;
    m_view.volumetricParticleCount = 0;

    if (key != 0) {
        if (const TextureHandle snapshot = m_renderer.SnapshotTexture(key)) return snapshot;
    }
    return m_renderer.GetViewportTextureHandle();
}

TextureHandle MaterialPreview::RenderCharacter(std::string_view meshPath,
                                               std::span<const std::string> additionalMeshes,
                                               f32 yaw, f32 pitch, f32 zoom, f32 panX, f32 panY,
                                               u32 width, u32 height, bool showMesh,
                                               bool showSkeleton, bool showGrid,
                                               std::span<const PreviewControlMarker> controls,
                                               std::span<const Math::Mat4> localPose, u64 key) {
    auto& registry = m_scene.Registry();
    auto& mr = registry.get<MeshRendererComponent>(m_actor);
    mr.mesh = std::string(meshPath);
    mr.skeletal = true;
    mr.materials.clear();
    // Render the whole assembly: a character imported as split parts (e.g.
    // joints + surface) carries the rest here, sharing this actor's transform.
    mr.additionalSkeletalMeshes.assign(additionalMeshes.begin(), additionalMeshes.end());
    // A supplied pose (a retargeted animation frame) overrides the skeleton's
    // local transforms; otherwise the reference (bind) pose, with no clip.
    registry.remove<AnimationPlayerComponent>(m_actor);
    if (!localPose.empty()) {
        auto& override = registry.get_or_emplace<AnimationPoseOverrideComponent>(m_actor);
        override.localTransforms.assign(localPose.begin(), localPose.end());
    } else {
        registry.remove<AnimationPoseOverrideComponent>(m_actor);
    }

    m_view.sky.enabled = false;  // dark studio, matching the shell viewport
    m_showFloor = showGrid;
    m_view.postProcess.bloomEnabled = true;
    m_view.postProcess.autoExposure = true;
    m_view.lighting.sunIntensity = 3.0f;
    m_view.lighting.iblIntensity = 1.0f;
    m_fovY = kPreviewFovY;

    // Make the mesh (and its skeleton GUID) resident so the bridge resolves the
    // skeleton, then build the overlay from it. Sync is idempotent; RenderFrame
    // syncs again before drawing.
    m_bridge.Sync(m_scene, m_renderer, m_library, m_assetRegistry);
    m_skeletonLines.clear();
    m_view.overlayLines = nullptr;
    m_view.overlayLineVertexCount = 0;
    bool haveSkeleton = false;
    if (showSkeleton) {
        // The parts share one rig; use whichever part resolved its skeleton.
        const LumaSkeletonData* skeleton = m_bridge.LoadedSkeleton(meshPath);
        for (const std::string& part : additionalMeshes) {
            if (skeleton) break;
            skeleton = m_bridge.LoadedSkeleton(part);
        }
        if (skeleton) haveSkeleton = AppendSkeletonLines(*skeleton, localPose);
    }
    const bool haveControls = !controls.empty();
    if (haveControls) AppendControlLines(controls);
    if (!m_skeletonLines.empty()) {
        m_view.overlayLines = m_skeletonLines.data();
        m_view.overlayLineVertexCount = static_cast<u32>(m_skeletonLines.size());
    }

    u64 hash = std::hash<std::string_view>{}(meshPath);
    auto mix = [&hash](u64 v) { hash ^= v + 0x9E3779B97F4A7C15ull + (hash << 6) + (hash >> 2); };
    for (const std::string& part : additionalMeshes) mix(std::hash<std::string>{}(part));
    mix(std::bit_cast<u32>(yaw));
    mix(std::bit_cast<u32>(pitch));
    mix(std::bit_cast<u32>(zoom));
    mix(std::bit_cast<u32>(panX));
    mix(std::bit_cast<u32>(panY));
    mix((static_cast<u64>(width) << 32) | height);
    mix((showSkeleton ? 1u : 0u) | (haveSkeleton ? 2u : 0u) | (showGrid ? 4u : 0u) |
        (showMesh ? 8u : 0u));
    // Controls change the overlay: fold their count and each marker into the hash.
    mix(static_cast<u64>(controls.size()) << 1 | (haveControls ? 1u : 0u));
    for (const PreviewControlMarker& m : controls) {
        mix(std::bit_cast<u32>(m.position.x) ^ (std::bit_cast<u64>(static_cast<f64>(m.position.y)) << 1));
        mix(std::bit_cast<u32>(m.position.z) ^ (static_cast<u64>(m.shape) << 8) ^
            std::bit_cast<u32>(m.size));
    }
    // The pose changes every animation frame: fold it in so the snapshot re-renders.
    mix(static_cast<u64>(localPose.size()));
    for (const Math::Mat4& m : localPose) {
        mix(std::bit_cast<u32>(m.m[12]) ^ (static_cast<u64>(std::bit_cast<u32>(m.m[13])) << 20) ^
            (static_cast<u64>(std::bit_cast<u32>(m.m[14])) << 40));
        mix(std::bit_cast<u32>(m.m[0]) ^ (static_cast<u64>(std::bit_cast<u32>(m.m[5])) << 16) ^
            (static_cast<u64>(std::bit_cast<u32>(m.m[1])) << 32));
    }
    m_hideActor = !showMesh;
    RenderFrame(yaw, pitch, width, height, 1.0f / 60.0f, key, hash, zoom, panX, panY);
    m_hideActor = false;

    // Drop the overlay pointer so it cannot dangle into a later preview.
    m_view.overlayLines = nullptr;
    m_view.overlayLineVertexCount = 0;

    if (key != 0) {
        if (const TextureHandle snapshot = m_renderer.SnapshotTexture(key)) return snapshot;
    }
    return m_renderer.GetViewportTextureHandle();
}

void MaterialPreview::CaptureExtent(u32& width, u32& height) const {
    width = m_renderer.ViewportWidth() > 0 ? static_cast<u32>(m_renderer.ViewportWidth()) : 256u;
    height = m_renderer.ViewportHeight() > 0 ? static_cast<u32>(m_renderer.ViewportHeight()) : 256u;
}

bool MaterialPreview::CaptureSquare(u32 size, std::vector<u8>& outRgba) {
    // Capture at the renderer's current size (no G-buffer rebuild per
    // thumbnail): a centered square crop, box-filtered down to `size`.
    std::vector<u8> frame;
    u32 width = 0, height = 0;
    if (!m_renderer.ReadFinalImage(frame, width, height) || width == 0 || height == 0) {
        return false;
    }
    const u32 side = std::min(width, height);
    const u32 x0 = (width - side) / 2;
    const u32 y0 = (height - side) / 2;
    outRgba.assign(static_cast<usize>(size) * size * 4, 0);
    const f32 scale = static_cast<f32>(side) / static_cast<f32>(size);
    for (u32 y = 0; y < size; ++y) {
        for (u32 x = 0; x < size; ++x) {
            const u32 sx0 = x0 + static_cast<u32>(x * scale);
            const u32 sy0 = y0 + static_cast<u32>(y * scale);
            const u32 sx1 = std::max(sx0 + 1, x0 + static_cast<u32>((x + 1) * scale));
            const u32 sy1 = std::max(sy0 + 1, y0 + static_cast<u32>((y + 1) * scale));
            u32 sum[4] = {0, 0, 0, 0};
            u32 count = 0;
            for (u32 sy = sy0; sy < sy1 && sy < height; ++sy) {
                for (u32 sx = sx0; sx < sx1 && sx < width; ++sx) {
                    const u8* p = &frame[(static_cast<usize>(sy) * width + sx) * 4];
                    for (int c = 0; c < 4; ++c) sum[c] += p[c];
                    ++count;
                }
            }
            u8* out = &outRgba[(static_cast<usize>(y) * size + x) * 4];
            for (int c = 0; c < 4; ++c) out[c] = static_cast<u8>(sum[c] / std::max(count, 1u));
        }
    }
    return true;
}

bool MaterialPreview::CaptureMaterial(std::string_view materialPath, u32 size,
                                      std::vector<u8>& outRgba) {
    auto& mr = m_scene.Registry().get<MeshRendererComponent>(m_actor);
    mr.mesh.clear();
    mr.primitive = MeshPrimitive::Sphere;
    mr.skeletal = false;
    mr.materials = {OrPreviewDefault(materialPath)};
    m_skeletonLines.clear();
    m_view.overlayLines = nullptr;
    m_view.overlayLineVertexCount = 0;
    u32 w = 0, h = 0;
    CaptureExtent(w, h);
    // Two frames: the first captures the sky light; exposure snaps (dt 0).
    RenderFrame(kThumbnailYaw, kThumbnailPitch, w, h, 0.0f);
    RenderFrame(kThumbnailYaw, kThumbnailPitch, w, h, 0.0f);
    return CaptureSquare(size, outRgba);
}

bool MaterialPreview::CaptureMesh(std::string_view meshPath, u32 size, std::vector<u8>& outRgba) {
    auto& mr = m_scene.Registry().get<MeshRendererComponent>(m_actor);
    mr.mesh = std::string(meshPath);
    mr.materials.clear();
    mr.skeletal = meshPath.ends_with(".lskmesh");
    m_skeletonLines.clear();
    m_view.overlayLines = nullptr;
    m_view.overlayLineVertexCount = 0;
    u32 w = 0, h = 0;
    CaptureExtent(w, h);
    RenderFrame(kThumbnailYaw, kThumbnailPitch, w, h, 0.0f);
    if (!m_bridge.Bounds(meshPath)) return false;  // mesh failed to load
    RenderFrame(kThumbnailYaw, kThumbnailPitch, w, h, 0.0f);
    return CaptureSquare(size, outRgba);
}

bool MaterialPreview::AppendSkeletonLines(const LumaSkeletonData& skeleton,
                                          std::span<const Math::Mat4> localOverride) {
    if (skeleton.joints.empty()) return false;
    const bool posed = localOverride.size() == skeleton.joints.size();

    // Joint positions = origin of each joint's component-space transform (bind,
    // or the posed local transform when `localOverride` is supplied).
    std::vector<Math::Mat4> componentTransforms(skeleton.joints.size(), Math::Mat4::Identity());
    std::vector<Math::Vec3> jointPositions(skeleton.joints.size());
    for (usize i = 0; i < skeleton.joints.size(); ++i) {
        const LumaJoint& joint = skeleton.joints[i];
        const Math::Mat4& local = posed ? localOverride[i] : joint.localBindTransform;
        if (joint.parentIndex >= 0) {
            const usize parent = static_cast<usize>(joint.parentIndex);
            if (parent >= i) return false;  // joints must precede their children
            componentTransforms[i] = componentTransforms[parent] * local;
        } else {
            componentTransforms[i] = local;
        }
        const Math::Mat4& transform = componentTransforms[i];
        jointPositions[i] = {transform.m[12], transform.m[13], transform.m[14]};
    }

    const usize before = m_skeletonLines.size();
    m_skeletonLines.reserve(before + skeleton.joints.size() * 2);
    const Math::Vec3 boneColor{0.12f, 0.92f, 1.0f};
    for (usize i = 0; i < skeleton.joints.size(); ++i) {
        const i32 parent = skeleton.joints[i].parentIndex;
        if (parent < 0) continue;
        m_skeletonLines.push_back({jointPositions[static_cast<usize>(parent)], boneColor});
        m_skeletonLines.push_back({jointPositions[i], boneColor});
    }
    return m_skeletonLines.size() > before;
}

bool MaterialPreview::BuildSkeletonOverlay(const LumaSkeletonData& skeleton) {
    m_skeletonLines.clear();
    m_view.overlayLines = nullptr;
    m_view.overlayLineVertexCount = 0;
    if (!AppendSkeletonLines(skeleton)) return false;
    m_view.overlayLines = m_skeletonLines.data();
    m_view.overlayLineVertexCount = static_cast<u32>(m_skeletonLines.size());
    return true;
}

void MaterialPreview::AppendControlLines(std::span<const PreviewControlMarker> controls) {
    auto seg = [this](const Math::Vec3& a, const Math::Vec3& b, const Math::Vec3& c) {
        m_skeletonLines.push_back({a, c});
        m_skeletonLines.push_back({b, c});
    };
    auto cross = [](const Math::Vec3& a, const Math::Vec3& b) {
        return Math::Vec3{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
    };
    auto norm = [](const Math::Vec3& v) {
        const f32 l = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
        return l > 1e-6f ? Math::Vec3{v.x / l, v.y / l, v.z / l} : Math::Vec3{0, 1, 0};
    };
    // A ring of `kRingSegments` segments in the plane spanned by u,v, centered p.
    constexpr int kRingSegments = 18;
    auto ring = [&](const Math::Vec3& p, const Math::Vec3& u, const Math::Vec3& v, f32 r,
                    const Math::Vec3& c) {
        Math::Vec3 prev = p + u * r;
        for (int s = 1; s <= kRingSegments; ++s) {
            const f32 a = static_cast<f32>(s) / kRingSegments * 6.2831853f;
            const Math::Vec3 next = p + u * (std::cos(a) * r) + v * (std::sin(a) * r);
            seg(prev, next, c);
            prev = next;
        }
    };
    for (const PreviewControlMarker& m : controls) {
        const Math::Vec3 p = m.position;
        const Math::Vec3 c = m.color;
        const f32 r = std::max(m.size, 0.01f);
        // An orthonormal basis with `n` as the ring axis (the bone direction):
        // u,v span the plane the ring lives in, so it encircles the limb.
        const Math::Vec3 n = norm(m.normal);
        const Math::Vec3 ref = std::abs(n.y) < 0.95f ? Math::Vec3{0, 1, 0} : Math::Vec3{1, 0, 0};
        const Math::Vec3 u = norm(cross(ref, n));
        const Math::Vec3 v = cross(n, u);
        switch (m.shape) {
            case 1: {  // Box: a wire cube aligned to the bone (hands / feet)
                const Math::Vec3 ax[3] = {u, n, v};
                Math::Vec3 k[8];
                for (int i = 0; i < 8; ++i) {
                    const f32 su = (i & 1) ? r : -r, sn = (i & 2) ? r : -r, sv = (i & 4) ? r : -r;
                    k[i] = p + ax[0] * su + ax[1] * sn + ax[2] * sv;
                }
                const int edges[12][2] = {{0, 1}, {1, 3}, {3, 2}, {2, 0}, {4, 5}, {5, 7},
                                          {7, 6}, {6, 4}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
                for (const auto& e : edges) seg(k[e[0]], k[e[1]], c);
                break;
            }
            case 3: {  // Diamond: a small octahedron (pole vectors)
                const Math::Vec3 t = p + n * r, b = p - n * r;
                const Math::Vec3 pts[4] = {p + u * r, p + v * r, p - u * r, p - v * r};
                for (int i = 0; i < 4; ++i) {
                    seg(pts[i], pts[(i + 1) % 4], c);
                    seg(t, pts[i], c);
                    seg(b, pts[i], c);
                }
                break;
            }
            case 4: {  // Arrow: a ground ring with an up arrow (root control)
                ring(p, u, v, r, c);
                const Math::Vec3 up{0, 1, 0};
                const Math::Vec3 side{1, 0, 0};
                const Math::Vec3 tip = p + up * (r * 1.6f);
                seg(p, tip, c);
                seg(tip, tip - up * (r * 0.5f) + side * (r * 0.35f), c);
                seg(tip, tip - up * (r * 0.5f) - side * (r * 0.35f), c);
                break;
            }
            case 5:  // Locator: a 3-axis cross
                seg(p - u * r, p + u * r, c);
                seg(p - n * r, p + n * r, c);
                seg(p - v * r, p + v * r, c);
                break;
            case 2:  // Sphere: two perpendicular rings (head / neck)
                ring(p, u, v, r, c);
                ring(p, u, n, r, c);
                break;
            default:  // Circle: one ring encircling the bone (FK control)
                ring(p, u, v, r, c);
                break;
        }
    }
}

bool MaterialPreview::CaptureSkeleton(std::string_view skeletalMeshPath,
                                      const std::filesystem::path& skeletonFile, u32 size,
                                      std::vector<u8>& outRgba) {
    const auto skeleton = LumaSkeletonIO::ReadSkeleton(skeletonFile);
    if (!skeleton || skeleton->joints.empty()) return false;
    std::string validationError;
    if (!skeleton->IsValid(&validationError)) return false;

    auto& mr = m_scene.Registry().get<MeshRendererComponent>(m_actor);
    mr.mesh = std::string(skeletalMeshPath);
    mr.skeletal = true;
    mr.materials.clear();
    mr.additionalSkeletalMeshes.clear();

    if (!BuildSkeletonOverlay(*skeleton)) return false;

    u32 width = 0, height = 0;
    CaptureExtent(width, height);
    RenderFrame(kThumbnailYaw, kThumbnailPitch, width, height, 0.0f);
    if (!m_bridge.Bounds(skeletalMeshPath)) {
        m_view.overlayLines = nullptr;
        m_view.overlayLineVertexCount = 0;
        return false;
    }
    RenderFrame(kThumbnailYaw, kThumbnailPitch, width, height, 0.0f);
    const bool captured = CaptureSquare(size, outRgba);
    m_view.overlayLines = nullptr;
    m_view.overlayLineVertexCount = 0;
    return captured;
}

bool MaterialPreview::Capture(std::string_view materialPath, const std::filesystem::path& png,
                              u32 size) {
    std::vector<u8> rgba;
    if (!CaptureMaterial(materialPath, size, rgba)) return false;
    return stbi_write_png(png.string().c_str(), static_cast<int>(size), static_cast<int>(size), 4,
                          rgba.data(), static_cast<int>(size * 4)) != 0;
}

}  // namespace Luma
