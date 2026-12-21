#pragma once

#include <chrono>
#include <filesystem>
#include <memory>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "Luma/AssetImport/ImportMetadata.h"
#include "Luma/Scene/ActorClipboard.h"
#include "Luma/Asset/AssetPath.h"
#include "Luma/Asset/AssetRegistry.h"
#include "Luma/Asset/LumaMesh.h"
#include "Luma/Core/Registration.h"
#include "Luma/Editor/Panels/ImportDialog.h"
#include "Luma/Editor/AssetWindows.h"
#include "Luma/CanvasEditor/CanvasEditor.h"
#include "Luma/MixerEditor/MixerEditor.h"
#include "Luma/Audio/AudioEngine.h"
#include "Luma/Audio/AudioSceneSystem.h"
#include "Luma/UI/RuntimeFontProvider.h"
#include "Luma/UI/LayoutEngine.h"
#include "Luma/SceneRender/MaterialSceneBridge.h"
#include "Luma/LumeX/System/LumeXSceneSystem.h"
#include "Luma/Fluid/System/FluidSceneSystem.h"
#include "Luma/LumeXEditor/LumeXEditor.h"
#include "Luma/Editor/PanelRegistry.h"
#include "Luma/Editor/SettingsPageRegistry.h"
#include "Luma/Editor/Panels/BackgroundTasks.h"
#include "Luma/Editor/Panels/Console.h"
#include "Luma/Editor/Panels/ContentBrowser.h"
#include "Luma/Editor/Panels/Inspector.h"
#include "Luma/Editor/Panels/MaterialEditor.h"
#include "Luma/Editor/Panels/ProjectSettings.h"
#include "Luma/Editor/Panels/GraphicsPages.h"
#include "Luma/Graphics/GraphicsSettings.h"
#include "Luma/Material/LandscapeMaterial.h"
#include "Luma/Serialization/SerialValue.h"
#include "Luma/Editor/Panels/ProjectSettingsStore.h"
#include "Luma/Editor/Panels/SettingsPages.h"
#include "Luma/Editor/Panels/Viewport.h"
#include "Luma/Editor/Panels/Preferences.h"
#include "Luma/Editor/Panels/MeshPlacement.h"
#include "Luma/Editor/Panels/WorldOutliner.h"
#include "Luma/Editor/Panels/Landscape.h"
#include "Luma/Editor/Panels/ProMesh.h"
#include "Luma/ProMesh/EditableMesh.h"
#include "Luma/ProMesh/Operations.h"
#include "Luma/Core/Registration.h"
#include "Luma/InputEditor/InputMappingEditor.h"
#include "EditorHistory.h"
#include "LandscapeSystem.h"
#include "MaterialPreview.h"
#include "AnimationBlueprintEditor.h"
#include "XGraphEditor.h"
#include "Luma/MaterialEditors/MaterialGraphEditor.h"
#include "Luma/MaterialEditors/MaterialInstanceEditor.h"
#include "PanelContext.h"
#include "Luma/Gizmo/TransformGizmo.h"
#include "Luma/Material/MaterialLibrary.h"
#include "Luma/Math/Math.h"
#include "Luma/CodeEditor/CodeEditorWindow.h"
#include "Luma/EditorPlugins/PluginsWindow.h"
#include "RigBuilderWindow.h"
#include "ProMeshWindow.h"
#include "Luma/Plugins/PluginManager.h"
#include "Luma/CRXSH/Engine/DeformableRenderBridge.h"
#include "Luma/Waterscape/Render/WaterRenderBridge.h"
#include "Luma/Waterscape/System/WaterscapeSystem.h"
#include "Luma/Lumenite/System/LumeniteSystem.h"
#include "Luma/Project/Project.h"
#include "Luma/RHI/DebugDraw.h"
#include "Luma/RHI/Renderer.h"
#include "Luma/Renderer/DeferredSceneView.h"
#include "Luma/Scene/Scene.h"
#include "Luma/Scene/AnimationGraph.h"
#include "Luma/Scene/AnimationBlueprintSystem.h"
#include "Luma/Slate/Context.h"
#include "Luma/Slate/DockSpace.h"
#include "Luma/VFS/FileWatcher.h"

namespace Luma::Import {
class ImportSession;
class SourceWatch;
}
namespace Luma::Audio {
class AudioPreview;
}

namespace Luma {

// The editor shell: menu bar, toolbar, and a dockable layout (World Outliner,
// Viewport, Inspector, Console). Drives an ECS Scene (EnTT) and orchestrates
// the per-panel modules under Editor/panels/. The panels themselves are
// self-contained; this class only wires them together + owns the shared
// state (scene, camera, gizmo, selection).
class EditorScreen {
public:
    explicit EditorScreen(const std::filesystem::path& projectFile);
    ~EditorScreen();

    bool HasProject() const { return m_project.has_value(); }

    // Builds the scene view (camera + grid + entity instances + gizmo overlay).
    SceneView BuildSceneView();
    void SetPlayMovementInput(f32 forward, f32 right);
    // Advances play mode: rolls this frame's runtime input, then ticks the
    // running scene. A no-op while not playing.
    void TickSimulation(f64 seconds);
    bool IsPlaying() const { return m_runner.PlayScene() != nullptr; }
    // True while the ProMesh modelling workspace is active. The viewport renders
    // continuously in this mode so live geometry edits (extrude, subdivide, vertex
    // drags) appear immediately instead of waiting for the next fingerprint change.
    bool InProMeshMode() const { return m_levelMode == LevelMode::ProMesh; }
    // Starts Play in Editor (same as the toolbar Play button); used by automation.
    void StartPlay() { BeginPlay(); }

    void Draw(Slate::Context& ui, f32 width, f32 height);
    enum class SettingsKind { Project, Preferences };
    bool SettingsOpen(SettingsKind kind) const;
    void CloseSettings(SettingsKind kind);
    void DrawSettings(SettingsKind kind, Slate::Context& ui, f32 width, f32 height);

    // Persists the latest rendered editor frame as the project-browser card
    // preview. The renderer must still be alive when this is called.
    void CaptureProjectPreview();
    void FinalizeProjectPreview();

    // The project's graphics settings (Project Settings > Engine > Display &
    // Frame Rate / Rendering Quality), edited live; main.cpp applies them.
    const Graphics::GraphicsSettings& GraphicsSettings() const { return m_graphics; }
    // Reported on the Display page ("Swapchain is using: ...").
    void SetActivePresentModeQuery(std::function<std::string()> query) { m_activePresentMode = std::move(query); }

    Slate::Rect ViewportRect() const { return m_viewportPanel.Rect(); }
    void SetViewportTexture(TextureHandle texture) {
        m_viewportPanel.SetTexture(texture);
    }

