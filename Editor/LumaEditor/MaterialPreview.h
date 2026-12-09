#pragma once

#include <bit>
#include <filesystem>
#include <unordered_map>
#include <string_view>
#include <span>
#include <vector>

#include "Luma/Asset/AssetId.h"
#include "Luma/Asset/AssetRegistry.h"
#include "Luma/SceneRender/MaterialSceneBridge.h"
#include "LumeXSpriteMaterials.h"
#include "Luma/LumeX/Runtime/LumeXService.h"
#include "Luma/Material/MaterialLibrary.h"
#include "Luma/RHI/Renderer.h"
#include "Luma/Scene/Scene.h"

namespace Luma {
namespace Rendering {
class VulkanDeferredRenderer;
}
struct LumaSkeletonData;

enum class PreviewShape { Sphere, Cube, Plane, Cylinder };

// A rig control drawn as a world-space wireframe gizmo over the character
// (Rig Builder). `shape`: 0 circle, 1 box, 2 sphere, 3 diamond, 4 arrow,
// 5 locator (matches Rig::RigControlShape). `size` is the control radius.
struct PreviewControlMarker {
    Math::Vec3 position{};
    Math::Vec3 color{0.96f, 0.55f, 0.14f};
    Math::Vec3 normal{0, 1, 0};  // ring axis (the bone direction)
    f32 size = 0.1f;
    int shape = 0;
};

// The editor's preview scene: one actor in a studio setup (sky light plus a
// key sun, no grid) rendered by a dedicated deferred renderer, so material
// and mesh previews use exactly the viewport's shaders. Drives the Material
// Editor viewport (Render) and the Content Browser's GPU thumbnails
// (Capture*).
class MaterialPreview {
public:
    MaterialPreview(Rendering::VulkanDeferredRenderer& renderer,
                    Material::MaterialLibrary& library);

    // Renders `materialPath` on `shape`, orbiting by yaw/pitch (radians), at
    // width x height; `sky` = HDRI backdrop (blurred) + its lighting (else a
    // dark studio); `floor` = a M_GridBox floor cube under the mesh.
    // Returns the UI texture showing the result.
    //
    // `key` (non-zero) identifies the preview (one per editor). Each keyed
    // preview keeps its own snapshot and re-renders only when its inputs
    // change: material / texture / mesh content (the renderer's content
    // revision after syncing), shape, orbit, size, sky, floor. After a change
    // it keeps rendering kSettleFrames frames so auto exposure converges.
    // key 0 renders every call into the shared viewport texture.
    TextureHandle Render(std::string_view materialPath, PreviewShape shape, f32 yaw, f32 pitch,
                         u32 width, u32 height, bool sky = true, bool floor = true, u64 key = 0);
    // Renders a mesh asset in the interactive studio scene, including skinned
    // meshes in their imported reference pose.
    TextureHandle RenderMesh(std::string_view meshPath, std::string_view animationPath,
                             f64 animationTime, f32 yaw, f32 pitch,
                             f32 zoom, f32 panX, f32 panY,
                             u32 width, u32 height, bool showSky = true,
                             bool showFloor = true, bool postProcessing = true,
                             int lightingMode = 0, u64 key = 0,
                             std::span<const Math::Mat4> localPose = {});

    // Renders an otherwise empty HDR-lit preview scene with a single floor cube.
    // Used by authoring tools that draw their own overlays (such as LumeX).
    TextureHandle RenderFloor(std::string_view materialPath, f32 floorSize,
                              const Math::Vec3& eye, const Math::Vec3& target,
                              u32 width, u32 height, u64 key);
    // Renders a full 3D + volumetric LumeX preview scene (floor, sky, 3D meshes,
    // volumetric fire/smoke, ribbons/trails/beams, and sprites) via Vulkan.
    TextureHandle RenderLumeXScene(std::span<const LumeX::RenderParticleSprite> particles,
                                   const AssetPathResolver& paths,
                                   const Math::Vec3& eye, const Math::Vec3& target,
                                   u32 width, u32 height, bool showFloor, u64 key);
    // Renders a character in its reference (bind) pose for the Rig Builder, with
    // an optional cyan bone overlay built from its skeleton. `additionalMeshes`
    // are the actor's extra skeletal parts (a split joints/surface import renders
    // whole). `showMesh` false hides the character's surfaces (the camera still
    // frames them), leaving the bone overlay and floor. A non-skeletal or
    // unresolved mesh renders just the studio. Keyed and interactive like
    // RenderMesh.
    // `localPose` (optional) poses the character to those per-joint local
    // transforms (e.g. a retargeted animation frame); empty = reference pose.
    TextureHandle RenderCharacter(std::string_view meshPath,
                                  std::span<const std::string> additionalMeshes, f32 yaw, f32 pitch,
                                  f32 zoom, f32 panX, f32 panY, u32 width, u32 height,
                                  bool showMesh, bool showSkeleton, bool showGrid,
                                  std::span<const PreviewControlMarker> controls = {},
                                  std::span<const Math::Mat4> localPose = {}, u64 key = 0);
    // Frees a keyed preview's snapshot (its editor closed).
    void Release(u64 key);
    // GPU frames rendered by Render (tests: idle previews render nothing).
    u64 RenderedFrames() const { return m_renderedFrames; }
    static constexpr u32 kSettleFrames = 45;

