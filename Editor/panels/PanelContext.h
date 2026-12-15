#pragma once

#include <filesystem>
#include <functional>
#include <span>
#include <optional>
#include <string>
#include <vector>

#include "Luma/Asset/AssetId.h"
#include "Luma/Math/Math.h"
#include "Luma/Scene/Scene.h"
#include "Luma/Slate/Context.h"

namespace Luma::Material {
class MaterialLibrary;
}
namespace Luma::Jobs {
class JobSystem;
}
namespace Luma::Tasks {
class TaskManager;
}
namespace Luma::Audio {
class AudioPreview;
}

namespace Luma {
// Forward declarations keep PanelContext.h lightweight; only the panels that
// actually touch the gizmo need to include the full TransformGizmo header.
class TransformGizmo;
class Renderer;
class AssetRegistry;
}  // namespace Luma

namespace Luma::Editor::Panels {

using GizmoPtr = Luma::TransformGizmo*;

// One material slot of a static mesh, as the Inspector shows it.
struct MeshSlotInfo {
    std::string name;             // "Paint", "Element 0"
    std::string defaultMaterial;  // the mesh's own material (virtual path) or ""
};

// Inspector property-edit activity accumulated over one frame: InspectorRows ORs
// into it as it draws each property row. EditorScreen resets it before the dock
// draws and reads it afterwards, turning one finished edit (a scrub, a typed
// value, a toggle, a colour pick) into a single global undo step.
struct PropertyEditSignal {
    bool changed = false;      // a property row's value changed this frame
    bool dragStarted = false;  // a numeric scrub began
    bool dragEnded = false;    // a numeric scrub ended
    bool active = false;       // an edit is still in progress (e.g. colour picker open)
};

struct PanelContext {
    // Renderer for uploading dynamic textures (e.g. asset thumbnails).
    Renderer* renderer = nullptr;

    // Asset index (rooted at the project's Content/ folder). Panels that
    // pick assets read the texture list from this.
    AssetRegistry* assetRegistry = nullptr;

    // Scene + ECS the panels drive.
    Scene* scene = nullptr;
    bool canSave = true;
    // True while Play-in-editor is running. The viewport then shows the game
    // camera, so editor-only viewport controls (orbit/pan/zoom navigation, the
    // transform gizmo, click-to-pick selection) are suppressed — they must not
    // bleed into the game view.
    bool playing = false;
    Entity* selected = nullptr;        // outliner sets, inspector + gizmo read

    // Orbit camera (viewport + inspector preview).
    f32* camYaw = nullptr;
    f32* camPitch = nullptr;
    f32* camDistance = nullptr;
    Math::Vec3* camTarget = nullptr;
    f32 fovY = 0.9f;
    f32 nearZ = 0.1f;
    f32 farZ = 500.0f;
    Math::Mat4* view = nullptr;        // rebuilt each BuildSceneView
    f32* gizmoScale = nullptr;

    // Gizmo (viewport hosts it; selection feeds it).
    GizmoPtr gizmo = nullptr;
    // Scene-authored UI drawn over the rendered scene but beneath viewport
    // chrome and gizmos.
    std::function<void(Slate::Context&, const Slate::Rect&)> drawViewportCanvas;

    // EditorScreen hooks (lightweight callbacks so panels don't have to
    // know about the EditorScreen type).
    // Outliner's Place Actors menu: instantiate the EntityTemplates() entry `id`.
    std::function<void(const std::string& templateId)> onCreateEntity;
    std::function<void()> onSaveScene;     // File menu "Save Scene"
    std::function<void()> onCreateLandscape;
    bool landscapeMode = false;
    // Landscape mode viewport input: the pointer ray every frame it is over the
    // viewport (brush cursor), each frame of a left-drag stroke (`invert` =
    // Shift held: lower / the tool's opposite, as in Unreal), and the release.
    std::function<void(const Math::Vec3& origin, const Math::Vec3& direction)> onLandscapeHover;
    std::function<void(const Math::Vec3& origin, const Math::Vec3& direction, bool invert)> onLandscapeStroke;
    std::function<void()> onLandscapeStrokeEnd;