    // Snapshot key the renderer uses for the selected-camera preview.
    static constexpr u64 kCameraPreviewKey = 0xCA3E12A1u;
    static constexpr u64 kCanvasCameraPreviewKey = 0xCA3E12A2u;
    bool BuildCanvasCameraPreviewView(Renderer2::DeferredSceneView& out, u32 width, u32 height,
                                      std::string* name);
    void SetCanvasCameraPreview(TextureHandle texture, std::string name, f32 aspect);
    // Fills `out` with a clean scene view (no grid/overlay) from the selected
    // camera's transform and projection, at width x height; returns false when
    // no camera is selected. Must be called after BuildDeferredSceneView, which
    // builds the frame's scene source this reuses. `name` <- the camera's name.
    bool BuildCameraPreviewView(Renderer2::DeferredSceneView& out, u32 width, u32 height,
                                std::string* name);
    // Hands the rendered preview texture (0 = none) and camera name to the
    // viewport panel for its bottom-right inset.
    void SetCameraPreview(TextureHandle texture, std::string name) {
        m_viewportPanel.SetCameraPreview(texture, std::move(name));
    }
    void SetToolbarIcons(TextureHandle play, TextureHandle pause,
                         TextureHandle stop) {
        m_iconPlay = play;
        m_iconPause = pause;
        m_iconStop = stop;
    }

    // Unreal icon-pack textures (Content/Editor/Icons/ue) used by the panel
    // tabs, the main toolbar, the Output Log badges and the viewport toolbar.
    struct IconSet {
        TextureHandle tabOutliner = 0, tabDetails = 0, tabViewport = 0;
        TextureHandle tabContent = 0, tabOutputLog = 0, tabPlugins = 0, pluginCard = 0, brandLogo = 0, tabCode = 0;
        TextureHandle tabRigBuilder = 0;
        TextureHandle save = 0, error = 0, warning = 0;
        Editor::Panels::ViewportIcons viewport;
    };
    // Also registers the tab textures as named editor images ("TabOutliner",
    // "TabDetails", "TabViewport", "TabContent", "TabOutputLog").
    void SetEditorIcons(const IconSet& icons);

    // Renders `materialPath` (virtual path) in the preview scene to a PNG
    // (the --preview-capture flag). False without a preview renderer.
    bool CapturePreview(const std::string& materialPath, const std::filesystem::path& png,
                        u32 size);

    // Selects the first entity named `name` (the --select capture flag).
    // Returns false when no entity has that name.
    bool SelectEntityByName(const std::string& name);

    // Material assets with edits not written to disk yet (e.g. instances
    // created by migrating an old scene). Saving the scene saves them too.
    std::vector<std::string> UnsavedAssets() const;
    // The window asked to close: confirmed at once when nothing is unsaved,
    // otherwise the Save All / Don't Save / Cancel prompt opens.
    void RequestClose();
    bool CloseConfirmed() const { return m_closeConfirmed; }
    void RequestRelaunch();
    bool WantsRelaunch() const { return m_closeConfirmed && m_relaunch; }
    std::filesystem::path ProjectFile() const {
        return m_project ? m_project->ProjectFile() : std::filesystem::path{};
    }

    // Handle dropped files from the OS (forwarded to Content Browser)
    void HandleDroppedFiles(const std::vector<std::filesystem::path>& files);
    void HandleInputEvent(Luma::Event& event);

    // "Import to Current Folder": native multi-select picker, then the import
    // window. Dropped files and folders take the same path.
    void ImportAssetsInto(const std::filesystem::path& folder);
    void SetAudioPreview(Audio::AudioPreview* preview) { m_audioPreview = preview; }
    void OpenImport(const std::vector<std::filesystem::path>& files, const std::filesystem::path& folder,
                    bool reimport);
    void ReimportAsset(const std::filesystem::path& asset);
    // Reading a source file (Assimp, image/audio decode) can take seconds, so
    // it runs on the Job System; the Import window opens when it finishes.
    void BeginTranslate(std::string title, std::filesystem::path folder, bool reimport,
                        std::function<std::unique_ptr<Import::ImportSession>(std::string* err)> work);
    void PollTranslate();
    void FinishOpenImport(std::unique_ptr<Import::ImportSession> session, const std::filesystem::path& folder,
                          bool reimport);
    void PollImport();
    void OnImportDialog(Editor::Panels::ImportDialog::Action action);

    // Wires the renderer: thumbnails, and the material preview scene on the
    // backend's secondary deferred renderer (GPU material/mesh thumbnails).
    void SetRenderer(Luma::Renderer* renderer);
    // Engine services owned by the app (must outlive the editor).
    void SetBackgroundServices(Jobs::JobSystem* jobs, Tasks::TaskManager* tasks);
    Luma::Renderer* Renderer() const noexcept { return m_renderer; }
    
    // Build scene view for deferred renderer. `width`/`height` are the
    // current viewport pixel size and drive the projection aspect ratio so
    // objects keep their proportions when the panel is resized.
    // `deltaSeconds` = frame time; time-based effects (auto-exposure
    // adaptation) use it. 0 makes them snap instead of animating.
    Renderer2::DeferredSceneView BuildDeferredSceneView(u32 width, u32 height,
                                                        f32 deltaSeconds = 0.0f);

    // Overrides `view`'s camera with the running game's primary camera (and hides
    // editor-only decoration). Called from BuildDeferredSceneView during Play.
    // Returns false (leaving the editor camera) when there is no play scene or no
    // camera in it.
    bool ApplyGameCameraView(Renderer2::DeferredSceneView& view, u32 width, u32 height);
    // Play in a scene without a camera: adds a transient camera at the editor view.
    void SpawnDefaultPlayCamera();


    // Forwards the Create-menu header button icon to the outliner panel.
    // A zero handle falls back to a pack plus glyph.
    void SetCreateButtonIcon(TextureHandle icon) {
        m_outlinerPanel.SetCreateButtonIcon(icon);
    }

    // Forwards the Create-menu search-glass texture (from the ThirdParty
    // Unreal icon pack). A zero handle falls back to the pack glyph.
    void SetSearchGlassIcon(TextureHandle icon) {
        m_outlinerPanel.SetSearchGlassIcon(icon);
    }