    // Square RGBA8 captures (top row first) for thumbnails.
    bool CaptureMaterial(std::string_view materialPath, u32 size, std::vector<u8>& outRgba);
    bool CaptureMesh(std::string_view meshPath, u32 size, std::vector<u8>& outRgba);
    bool CaptureSkeleton(std::string_view skeletalMeshPath,
                         const std::filesystem::path& skeletonFile, u32 size,
                         std::vector<u8>& outRgba);
    void SetAssetRegistry(const AssetRegistry* assets) noexcept { m_assetRegistry = assets; }
    // External file changes (the preview has its own GPU copies).
    void OnTextureFileChanged(std::string_view virtualPath) {
        m_bridge.OnTextureFileChanged(virtualPath);
    }
    void OnMeshFileChanged(std::string_view meshPath) { m_bridge.OnMeshFileChanged(meshPath); }

    // CaptureMaterial written to a PNG.
    bool Capture(std::string_view materialPath, const std::filesystem::path& png, u32 size);

    // Camera of the most recent RenderCharacter/RenderMesh frame, so a caller
    // (the Rig Builder) can project world points into its viewport and drive a
    // transform gizmo that lines up with the rendered image. Updated even when
    // a frame is served from cache. `GizmoScale` is a world length that draws
    // the gizmo at a roughly constant on-screen size for the last framing.
    const Math::Mat4& LastView() const noexcept { return m_lastView; }
    const Math::Mat4& LastProjection() const noexcept { return m_lastProj; }
    f32 LastGizmoScale() const noexcept { return m_lastGizmoScale; }

private:
    // Points the actor at `materialPath` on a primitive or `mesh`, then
    // renders one frame orbiting the actor's bounds.
    // Returns false when `key`'s inputs are unchanged and settled (nothing
    // rendered; its snapshot is current).
    bool RenderFrame(f32 yaw, f32 pitch, u32 width, u32 height, f32 deltaSeconds, u64 key = 0,
                     u64 requestHash = 0, f32 zoom = 1.0f,
                     f32 panX = 0.0f, f32 panY = 0.0f,
                     const Math::Vec3* cameraEye = nullptr, const Math::Vec3* cameraTarget = nullptr);
    bool CaptureSquare(u32 size, std::vector<u8>& outRgba);
    // Fills m_skeletonLines with the skeleton's bone segments (bind pose) and
    // points m_view.overlayLines at them; clears the overlay and returns false
    // for an empty or malformed skeleton.
    bool BuildSkeletonOverlay(const LumaSkeletonData& skeleton);
    // Appends the skeleton's bone segments to m_skeletonLines (without touching
    // m_view). `localOverride` (optional, one per joint) poses the bones instead
    // of the bind pose. Returns whether any segment was added.
    bool AppendSkeletonLines(const LumaSkeletonData& skeleton,
                             std::span<const Math::Mat4> localOverride = {});
    // Appends each control's wireframe gizmo (shape/size/color) to m_skeletonLines.
    void AppendControlLines(std::span<const PreviewControlMarker> controls);
    // Capture size: the renderer's current size (no G-buffer rebuild when
    // the Material Editor is showing), 256 x 256 before its first frame.
    void CaptureExtent(u32& width, u32& height) const;

    Rendering::VulkanDeferredRenderer& m_renderer;
    Material::MaterialLibrary& m_library;
    const AssetRegistry* m_assetRegistry = nullptr;
    SceneRender::MaterialSceneBridge m_bridge;
    Scene m_scene;
    Entity m_actor = kNullEntity;
    Entity m_floor = kNullEntity;  // M_GridBox cube under the actor (interactive previews only)
    bool m_showFloor = false;
    std::string m_floorMaterial;
    f32 m_floorSize = 0.0f;
    bool m_hideActor = false;  // RenderCharacter with showMesh off: drop the actor's draws
    f32 m_fovY = 0.5f;  // vertical FOV of the next frame (Render: wide; captures: narrow)
    std::vector<SceneInstance> m_instances;
    std::vector<LineVertex> m_skeletonLines;
    std::vector<LumeXSpriteParticle> m_lumexSprites;
    Editor::LumeXSpriteMaterialTable m_lumexSpriteMaterials;
    std::vector<LumeXMeshParticle> m_lumexMeshes;
    std::vector<LumeXSegmentParticle> m_lumexSegments;
    std::vector<LumeXVolumetricParticle> m_lumexVolumetric;
    SceneView m_view;
    struct KeyState {
        u64 hash = 0;    // request + content revision of the last render
        u32 settle = 0;  // frames still to render after the last change
    };
    std::unordered_map<u64, KeyState> m_keys;
    u64 m_renderedFrames = 0;
    // Camera of the last frame (see LastView/LastProjection/LastGizmoScale).
    Math::Mat4 m_lastView = Math::Mat4::Identity();
    Math::Mat4 m_lastProj = Math::Mat4::Identity();
    f32 m_lastGizmoScale = 0.2f;
};

}  // namespace Luma