    // ProMesh mode: the viewport drives the transform gizmo against the
    // editable geometry selection (independent of the actor transform), and
    // clicks pick vertices / edges / faces instead of actors.
    bool proMeshMode = false;
    bool proMeshHasTarget = false;          // a ProMesh actor is being edited
    bool proMeshHasSelection = false;       // geometry selection is non-empty
    Math::Vec3 proMeshPivot{0.0f, 0.0f, 0.0f};  // world-space pivot of the selection
    // Gizmo manipulation of the geometry selection: `mode` 0 = translate,
    // 1 = rotate, 2 = scale (matches GizmoMode).
    std::function<void(const Math::Vec3& position, const Math::Vec3& rotationEuler,
                       const Math::Vec3& scale, int mode)>
        onProMeshGizmoDrag;
    std::function<void()> onProMeshGizmoBegin;
    std::function<void(bool committed)> onProMeshGizmoEnd;
    std::function<void(const Math::Vec3& origin, const Math::Vec3& direction, bool additive)>
        onProMeshPickRay;
    // Marquee box-select: the viewport reports the combined view-projection matrix
    // and the drag rectangle in NDC (x,y in [-1,1]); the owner selects every
    // element whose projected point falls inside. `additive` adds to the current
    // selection, `subtract` removes, neither replaces.
    std::function<void(const Math::Mat4& viewProj, const Math::Vec2& ndcMin,
                       const Math::Vec2& ndcMax, bool additive, bool subtract)>
        onProMeshBoxSelect;
    // A selection-set op from the viewport right-click menu. Op codes: 0 Grow,
    // 1 Shrink, 2 Linked, 3 Inner, 4 Loop X, 5 Loop Y, 6 Loop Z.
    std::function<void(int op)> onProMeshSelectOp;
    // ProMesh primitive placement (Create grid): while proMeshPlacing is true a
    // hover reports the pointer ray every frame (for the ghost preview) and a
    // left click (released without dragging) drops the armed primitive there,
    // instead of picking geometry. The owner shows Accept / Cancel afterwards.
    bool proMeshPlacing = false;
    std::function<void(const Math::Vec3& origin, const Math::Vec3& direction)> onProMeshPlaceHover;
    std::function<void(const Math::Vec3& origin, const Math::Vec3& direction)> onProMeshPlaceClick;
    // A just-dropped primitive is awaiting Accept / Cancel: the viewport runs a
    // transform gizmo on it (at proMeshPlacePivot, the actor's world position)
    // and reports the delta so the owner moves the actor.
    bool proMeshPlacePending = false;
    Math::Vec3 proMeshPlacePivot{0.0f, 0.0f, 0.0f};      // the actor's position
    Math::Vec3 proMeshPlaceRotation{0.0f, 0.0f, 0.0f};   // its rotation (degrees)
    Math::Vec3 proMeshPlaceScale{1.0f, 1.0f, 1.0f};      // its scale
    std::function<void(const Math::Vec3& position, const Math::Vec3& rotationEuler,
                       const Math::Vec3& scale, int mode)>
        onProMeshPlaceGizmo;
    std::function<void()> onProMeshPlaceGizmoBegin;
    std::function<void(bool committed)> onProMeshPlaceGizmoEnd;

    // Edit handles of the selected actor drawn in the viewport (e.g. the
    // control points of a Waterscape river / lake spline), in world space. The
    // viewport hit-tests them before the transform gizmo; a left-drag moves
    // the grabbed handle across the horizontal plane through it (Ctrl: up and
    // down on a camera-facing vertical plane) and reports every new position.
    // The change goes through the Inspector's property-edit undo (one step per
    // drag). onViewportHandleHover reports the hovered / dragged index (-1 none)
    // so the owner can highlight it.
    std::function<std::vector<Math::Vec3>()> viewportHandles;
    std::function<void(u32 index, const Math::Vec3& world)> onViewportHandleMoved;
    std::function<void(i32 index)> onViewportHandleHover;
    // A handle was clicked (it becomes the selected sub-element, e.g. one
    // spline point).
    std::function<void(i32 index)> onViewportHandleSelect;
    // Selected sub-element of the selected actor: while subTargetPosition
    // returns true the transform gizmo sits on it and moves it (translate
    // only) instead of the actor; onSubTargetMoved gets each new world
    // position (one undo step per drag, through the property-edit signal).
    std::function<bool(Math::Vec3& world)> subTargetPosition;
    std::function<void(const Math::Vec3& world)> onSubTargetMoved;