    // Forwards Content Browser chrome icons to the panel. Missing textures
    // (any zero handle) fall back to pack glyphs.
    void SetContentBrowserIcons(TextureHandle sortUp, TextureHandle sortDown,
                                TextureHandle searchGlass,
                                TextureHandle folder, TextureHandle reload,
                                TextureHandle importTex,
                                TextureHandle openFolder,
                                TextureHandle expandArrow,
                                TextureHandle retractArrow) {
        m_contentBrowserIcons = {sortUp, sortDown, searchGlass, folder, reload,
                                 importTex, openFolder, expandArrow, retractArrow};
        m_contentBrowser.SetIcons(sortUp, sortDown, searchGlass, folder,
                                   reload, importTex, openFolder, expandArrow,
                                   retractArrow);
        for (const auto& editor : m_animationBlueprintEditors) {
            editor->SetContentBrowserIcons(sortUp, sortDown, searchGlass, folder,
                                           reload, importTex, openFolder,
                                           expandArrow, retractArrow);
        }
    }

private:
    enum class LevelMode;
    struct ContentBrowserIconSet {
        TextureHandle sortUp = 0, sortDown = 0, searchGlass = 0, folder = 0;
        TextureHandle reload = 0, importTex = 0, openFolder = 0;
        TextureHandle expandArrow = 0, retractArrow = 0;
    };
    struct SkeletonPickerEntry {
        AssetId id;
        std::filesystem::path nativePath;
        std::string virtualPath;
        std::string name;
        std::string previewMesh;
        std::vector<std::string> additionalPreviewMeshes;
        u64 diskSize = 0;
        usize assetFilePathLength = 0;
        usize cookingFilePathLength = 0;
    };
    // Spawns a game object from the EntityTemplates() entry `templateId` (the
    // World Outliner's Place Actors menu) and selects it.
    void CreateActor(const std::string& templateId);
    // Warns once per scene load about components kept for missing plugins.
    void ReportMissingComponentPlugins();
    bool LoadScene();
    void SaveScene();
    void GenerateNavigation();
    void TestSelectedNavigationAgent();
    // File > New Scene: the kind of starting scene to build.
    enum class SceneTemplate { Empty, Basic, Advanced };
    // Replaces the authoring scene with a fresh one of `type`, writes it to a new
    // .lscene under the project's Scenes folder, and makes it the active scene.
    void NewScene(SceneTemplate type);
    // Fills the (already-cleared) active scene with the entities for `type`.
    void PopulateScene(SceneTemplate type);
    // Switches the editor to the scene at `path` (loads + tracks it as recent).
    void OpenSceneFile(const std::filesystem::path& path);
    // Native "open .lscene" dialog, starting in the project's Scenes folder.
    void OpenSceneDialog();
    void DrawNewSceneDialog(Slate::Context& ui);
    // Draws a stylized preview of a scene template into `r` (no image assets).
    void DrawSceneThumb(Slate::Context& ui, const Slate::Rect& r, SceneTemplate type);
    // Captures the current viewport (last camera position) into the scene's
    // thumbnail cache so the Content Browser shows a per-scene preview. Requested
    // on save; finalized a couple of frames later by UpdateSceneThumbnailCapture.
    void CaptureSceneThumbnail();
    void UpdateSceneThumbnailCapture();
    // Recently opened scenes (persisted), most-recent first, existing files only.
    void RegisterRecentScene(const std::filesystem::path& path);
    void LoadRecentScenes();
    void SaveRecentScenes() const;
    static std::filesystem::path RecentScenesStorePath();
    // Landscape mode (LandscapeSystem streams / sculpts; the panel holds the
    // tool state). CreateLandscape builds one from the panel's New Landscape
    // settings; SaveLandscapeMaterial writes the panel's auto-material spec.
    void CreateLandscape();
    void SaveLandscapeMaterial();
    void LandscapeStroke(const Math::Vec3& origin, const Math::Vec3& direction, bool invert);
    Editor::LandscapeBrushSettings LandscapeBrush() const;
    // Undo/redo: snapshot the landscape height field before an edit, then record
    // the changed rectangle (before/after) on the global history when it ends.
    void LandscapeBeginHeightEdit();
    void LandscapeRecordHeightEdit(const char* label);
    // Create / delete recorded on the history (restoring the whole component).
    void RecordLandscapeCreated(Entity e);
    void RestoreLandscape(const std::string& name, const TransformComponent& tf, const LandscapeComponent& ls);
    void RemoveCurrentLandscape();
    // Before Create: the New Landscape layout drawn in the viewport.
    void DrawNewLandscapePreview();

    // --- ProMesh mode -------------------------------------------------------
    // Switches editor mode, opening / closing the ProMesh panel and restoring
    // the previous layout as needed.
    void SetLevelMode(LevelMode mode);
    // Entering the mode opens the contextual ProMesh panel and targets the
    // selected ProMesh actor (creating an empty one when nothing is selected).
    void EnterProMeshMode();
    void ExitProMeshMode();
    // The actor currently edited by ProMesh mode (kNullEntity when none).
    Entity ProMeshTarget() const;
    // True when the ProMesh plugin is enabled in the current project.
    bool ProMeshEnabled() const;
    // True when the ProMesh editor window is the active viewport: its viewport
    // does sub-element editing, the Home viewport stays normal actor selection.
    bool InProMeshEditor() const;
    // Recomputes the panel's stats from the target mesh + selection.
    void RefreshProMeshPanel();
    void CreateProMeshPrimitive(ProMesh::PrimitiveKind kind, const ProMesh::PrimitiveParams& params);
    void CreateProMeshActor();
    // Opens (or focuses) the ProMesh workspace window and enters ProMesh mode.
    void OpenProMeshWindow();
    // Draws the ProMesh tool rail and applies any tool the panel requested this
    // frame. Shared by the docked tools panel and the ProMesh workspace window.
    void DrawProMeshTools(Slate::Context& ui, const Slate::Rect& body,
                          Editor::Panels::PanelContext& ctx);
    // ProMesh Create: interactive primitive placement.
    void ArmProMeshPlacement(ProMesh::PrimitiveKind kind);
    void CancelProMeshPlacement();  // disarm + discard any pending actor
    void ProMeshPlaceHover(const Math::Vec3& origin, const Math::Vec3& dir);
    void ProMeshPlaceDrop(const Math::Vec3& origin, const Math::Vec3& dir);
    void ProMeshPlaceAccept();
    void ProMeshPlaceDiscard();
    // The Accept / Cancel bar drawn over the viewport while a placement is pending.
    void DrawProMeshPlaceOverlay(Slate::Context& ui, const Slate::Rect& viewport);
    // Runs the panel's active tool on the target; one undoable step. `selection`
    // is converted to the operation's expected element kind.
    void ApplyProMeshTool();
    // ProMesh interactive tool modes (Extrude, ...): enter the mode, pick the
    // elements to act on, then confirm. Done applies as one undo step; Cancel /
    // Esc exits without changes. Mirrors the Create placement confirm flow.
    void EnterProMeshToolMode(Editor::Panels::ProMeshTool tool);
    void ApplyProMeshToolMode();  // Done
    void ExitProMeshToolMode();   // Cancel / exit
    void DrawProMeshToolOverlay(Slate::Context& ui, const Slate::Rect& viewport);
    // True while a ProMesh operation is awaiting confirmation (placement dropped
    // but not accepted, or a tool mode is active). The standard selection /
    // transform gizmo is suppressed in this state so only the operation's own
    // gizmo is used.
    bool ProMeshOperationPending() const;
    void ProMeshSelectAll();
    void ProMeshClearSelection();
    void ApplyProMeshSelectOp(Editor::Panels::ProMeshSelectOp op);
    void ProMeshBoxSelect(const Math::Mat4& viewProj, const Math::Vec2& ndcMin,
                          const Math::Vec2& ndcMax, bool additive, bool subtract);
    // Viewport click: picks the nearest vertex / edge / face (additive = Shift).
    void ProMeshPick(const Math::Vec3& origin, const Math::Vec3& dir, bool additive);
    // Gizmo-driven geometry transform (one undo step per drag).
    void ProMeshBeginGizmo();
    void ProMeshGizmoDrag(const Math::Vec3& position, const Math::Vec3& rotationEuler,
                          const Math::Vec3& scale, int mode);
    void ProMeshEndGizmo(bool committed);
    // Overlay lines for the editable topology + selection (BuildSceneView).
    void BuildProMeshOverlays();
    // Applies an operation and records it as one undo step. `mutate` edits the
    // live component mesh; returns false (with a message) on failure.
    bool ProMeshEdit(const std::string& label,
                     const std::function<bool(ProMesh::EditableMesh&, std::string&)>& mutate);
    // Rebuilds a still-parametric primitive's mesh from new shape parameters,
    // without committing it to a free-form mesh. One undo step restores both the
    // mesh and the parameters. No-op if the target is not parametric.
    bool RegenerateParametricProMesh(Entity target, const ProMesh::PrimitiveParams& params,
                                     const std::string& label);
    // Assign / add / remove material slots with undo.
    void ProMeshAddMaterialSlot();
    void ProMeshRemoveMaterialSlot(int slot);
    void ProMeshAssignMaterialSlot(int slot);
    void ProMeshSetMaterialPath(int slot, const std::string& path);
    // Bake the editable topology into a static mesh asset and swap the actor.
    void ProMeshConvertToStaticMesh();
    // Writes every unsaved material asset; false if any failed.
    bool SaveMaterialAssets();

    // External edits under Assets/: materials reload, textures and meshes
    // re-upload. Watches are refreshed when the asset registry changes.
    void PollAssetChanges(f32 deltaSeconds);
    void RefreshAssetWatches();
    // Re-renders the thumbnails of the asset at `virtualPath` and of every
    // material / instance that depends on it (nothing else), like Unreal's
    // per-package thumbnail invalidation.
    void RefreshThumbnailsFor(const std::string& virtualPath);
    void OnAssetFileChanged(const std::filesystem::path& file);
    void DrawClosePrompt(Slate::Context& ui);
    void DrawAnimationBlueprintCreationDialog(Slate::Context& ui);
    void RebuildSkeletonPreviewMeshIndex();

    // File ▸ Package Project — cook the project into a standalone build.
    void DrawPackagePrompt(Slate::Context& ui);
    void PackageProjectNow();
    // Loads packaging defaults from the project's Config/Packaging.json (written
    // by the Project Settings "Packaging" page) into the dialog state.
    void LoadPackagingDefaults();

    // Material Editor tabs (one per open asset).
    void OpenMaterialEditor(const std::string& assetPath);
    // Node-graph Material Editor / Material Instance Editor (graph assets).
    // editor: "" = default (the Instance Editor), "instance", "material".
    bool OpenGraphMaterialEditor(const std::string& assetPath, const std::string& editor = {});
    bool OpenAnimationBlueprintEditor(const std::string& assetPath);
    bool OpenCanvasEditor(const std::filesystem::path& file);
    bool OpenInputMappingEditor(const std::filesystem::path& file);
    bool SaveInputMappingEditor(const std::filesystem::path& file, std::string* error);
    void CreateInputAsset(const std::filesystem::path& folder);
    CanvasEditor::CanvasEditor* VisibleCanvasEditor();
    TextureHandle CanvasPreviewTexture(std::string_view path);
    void DrawWorldSpaceCanvases(Slate::Context& ui, const Slate::Rect& viewport);
    void DrawScreenSpaceCanvases(Slate::Context& ui, const Slate::Rect& viewport);
    bool BuildSceneCameraPreviewView(Entity camera, Renderer2::DeferredSceneView& out,
                                     u32 width, u32 height, std::string* name);
    bool CreateCanvasAsset(const std::filesystem::path& folder, Entity assignTo = kNullEntity,
                           std::string name = "NewCanvas");
    bool CreateLumeXAsset(const std::filesystem::path& folder, std::string name = "FX_NewEffect");
    bool OpenLumeXEditor(const std::filesystem::path& file);
    bool CreateAudioMixerAsset(const std::filesystem::path& folder, std::string name = "MIX_NewMixer");
    bool OpenMixerEditor(const std::filesystem::path& file);
    // Lazily creates and initializes the process-wide runtime AudioEngine (device
    // + mixer) the first time audio play needs it. Returns null if no device.
    Audio::AudioEngine* EnsureAudioEngine();
    void OpenCanvasActor(Entity entity);
    void DrawCanvasCreationDialog(Slate::Context& ui);
    MaterialEditors::MaterialEditorServices MakeMaterialEditorServices();
    void LoadMaterialEditorAssets();
    bool IsGraphEditor(const std::string& assetPath) const;
    bool SaveGraphEditor(const std::string& assetPath, std::string* error);
    void DrawMaterialEditorClosePrompt(Slate::Context& ui);
    TextureHandle AssetThumbnail(const std::string& assetPath);
    // Content Browser material workflows.
    void CreateMaterialAsset(const std::filesystem::path& folder);
    void CreateXGraphAsset(const std::filesystem::path& folder);
    void BeginCreateAnimationBlueprintAsset(const std::filesystem::path& folder);
    bool CreateAnimationBlueprintAsset(const std::filesystem::path& folder,
                                       const std::string& skeletonAsset);
    void CreateMaterialInstanceAsset(const std::string& parent, const std::filesystem::path& folder);
    void CreateMaterialFromTextures(const std::filesystem::path& texture);
    void DropMaterial(const Math::Vec3& origin, const Math::Vec3& dir, const std::string& path);
    void DropLumeX(const Math::Vec3& origin, const Math::Vec3& dir, const std::string& effect);
    // Static mesh drag and drop into the level: where it would land (bridge
    // preview), and the real placement on release.
    // A placeable asset's placement transform (its .meta; identity when none).
    Import::PlacementTransform PlacementOf(const std::string& assetPath) const;
    std::optional<Math::Vec3> MeshDropPosition(const Math::Vec3& origin, const Math::Vec3& dir,
                                               const std::string& mesh);
    void PreviewMeshDrop(const Math::Vec3& origin, const Math::Vec3& dir, const std::string& mesh);
    void DropMesh(const Math::Vec3& origin, const Math::Vec3& dir, const std::string& mesh);

    // Prefabs: an Outliner actor dropped on a Content Browser folder becomes a
    // prefab there and links to it; a prefab dropped in the viewport places a
    // linked copy; Apply / Revert / Unpack from the Inspector's prefab bar.
    void CreatePrefab(Entity actor, const std::filesystem::path& folder);
    // Edit → Plugins: the plugin browser in its own window (docks into the window row).
    void OpenPluginsWindow();
    void OpenCodeEditor();
    void OpenXGraphEditor(const std::filesystem::path& file = {});
    void OpenRigBuilder();
    // The Rubik Iso branding face ("LUMA PLUGINS", "LUMA CODE"), loaded once.
    const Slate::Font* BrandFont();
    void DropPrefab(const Math::Vec3& origin, const Math::Vec3& dir, const std::string& prefab);
    void PrefabAction(Entity entity, Editor::Panels::PanelContext::PrefabAction action);
    // Brings the level's copies of `prefab` up to date with its file (when
    // the file is missing they keep their last values, warned once).
    void SyncPrefab(const std::string& prefab);
    // Every prefab the level uses (after loading a level).
    void SyncScenePrefabs();
    std::optional<std::filesystem::path> PrefabFile(const std::string& prefab) const;
    // `desired` if no material asset uses it, else desired_1, desired_2, ...
    std::string UniqueMaterialPath(const std::string& desired);
    std::vector<std::string> ListAssets(bool materials) const;