    // Point placement (spline tools, e.g. "Create New River Body"): while
    // placementActive() is true a left click in the viewport (released without
    // dragging) calls onPlacementClick with the pointer ray instead of picking
    // an actor, and onPlacementHover gets the ray every frame (zero direction =
    // pointer outside the view) for a preview. The gizmo and edit handles are
    // off meanwhile; the owner ends the mode (Enter / Esc / a button).
    std::function<bool()> placementActive;
    std::function<void(const Math::Vec3& origin, const Math::Vec3& direction)> onPlacementClick;
    std::function<void(const Math::Vec3& origin, const Math::Vec3& direction)> onPlacementHover;

    // Content Browser right-click menu "GET > Import to Current Folder":
    // opens a native file picker and imports the chosen files into `folder`
    // (empty = content root), then rescans the registry. Implemented by
    // EditorScreen; panels just invoke it.
    std::function<void(const std::filesystem::path& folder)> onImportAssets;
    // Reimport an asset that has a .meta (Content Browser context menu).
    std::function<void(const std::filesystem::path& asset)> onReimport;
    // True when the asset's recorded source no longer matches its .meta.
    std::function<bool(const std::filesystem::path& asset)> sourceChanged;
    // One-shot sound preview. Null when no device is available.
    Audio::AudioPreview* audioPreview = nullptr;

    // Content Browser: create an empty scene asset in `folder`; move a file
    // or folder to the platform recycle bin (recoverable); reveal a path in
    // the system file browser.
    std::function<void(const std::filesystem::path& folder)> onCreateScene;
    std::function<void(const std::filesystem::path& path)> onDeleteAsset;
    // An asset or folder was renamed in the Content Browser (virtual paths,
    // extension-less; folders too): references to it should follow.
    std::function<void(const std::string& oldPath, const std::string& newPath)> onAssetRenamed;
    std::function<void(const std::filesystem::path& path)> onRevealInExplorer;

    // World Outliner entity actions (EditorScreen owns naming, selection
    // and camera state): duplicate (selects the copy), delete, and frame
    // the entity in the viewport.
    std::function<void(Entity)> onDuplicateEntity;
    std::function<void(Entity)> onDeleteEntity;
    std::function<void(Entity)> onFocusEntity;
    // Double-click an actor to open its dedicated asset editor, when one exists.
    std::function<void(Entity)> onOpenEntity;
    std::function<void(Entity)> onCutEntities;
    std::function<void(Entity)> onCopyEntities;
    // `asChild` pastes under the actor; otherwise as a sibling (or at the root
    // when `entity` is null, the empty-space menu).
    std::function<void(Entity, bool asChild)> onPasteEntities;
    std::function<bool()> canPasteEntities;
    std::function<void(Entity)> onCreateChild;
    std::function<void(Entity)> onSelectChildren;
    std::function<void(Entity)> onMoveToRoot;
    // Commit an inline rename through the editor so it becomes one undoable step
    // (the panel must not write NameComponent directly). No-op for an empty or
    // unchanged name.
    std::function<void(Entity, const std::string& newName)> onRenameEntity;
    // Component add / remove / reset routed through the editor so each is one
    // undoable step (`variant` < 0 = the component's default add, else a variant
    // index). The Inspector falls back to a direct edit when a hook is unset.
    std::function<void(Entity, const std::string& componentId, int variant)> onAddComponent;
    std::function<void(Entity, const std::string& componentId)> onRemoveComponent;
    std::function<void(Entity, const std::string& componentId)> onResetComponent;
    // Drag-and-drop / context parenting. onReparentEntity makes `child` (and the
    // rest of the current selection) a child of `newParent` (kNullEntity = scene
    // root), preserving world transforms. onCreateParent groups the selected
    // actor(s) under a new empty parent.
    std::function<void(Entity child, Entity newParent)> onReparentEntity;
    std::function<void(Entity)> onCreateParent;
    std::function<void(Entity)> onHideEntities;
    std::function<void()> onShowAllActors;
    std::function<bool(Entity)> isEntityHidden;
    std::function<bool(Entity)> entityHasChildren;
    std::function<bool(Entity)> entityIsRoot;
    // Actors highlighted together. Null keeps the single `selected` entity.
    std::vector<Entity>* selection = nullptr;
    // Inspector property-edit activity this frame (host-owned; InspectorRows
    // accumulates, EditorScreen records the undo step). Null disables tracking.
    PropertyEditSignal* propertyEdit = nullptr;
    // Viewport camera: back to the default orbit around the origin.
    std::function<void()> onResetCamera;
    // Viewport click-select: a world-space ray through the clicked pixel.
    // EditorScreen selects the nearest actor it hits (or clears selection).
    std::function<void(const Math::Vec3& origin, const Math::Vec3& dir)> onPickRay;
    // Gizmo transform-drag lifecycle, for one undo step per drag. onTransformBegin
    // is called when a drag starts (EditorScreen snapshots the selection's
    // transforms); onTransformEnd(true) on release commits a single undo entry,
    // onTransformEnd(false) on Escape/abort discards it (the viewport has already
    // restored the originals).
    std::function<void()> onTransformBegin;
    std::function<void(bool committed)> onTransformEnd;
    // True while a viewport gizmo drag is manipulating the selection. The
    // Inspector uses this to pause its multi-edit propagation during the drag,
    // so it does not fight the viewport's group transform (which would make the
    // moved actors and the Inspector rows flicker).
    bool gizmoDragging = false;