    // Entity / asset actions behind the panels' menus (PanelContext hooks).
    void HandleShortcuts(Slate::Context& ui);
    // Nearest actor hit by a world ray (bounds of its mesh / a small sphere
    // for non-mesh actors). kNullEntity when nothing is hit.
    Entity PickEntity(const Math::Vec3& origin, const Math::Vec3& dir) const;
    // Nearest ProMesh actor hit by the ray (kNullEntity when none); used by
    // ProMesh mode so a viewport click can choose which mesh to edit.
    Entity PickProMeshActor(const Math::Vec3& origin, const Math::Vec3& dir) const;
    // Nearest mesh actor surface along the ray (its bounds), in world space.
    std::optional<Editor::Panels::PlacementHit> PickSurface(const Math::Vec3& origin,
                                                            const Math::Vec3& dir) const;
    // `path` relative to the project folder (for user-facing messages).
    std::string ProjectRelative(const std::filesystem::path& path) const;

public:
    // Log history shown by the Output Log (Console) panel.
    void SetLogHistory(std::shared_ptr<LogBuffer> history) {
        m_consolePanel.SetSource(std::move(history));
    }

private:
    void DuplicateEntity(Entity e);
    void DeleteEntity(Entity e);
    // Records a single undoable step for entities the editor just created
    // (place / duplicate / paste): undo removes them, redo recreates them from a
    // by-value snapshot.
    void RecordCreatedEntities(const std::vector<Entity>& created, const std::string& label);
    // Renames an entity as one undoable step (routed from the Outliner).
    void RenameEntity(Entity e, const std::string& newName);
    // Component add / remove / reset as one undoable step (routed from the
    // Inspector); payloads are captured by value so undo/redo restore exact state.
    void AddComponentUndoable(Entity e, const std::string& componentId, int variant);
    void RemoveComponentUndoable(Entity e, const std::string& componentId);
    void ResetComponentUndoable(Entity e, const std::string& componentId);
    void FocusEntity(Entity e);
    void CutEntities(Entity clicked);
    void CopyEntities(Entity clicked);
    void PasteEntities(Entity clicked, bool asChild);
    void CreateEmptyChild(Entity parent);
    void SelectChildren(Entity parent);
    void MoveToRoot(Entity entity);
    void ReparentEntity(Entity dragged, Entity newParent);
    void CreateParentForSelection(Entity clicked);
    void HideEntities(Entity clicked);
    void ShowAllActors();
    // Drive the global undo / redo stack (Ctrl+Z / Ctrl+Y and the Edit menu),
    // then drop any selection ids the change invalidated.
    void PerformUndo();
    void PerformRedo();
    void HistoryJumpTo(usize position);
    void DrawHistoryPanel(Slate::Context& ui, const Slate::Rect& body);
    void SyncSelectionToScene();
    // Viewport gizmo drag transaction: snapshot the selection's transforms on
    // drag start, record one undo step on commit (discard on cancel).
    void BeginTransformEdit();
    void EndTransformEdit(bool committed);
    void SelectOnly(Entity entity);
    std::vector<Entity> ActionRoots(Entity clicked) const;
    bool IsHidden(Entity entity) const;
    void CreateSceneAsset(const std::filesystem::path& folder);
    void DeleteAssetPath(const std::filesystem::path& path);
    void RevealInExplorer(const std::filesystem::path& path);
    // Registers the editor's built-in menus, menu entries and dock panels
    // (through the same registries plugins use).
    void RegisterEditorUi();
    // Docks a Material Editor tab for an already-created editor.
    void DockMaterialEditor(Editor::Panels::MaterialEditorPanel* editor);
    // Open/closed panels persisted per project (Saved/Config/EditorLayout.json).
    std::filesystem::path LayoutStatePath() const;
    void LoadPanelLayout();
    void SavePanelLayout();
    void UpdateAnimationBlueprintPreviews(f64 deltaSeconds);

    // ---- Shared state the panels read/write via PanelContext ----------------
    std::optional<Project> m_project;
    Plugins::PluginManager m_plugins{Plugins::CompiledPluginTable::Global()};
#if defined(LUMA_MODULAR)
    Plugins::ModuleManager m_modules{Plugins::DllModuleBackend::Global()};
#else
    Plugins::ModuleManager m_modules;
#endif
    EditorPlugins::PluginsWindow m_pluginsWindow;
    CodeEditor::CodeEditorWindow m_codeEditor;
    RigBuilderWindow m_rigBuilder;
    ProMeshWindow m_proMeshWindow;
    std::string m_title;

    Scene m_authoringScene;
    SceneRunner m_runner;
    // During Play, render the viewport through the scene's primary game camera
    // (restored to the editor fly camera on Stop). Falls back to the editor
    // camera when the scene has no camera.
    bool m_viewGameCamera = true;
    bool m_warnedNoGameCamera = false;
    SimulationSettings m_simulation;
    Scene& ActiveScene() { return m_runner.PlayScene() ? *m_runner.PlayScene() : m_authoringScene; }
    const Scene& ActiveScene() const { return m_runner.PlayScene() ? *m_runner.PlayScene() : m_authoringScene; }
    void BeginPlay();
    void StopPlay();
    Entity m_authoringSelected = kNullEntity;
    std::vector<Entity> m_authoringSelection;
    ActorClipboard m_authoringClipboard;
    int m_authoringNextNumber = 1;
    Entity m_selected = kNullEntity;
    std::vector<Entity> m_selection;
    ActorClipboard m_clipboard;
    int m_nextNumber = 1;

    TransformGizmo m_gizmo;
    std::vector<SceneInstance> m_instances;
    std::vector<SceneLight> m_lights;

    static constexpr f32 kDefaultCamYaw = 0.9f;
    static constexpr f32 kDefaultCamPitch = 0.5f;
    static constexpr f32 kDefaultCamDistance = 12.0f;
    f32 m_camYaw = kDefaultCamYaw;
    f32 m_camPitch = kDefaultCamPitch;
    f32 m_camDistance = kDefaultCamDistance;
    Math::Vec3 m_camTarget{0.0f, 0.0f, 0.0f};

    Math::Mat4 m_view = Math::Mat4::Identity();
    f32 m_fovY = 0.9f;
    // Seconds the level viewport has been running: drives the materials'
    // Time / Panner / Rotator (accumulated in double so it never loses
    // precision over a long session; materials wrap it with Time's Period).
    f64 m_sceneTime = 0.0;
    // The Inspector shows the Content Browser's asset (true) or the selected
    // entity (false): whichever the user picked last. Any entity selection
    // change (pick, create, duplicate, delete) switches back to the entity.
    bool m_inspectAsset = false;
    u64 m_seenAssetClicks = 0;
    Entity m_inspectedEntity = kNullEntity;
    f32 m_nearZ = 0.1f;
    f32 m_farZ = 500.0f;
    f32 m_gizmoScale = 1.0f;

    Slate::DockSpace m_dock;
    // Hosts the registered panels (Editor::EditorPanels()) in m_dock.
    std::unique_ptr<Editor::EditorPanelHost> m_panelHost;
    bool m_layoutBuilt = false;
    // Everything the editor registered (menus, panels, images, settings pages);
    // released first when the editor goes away.
    RegistrationSet m_uiRegistrations;

    // CRXSH physics: the components + play-mode scene system, registered once and
    // kept alive for the editor's lifetime; m_crxshDeformables bridges simulated
    // cloth/soft-body surfaces to the renderer each Play frame.
    RegistrationSet m_physicsRegistrations;
    CrxshDeformableRenderer m_crxshDeformables;
    RegistrationSet m_waterscapeRegistrations;
    RegistrationSet m_waterscapeActorRegistrations;
    Waterscape::WaterRenderBridge m_waterRender;
    // Drives the live shallow-water ripple simulation on the authoring scene so
    // water is dynamic and reacts to moving objects in the editor viewport, not
    // only during Play (mirrors m_fluidPreviewSystem / m_lumeXPreviewSystem).
    Waterscape::WaterscapeSystem m_waterscapePreviewSystem;
    f64 m_waterTime = 0.0;
    bool m_cameraUnderwater = false;
    Fluid::FluidSceneSystem m_fluidPreviewSystem;
    std::vector<Fluid::FluidRenderParticle> m_fluidScratchParticles;
    std::vector<Fluid::FluidDomainSnapshot> m_fluidDomainSnapshots;
    // Per-domain CRXSH collision shapes for the GPU fluid (index-aligned with
    // m_fluidDomainSnapshots; FluidDomainView points into these).
    std::vector<std::vector<FluidCollider>> m_fluidColliderScratch;
    std::vector<FluidDomainView> m_fluidDomainViews;
    OceanView m_oceanView;  // GPU spectral ocean (Fluid Ocean component)
    // Waterscape shallow-water regions (GPU solver) and the read-back scratch.
    std::vector<ShallowWaterView> m_shallowWaterViews;
    std::vector<Math::Vec4> m_shallowWaterReadback;
    std::vector<u32> m_shallowSourceCells;
    // Spline point of the selected Waterscape river / lake under the pointer
    // or being dragged in the viewport (-1 none): drawn highlighted.
    i32 m_splineHandleHover = -1;
    // Spline point clicked in the viewport: the transform gizmo moves it
    // (Esc or clicking elsewhere goes back to the actor).
    Entity m_splinePointOwner = kNullEntity;
    i32 m_splinePoint = -1;
    bool SelectedSplinePoint(Math::Vec3& world) const;
    // Spline actors (Engine/Spline): registered with the engine components.
    RegistrationSet m_splineRegistrations;
    // Spline point placement ("Create New River Body", "Place Points"): the
    // actor whose SplineComponent receives a point per viewport click, and
    // where the pointer would place the next one (preview).
    Entity m_splinePlacement = kNullEntity;
    bool m_placementHoverValid = false;
    Math::Vec3 m_placementHover{0.0f, 0.0f, 0.0f};
    void BeginSplinePlacement(Entity e, bool clearPoints);
    void EndSplinePlacement();
    bool SplinePlacementHit(const Math::Vec3& origin, const Math::Vec3& direction, Math::Vec3& hit) const;
    // River / lake bodies that shape the landscape: what each one actually
    // wrote into the landscape (rect + the original heights it replaced), so a
    // change (spline edit, undo, removal) restores those and re-shapes.
    struct WaterLandscapeState {
        u64 key = 0;           // inputs of the applied shape (0 = re-shape)
        u32 landscapeId = 0;
        u32 x0 = 0, z0 = 0, w = 0, h = 0;
        std::vector<u16> original;
    };
    std::unordered_map<u32, WaterLandscapeState> m_waterLandscape;  // by entity value
    void UpdateWaterBodyLandscapes();
    RegistrationSet m_lumeniteRegistrations;
    RegistrationSet m_lumeniteActorRegistrations;
    Lumenite::LumeniteSystem m_lumeniteSystem;
    Lumenite::LumeniteRenderData m_lumeniteRenderData;
    RegistrationSet m_lumeXRegistrations;
    RegistrationSet m_lumeXActorRegistrations;
    LumeX::LumeXSceneSystem m_lumeXPreviewSystem;
    std::vector<LumeX::RenderParticleSprite> m_lumexScratchSprites;
    std::vector<LumeX::GpuEmitterParams> m_lumexScratchGpu;
    std::vector<LumeXGpuEmitter> m_lumexRenderGpuEmitters;
    std::vector<LumeXSpriteParticle> m_lumexRenderSprites;
    Editor::LumeXSpriteMaterialTable m_lumexSpriteMaterials;
    std::vector<LumeXMeshParticle> m_lumexMeshParticles;
    std::vector<LumeXSegmentParticle> m_lumexSegmentParticles;
    std::vector<LumeXVolumetricParticle> m_lumexVolumetricParticles;
    std::vector<std::unique_ptr<LumeXEditor>> m_lumexEditors;
    LumeXEditor* ActiveLumeXEditor();

    // Runtime audio: the process-wide engine (device + mixer bus graph) driven by
    // the Audio scene system during Play, the scene-system registration, and the
    // open Audio Mixer editor windows.
    std::unique_ptr<Audio::AudioEngine> m_audioEngine;
    bool m_audioEngineTried = false;  // Init attempted (whether or not it succeeded)
    RegistrationSet m_audioRegistrations;
    std::vector<std::unique_ptr<MixerEditor>> m_mixerEditors;
    MixerEditor* VisibleMixerEditor();

    // Project Settings: the Maps & Modes page's values, the Config/ store and the
    // window (Edit -> Project Settings).
    Editor::Panels::MapsAndModesSettings m_mapsAndModes;
    Graphics::GraphicsSettings m_graphics;
    // Project-wide settings data models edited by their Project Settings pages
    // and persisted to the project's Config/*.json (see Luma::Settings).
    Settings::GeneralSettings m_general;
    Settings::PhysicsSettings m_physics;
    Settings::TimeSettings m_time;
    Settings::NavigationSettings m_navigation;
    Settings::AudioSettings m_audio;
    Settings::LayerSettings m_layers;
    Settings::InputSettings m_input;
    Settings::PackagingSettings m_packaging;
    std::function<std::string()> m_activePresentMode;
    std::unique_ptr<Editor::Panels::ProjectSettingsStore> m_settingsStore;
    Editor::Panels::ProjectSettingsPanel m_projectSettings{Editor::SettingsPages()};
    // The scene file open in the editor (saved back to the same file).
    std::filesystem::path m_scenePath;

    // Content Browser — wires to the project's Content/ folder so the
    // registry is populated before the panel is drawn each frame.
    AssetRegistry m_assetRegistry;
    