    // ---- Materials ----------------------------------------------------------
    // The editor's material assets (edits are live in every viewport).
    Material::MaterialLibrary* materials = nullptr;
    // Engine services: background work (Job System) and its user-visible
    // progress (Task Manager). Owned by the app; may be null in tests.
    Jobs::JobSystem* jobs = nullptr;
    Tasks::TaskManager* tasks = nullptr;
    // Number of material sections of an actor's mesh (1 for primitives).
    std::function<u32(Entity)> sectionCount;
    // Material slots of an actor's static mesh (name + the mesh's own
    // material per section); empty for primitives or a mesh not loaded yet.
    std::function<std::vector<MeshSlotInfo>(Entity)> meshSections;
    // Virtual paths of every static and skeletal mesh asset.
    std::function<std::vector<std::string>()> listMeshes;
    std::function<bool(const std::string&)> isSkeletalMesh;
    std::function<std::vector<std::string>()> listAnimations;
    std::function<std::vector<std::string>()> listAnimationBlueprints;
    // Virtual paths of every XGraph Blueprint asset.
    std::function<std::vector<std::string>()> listXGraphs;
    // Virtual paths of every Sound asset (.wav/.ogg/.mp3/.flac/.laudio) — the
    // AudioSource inspector's sound picker.
    std::function<std::vector<std::string>()> listSounds;
    // Virtual paths of every Audio Mixer asset (.lmix).
    std::function<std::vector<std::string>()> listAudioMixers;
    // Bus names inside an Audio Mixer asset (incl. "Master"); the AudioSource
    // inspector's bus dropdown. Empty path / unknown -> {"Master"}.
    std::function<std::vector<std::string>(const std::string& mixerPath)> listMixerBuses;
    // Virtual paths of every Input Action asset (.linput).
    std::function<std::vector<std::string>()> listInputAssets;
    // Action-map names inside an Input Action asset (empty path or unknown -> {}).
    std::function<std::vector<std::string>(const std::string& inputAssetPath)> listActionMaps;
    // Resolves a skeleton virtual path to its associated preview skeletal mesh.
    std::function<std::string(const std::string& skeletonPath)> previewMeshForSkeleton;
    // Resolves a virtual asset path to its on-disk package file.
    std::function<std::optional<std::filesystem::path>(const std::string&)> resolveAssetFile;
    // Renders a material on a preview shape (0 sphere, 1 cube, 2 plane,
    // 3 cylinder) orbiting by yaw/pitch at width x height; `sky` shows the sky
    // backdrop (else a dark studio). Returns the UI texture (0 = unavailable).
    std::function<TextureHandle(const std::string& materialPath, int shape, f32 yaw,
                                f32 pitch, u32 width, u32 height, bool sky)>
        renderMaterialPreview;
    // Renders a skeletal mesh asset in the shared studio preview scene.
    std::function<TextureHandle(const std::string& skeletonPath, const std::string& previewMeshPath,
                                const std::string& animationPath,
                                f64 animationTime, f32 yaw, f32 pitch,
                                f32 zoom, f32 panX, f32 panY, u32 width, u32 height,
                                bool showSky, bool showFloor,
                                bool postProcessing, int lightingMode)>
        renderSkeletalMeshPreview;
    std::function<TextureHandle(const std::string& skeletonPath, const std::string& previewMeshPath,
                                std::span<const Math::Mat4> localPose,
                                f32 yaw, f32 pitch, f32 zoom, f32 panX, f32 panY,
                                u32 width, u32 height, bool showSky, bool showFloor,
                                bool postProcessing, int lightingMode)>
        renderSkeletalPosePreview;
    // Thumbnail texture for an asset virtual path (0 while unavailable).
    std::function<TextureHandle(const std::string& assetPath)> assetThumbnail;
    // Virtual paths of every texture / material (+ instance) asset.
    std::function<std::vector<std::string>()> listTextures;
    std::function<std::vector<std::string>()> listMaterials;
    // Opens an asset's editor (e.g. a Material Editor tab).
    std::function<void(const std::string& assetPath)> onOpenAsset;
    std::function<void(const std::filesystem::path&)> onOpenCanvas;
    std::function<void(const std::filesystem::path&)> onOpenLumeX;
    std::function<void(const std::filesystem::path&)> onOpenXGraph;
    std::function<void(const std::filesystem::path&)> onOpenMixer;
    // Opens an asset in a named editor ("instance" = Material Instance
    // Editor, "material" = node-graph Material Editor): Open With.
    std::function<void(const std::string& assetPath, const std::string& editor)> onOpenAssetWith;
    // Shows an asset in the Content Browser.
    std::function<void(const std::string& assetPath)> onBrowseToAsset;
    // Virtual path of the Content Browser's selected asset ("" when none).
    std::function<std::string()> selectedAsset;
    // The asset the Inspector shows instead of an entity: valid when the most
    // recent click was on a Content Browser asset (Unity-style), else invalid.
    std::function<AssetId()> inspectedAsset;
    // A user click picked an entity (Outliner / viewport): the Inspector goes
    // back to showing the selected entity, even if it was already selected.
    std::function<void()> onEntityPicked;
    // Prefabs: an actor dropped on a Content Browser folder becomes a prefab
    // there (and links to it); a prefab dropped in the viewport is placed as a
    // linked instance; the Inspector's prefab bar runs Apply / Revert /
    // Unpack (PrefabAction) on an instance; a prefab edited in the asset
    // Inspector was saved (its instances update).
    enum class PrefabAction : u8 { Apply, Revert, Unpack };
    std::function<void(Entity actor, const std::filesystem::path& folder)> onCreatePrefab;
    std::function<void(const Math::Vec3& origin, const Math::Vec3& dir, const std::string& prefab)> onDropPrefab;
    std::function<void(Entity entity, PrefabAction action)> onPrefabAction;
    std::function<void(const std::string& prefab)> onPrefabSaved;
    // Whether a prefab asset (virtual path) exists (Outliner "missing prefab").
    std::function<bool(const std::string& prefab)> prefabExists;
    // Virtual asset path of a file under the project/engine content ("" if
    // outside both).
    std::function<std::string(const std::filesystem::path& file)> virtualPathOf;
    // Content Browser material workflows (each saves the asset and opens it).
    std::function<void(const std::filesystem::path& folder)> onCreateMaterial;
    std::function<void(const std::filesystem::path& folder)> onCreateCanvas;
    std::function<void(const std::filesystem::path& folder)> onCreateLumeX;
    std::function<void(const std::filesystem::path& folder)> onCreateAnimationBlueprint;
    std::function<void(const std::filesystem::path& folder)> onCreateXGraph;
    std::function<void(const std::filesystem::path& folder)> onCreateInputAsset;
    // Create an Audio Mixer (.lmix) in `folder` (default submix console) and
    // open it in the Audio Mixer editor.
    std::function<void(const std::filesystem::path& folder)> onCreateAudioMixer;
    std::function<void(const std::string& parent, const std::filesystem::path& folder)>
        onCreateMaterialInstance;
    // Builds a material from the texture set `texture` belongs to.
    std::function<void(const std::filesystem::path& texture)> onCreateMaterialFromTextures;
    // A static mesh dragged over the viewport (every frame, along the world ray
    // under the cursor), dropped there, or the drag left/ended/was cancelled.
    std::function<void(const Math::Vec3& origin, const Math::Vec3& dir, const std::string& mesh)>
        onMeshDragPreview;
    std::function<void(const Math::Vec3& origin, const Math::Vec3& dir, const std::string& mesh)>
        onDropMesh;
    std::function<void()> onMeshDragEnd;
    // A LumeX Effect dropped on the viewport along a world ray: assigned to the
    // effect actor under the cursor, else placed as a new LumeX actor.
    std::function<void(const Math::Vec3& origin, const Math::Vec3& dir, const std::string& effect)>
        onDropLumeX;
    // A material dropped on the viewport along a world ray.
    std::function<void(const Math::Vec3& origin, const Math::Vec3& dir,
                       const std::string& materialPath)>
        onDropMaterial;
};

}  // namespace Luma::Editor::Panels