    // Material assets by virtual path (/Game -> Assets/, /Engine -> engine
    // Content/Engine) and the bridge that makes the scene's materials, meshes
    // and textures resident in the renderer.
    AssetPathResolver m_assetPaths;
    // Declared after m_assetPaths so it unregisters (stopping any play session)
    // while the resolver the XGraph scene system borrows is still alive.
    RegistrationSet m_xgraphRegistrations;
    RegistrationSet m_animationBlueprintRegistrations;
    // Prefabs already reported missing (warned once until they are back).
    std::set<std::string> m_missingPrefabs;
    // "LUMA PLUGINS" branding face (Rubik Iso), loaded when the Plugins window first opens.
    std::unique_ptr<Slate::Font> m_pluginsBrandFont;
    std::unique_ptr<Material::MaterialLibrary> m_materials;
    std::unique_ptr<Import::ImportSession> m_importSession;
    struct PendingTranslate;
    std::shared_ptr<PendingTranslate> m_translate;  // source being read for the Import window
    // Cached "source changed?" per imported asset; checked on the Job System.
    std::unique_ptr<Import::SourceWatch> m_sourceWatch;
    Editor::Panels::ImportDialog m_importDialog;
    std::filesystem::path m_importDest;
    std::string m_importVirtual;
    bool m_importActive = false;
    Tasks::TaskToken m_importTask;  // Background Tasks entry while an import runs
    u64 m_importTotal = 0;
    Audio::AudioPreview* m_audioPreview = nullptr;
    SceneRender::MaterialSceneBridge m_bridge;
    // Drives the editing-time (not-playing) ABP viewport preview on the authoring
    // scene. During Play the identically-constructed engine system registered in
    // SceneSystems() takes over on the play scene (see m_animationBlueprintRegistrations),
    // so one implementation serves both the editor and a standalone build.
    std::unique_ptr<AnimationBlueprintSystem> m_animationBlueprintPreview;
    std::vector<LineVertex> m_overlayLines;  // gizmo + DebugDraw overlay, this frame
    std::vector<LineVertex> m_debugLines;    // DebugDraw depth-tested lines, this frame
    std::vector<OverlaySurfaceVertex> m_navigationSurface;  // baked navmesh, this frame
    VFS::FileWatcher m_assetWatcher;
    std::unordered_set<std::string> m_watchedFiles;
    usize m_watchedRegistrySize = 0;
    f32 m_watchTimer = 0.0f;
    // Preview scene for material/mesh thumbnails and the Material Editor.
    std::unique_ptr<MaterialPreview> m_preview;
    // A SEPARATE preview scene dedicated to the Rig Builder's character viewport,
    // so its character/skeleton/rig rendering never shares the actor, materials
    // or render state of the material/thumbnail preview above.
    std::unique_ptr<MaterialPreview> m_characterPreview;
    std::vector<std::unique_ptr<Editor::Panels::MaterialEditorPanel>> m_materialEditors;
    std::vector<std::unique_ptr<MaterialEditors::MaterialGraphEditor>> m_graphEditors;
    std::vector<std::unique_ptr<AnimationBlueprintEditor>> m_animationBlueprintEditors;
    std::unique_ptr<XGraphEditor> m_xgraphEditor;
    std::vector<std::unique_ptr<CanvasEditor::CanvasEditor>> m_canvasEditors;
    std::vector<std::unique_ptr<InputEditor::InputMappingEditor>> m_inputEditors;
    std::unique_ptr<UI::RuntimeFontProvider> m_canvasFonts;
    std::unordered_map<std::string, TextureHandle> m_canvasTextures;
    struct ViewportCanvas {
        std::filesystem::file_time_type modified{};
        std::shared_ptr<UI::CanvasAsset> asset;
        std::unique_ptr<UI::CanvasInstance> instance;
        UI::LayoutEngine layout;
        UI::CanvasRenderer renderer;
    };
    std::unordered_map<std::string, ViewportCanvas> m_viewportCanvases;
    std::vector<SceneInstance> m_cameraPreviewInstances;
    bool m_showCanvasCreationDialog = false;
    Entity m_canvasCreationEntity = kNullEntity;
    std::string m_canvasCreationName = "NewCanvas";
    bool m_showNewSceneDialog = false;                   // File > New Scene chooser
    SceneTemplate m_newSceneSelection = SceneTemplate::Basic;  // highlighted option
    std::vector<std::filesystem::path> m_recentScenes;   // most-recent first (persisted)
    bool m_recentScenesLoaded = false;
    // Pending viewport->scene thumbnail capture (async: CaptureFrame writes the
    // full-window PNG a frame or two later; we then crop + downscale it).
    bool m_scenePreviewPending = false;
    int m_scenePreviewDelay = 0;                 // frames to wait before reading
    int m_scenePreviewWait = 0;                  // frames left before giving up
    std::filesystem::path m_scenePreviewFull;    // temp full-window capture
    std::filesystem::path m_scenePreviewTarget;  // per-scene cache PNG
    std::filesystem::path m_scenePreviewScene;   // the scene being captured
    std::vector<std::unique_ptr<MaterialEditors::MaterialInstanceEditor>> m_instanceEditors;
    MaterialEditors::EditorIconSet m_materialEditorIcons;
    std::vector<std::unique_ptr<Slate::Font>> m_materialGraphFonts;
    std::string m_uiFontPath;  // the UI font file (Content/Editor/Fonts/...), for the editors' extra sizes
    bool m_materialEditorAssetsLoaded = false;
    std::string m_closingEditor;                // dirty tab awaiting Save/Discard/Cancel
    std::string m_closingWindow;                // its asset window id ("" = a dock tab)
    // Asset editor windows (window row above the toolbar; Home = level editor).
    Editor::AssetWindowManager m_windows;
    RegistrationToken m_inputAssetRegistration;
    RegistrationToken m_inputComponentRegistration;
    RegistrationSet m_inputRegistrations;
    Slate::Rect m_windowWorkArea{0, 60, 1280, 640};  // under the row, above the status bar
    std::vector<std::string> m_editorsToDelete;  // closed tabs, freed after the dock draws
    bool m_showAnimationBlueprintDialog = false;
    std::filesystem::path m_animationBlueprintFolder;
    std::string m_animationBlueprintName = "NewAnimation";
    std::string m_animationBlueprintSkeletonSearch;
    std::string m_selectedAnimationBlueprintSkeleton;
    std::vector<SkeletonPickerEntry> m_animationBlueprintSkeletons;
    std::unordered_map<std::string, std::vector<std::string>> m_skeletonPreviewMeshesByAsset;
    bool m_skeletonPreviewMeshIndexBuilt = false;
    f32 m_animationBlueprintSkeletonScroll = 0.0f;
    bool m_closeRequested = false;
    bool m_closeConfirmed = false;
    bool m_relaunch = false;

    // Package Project dialog state.
    bool m_packageRequested = false;
    std::string m_packageOutputDir;
    std::string m_packageConfig = "Development";
    std::string m_packageStatus;
    bool m_packageOk = false;
    bool m_packageCookAllScenes = true;
    std::vector<std::string> m_packageIncludedScenes;


    TextureHandle m_iconPlay = 0;
    TextureHandle m_iconPause = 0;
    TextureHandle m_iconStop = 0;
    IconSet m_icons;

    // ---- Panels (one per docked pane) ---------------------------------------
    Editor::Panels::WorldOutlinerPanel m_outlinerPanel;
    Editor::Panels::LandscapePanel m_landscapePanel;
    Editor::Panels::ProMeshPanel m_proMeshPanel;
    enum class LevelMode { Selection, Landscape, ProMesh };
    LevelMode m_levelMode = LevelMode::Selection;
    // ProMesh mode state. The editable topology lives in the target actor's
    // ProMeshComponent; this is the editor-side selection + drag snapshot.
    ProMesh::MeshSelection m_proMeshSelection;
    Entity m_proMeshTarget = kNullEntity;
    // Snapshot captured at the start of a geometry gizmo drag (undo restore).
    ProMesh::EditableMesh m_proMeshDragStart;
    bool m_proMeshDragging = false;
    // Interactive extrude: when the Extrude tool's gizmo drag begins we build the
    // extruded walls+cap once (at zero offset) and then slide the cap for the rest
    // of the drag. m_proMeshExtrudeBefore is the pre-extrude mesh (undo "before").
    bool m_proMeshExtruding = false;
    bool m_proMeshExtrudeMoved = false;  // the cap actually moved during the drag
    ProMesh::EditableMesh m_proMeshExtrudeBefore;
    // Procedural resize: scaling a still-parametric primitive in Object mode drives
    // its dimension parameters (regenerating the mesh, e.g. adding stair steps)
    // instead of transforming raw vertices. m_proMeshParamBefore is the pre-drag
    // parameter snapshot (undo "before"; also restored on cancel).
    bool m_proMeshParamResize = false;
    ProMesh::PrimitiveParams m_proMeshParamBefore;
    // ProMesh Create: interactive primitive placement (Unreal Modeling-Mode
    // style). A grid click arms a kind; a viewport hover shows a wireframe
    // ghost; a click drops a real actor that waits for Accept / Cancel.
    bool m_pmPlaceArmed = false;
    ProMesh::PrimitiveKind m_pmPlaceKind = ProMesh::PrimitiveKind::Box;
    bool m_pmPlaceHoverValid = false;
    Math::Vec3 m_pmPlaceHover{0.0f, 0.0f, 0.0f};
    Entity m_pmPlacePending = kNullEntity;  // dropped actor awaiting accept/cancel
    bool m_pmPlaceGizmoDragging = false;    // a gizmo drag on the pending actor
    // ProMesh interactive tool mode: click a tool (e.g. Extrude) to enter the
    // mode, pick what to operate on in the viewport, then a confirm bar applies
    // (Done) or discards (Cancel) as one undo step. While a mode or a pending
    // create is live the standard Inspector transform gizmo is suppressed.
    bool m_pmToolMode = false;
    Editor::Panels::ProMeshTool m_pmToolModeTool = Editor::Panels::ProMeshTool::Extrude;
    Editor::LandscapeSystem m_landscapeSystem;
    Editor::EditorHistory m_history;  // global undo / redo
    // Transforms captured at the start of a viewport gizmo drag (one undo step).
    std::vector<std::pair<Entity, TransformComponent>> m_transformEdit;
    bool m_transformEditing = false;
    f32 m_historyScroll = 0.0f;  // Transaction History panel scroll offset
    std::chrono::steady_clock::time_point m_landscapeStrokeTime{};
    bool m_landscapeStrokeActive = false;
    std::vector<u16> m_landscapeHeightsBefore;  // snapshot at a sculpt stroke's start
    bool m_landscapeEditCapturing = false;      // a height edit is being captured
    // Asset blending: the landscape height field uploaded as a bindless R16 cache
    // (reserved path) so asset materials can sample terrain height, plus the
    // world mapping an asset's Landscape Height Sample node needs.
    Material::LandscapeHeightCacheParams m_landscapeHeightCacheParams;
    bool m_landscapeHeightCacheResident = false;
    Material::LandscapeMaterialSpec m_landscapeTerrainSpec;  // landscape surface (asset blend target)
    bool m_landscapeTerrainSpecValid = false;
    void SyncLandscapeHeightCache(const LandscapeComponent& ls, Entity entity, SceneRenderer& renderer);

    // ---- Inspector property-edit undo ---------------------------------------
    // Serialized component payloads of the selection, captured before the dock
    // draws, so a finished Inspector edit (scrub / typed value / toggle / colour)
    // becomes one undo step. See BuildPanelContext / Begin/EndPropertyEditFrame.
    struct PropComponent {
        std::string id;      // ComponentDesc::id
        SerialValue payload;
    };
    struct PropSnapshotEntity {
        Entity entity;
        std::vector<PropComponent> components;
    };
    Editor::Panels::PropertyEditSignal m_propEdit;       // this frame's accumulated activity
    std::vector<PropSnapshotEntity> m_propFrameBefore;   // selection payloads before this frame
    std::vector<PropSnapshotEntity> m_propSessionBefore;  // frozen at the edit session's start
    bool m_propSessionOpen = false;
    bool m_propSpinDrag = false;      // a numeric scrub is in progress
    bool m_propFrameCaptured = false;  // BeginPropertyEditFrame ran this frame

    std::vector<PropSnapshotEntity> CapturePropertySnapshot() const;
    void BeginPropertyEditFrame();
    void EndPropertyEditFrame(Slate::Context& ui);
    void PushPropertyEditUndo(const std::vector<PropSnapshotEntity>& before);
    Editor::Panels::ViewportPanel m_viewportPanel;
    Editor::Panels::PreferencesPanel m_preferences;
    bool m_preferencesOpen = false;
    Editor::Panels::InspectorPanel m_inspectorPanel;
    Editor::Panels::ConsolePanel m_consolePanel;
    Editor::Panels::ContentBrowserPanel m_contentBrowser;
    ContentBrowserIconSet m_contentBrowserIcons;
    Editor::Panels::BackgroundTasksPanel m_backgroundTasks;
    Jobs::JobSystem* m_jobs = nullptr;
    Tasks::TaskManager* m_tasks = nullptr;

    // Renderer for thumbnail generation
    Luma::Renderer* m_renderer = nullptr;


    // Holds the source SceneView for the deferred pipeline. Must outlive the
    // DeferredSceneView returned by BuildDeferredSceneView (its sceneData /
    // lightingParams members point into this).
    SceneView m_deferredSceneSource;
    // Same, for the camera-preview view (a grid/overlay-free copy of the frame's
    // scene source). Must outlive the preview DeferredSceneView.
    SceneView m_cameraPreviewSceneSource;

    // Editor-only camera model (UE SM_CineCam-style): loaded once, instanced at
    // each camera's transform, hidden during play.
    MeshHandle m_cameraModelMesh = kInvalidHandle;
    bool m_cameraModelLoaded = false;
    u32 m_cameraModelSections = 0;              // one per baked colour bucket
    std::vector<Math::Vec3> m_cameraModelColors;  // base colour per section
    // Count of real scene instances before the editor camera models are
    // appended; the camera preview uses only these so a camera never films the
    // editor's own camera gizmos.
    u32 m_sceneInstanceCount = 0;
    void EnsureCameraModel();     // lazy-load + upload SM_Camera.lmesh
    void AppendCameraModels();    // append an instance per CameraComponent

    Editor::Panels::PanelContext BuildPanelContext();
};

}  // namespace Luma
