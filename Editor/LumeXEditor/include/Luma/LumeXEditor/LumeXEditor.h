#pragma once

#include <filesystem>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

#include "Luma/Core/Types.h"
#include "Luma/LumeX/Assets/LumeXAssets.h"
#include "Luma/LumeX/Runtime/LumeXService.h"
#include "Luma/Serialization/SerialValue.h"
#include "Luma/Slate/Context.h"
#include "Luma/Slate/DockSpace.h"
#include "Luma/Slate/Font.h"
#include "Luma/GraphEditor/GraphEditorWidget.h"

// Luma::LumeXEditor - the native LumeX particle & VFX editor.
//
// One instance edits one `.lumex` system asset. It owns the authoring document
// (emitters, module stack, node graph, parameters, curves, playback), compiles
// that document into the runtime emitter configuration, and drives a real
// LumeXService instance for the preview. The host (EditorScreen) wraps it in an
// AssetWindowManager tab so save/dock/close behave like every other asset editor.

namespace Luma {

// The authoring module catalog lives in the editor implementation; the public
// header only needs the type name for a reference parameter.
struct ModuleDef;

using LumeX::LumeXEmitterAsset;
using LumeX::LumeXModuleBinding;
using LumeX::LumeXService;
using LumeX::LumeXSystemAsset;

struct LumeXEditorServices {
    // Open another asset editor (used by the editor's Asset Browser). The host
    // decides whether to reuse a tab or open a new one.
    std::function<void(const std::filesystem::path&)> openAsset;
    // Route messages to the editor Output Log.
    std::function<void(std::string_view level, std::string_view message)> log;
    // Optional Content root used to seed the Asset Browser.
    std::filesystem::path contentRoot;
    // Material assets available to the picker and their Content Browser thumbnails.
    std::function<std::vector<std::string>()> listMaterials;
    // Texture assets for the sprite material slots (sheet / normal map).
    std::function<std::vector<std::string>()> listTextures;
    std::function<TextureHandle(const std::string& assetPath)> assetThumbnail;
    // GPU-rendered HDR floor used below the editor's live particle overlay.
    std::function<TextureHandle(u32 width, u32 height, const Math::Vec3& eye,
                                const Math::Vec3& target)> renderPreviewFloor;
    // GPU-rendered full 3D + volumetric LumeX preview scene.
    std::function<TextureHandle(std::span<const LumeX::RenderParticleSprite> particles,
                                u32 width, u32 height, const Math::Vec3& eye,
                                const Math::Vec3& target, bool showFloor)> renderPreviewScene;
};

class LumeXEditor {
public:
    explicit LumeXEditor(LumeXEditorServices services = {});
    ~LumeXEditor();

    LumeXEditor(const LumeXEditor&) = delete;
    LumeXEditor& operator=(const LumeXEditor&) = delete;

    bool OpenFile(const std::filesystem::path& file);
    bool Reload();
    bool SaveFile();

    bool IsDirty() const { return m_dirty; }
    bool HasCompileErrors() const;
    std::string Title() const;
    const std::filesystem::path& AssetPath() const { return m_assetPath; }
    void SetWatermarkFont(const Slate::Font* font) { m_watermarkFont = font; }

    // Commands the host's LumeX menu drives.
    void CompileNow() { Compile(); }
    void ResetLayout();
    bool Undo();
    bool Redo();
    bool PlayPause();
    void StopAndReset();

    void Draw(Slate::Context& ui, const Slate::Rect& area);
    void DrawFloating(Slate::Context& ui);

private:
    class ModuleGraphModel;
    enum class CompileState : u8 { Never, Dirty, Compiling, Compiled, Failed };
    enum class SelectionKind : u8 { None, System, Emitter, Module, Parameter, Node };
    // Lifetime channels the Curve Editor authors. Density/Emission/Temperature
    // drive the volumetric renderer (smoke thickness, glow, blackbody colour).
    enum class CurveMode : u8 { Size, Alpha, Color, Density, Emission, Temperature };

    struct Selection {
        SelectionKind kind = SelectionKind::None;
        int emitter = -1;
        int module = -1;
        std::string key;
    };

    struct Diagnostic {
        enum class Severity : u8 { Info, Warning, Error };
        Severity severity = Severity::Error;
        std::string message;
        int emitter = -1;
        int module = -1;
    };

    struct CameraState {
        f32 yaw = 0.7f;
        f32 pitch = 0.32f;
        f32 distance = 7.0f;
        Math::Vec3 target{0.0f, 1.2f, 0.0f};
    };

    struct GraphAuthoring {
        std::vector<Slate::Vec2> modulePositions;
        std::vector<bool> moduleConnected;
        Slate::Vec2 pan{0.0f, 0.0f};
        f32 zoom = 1.0f;
    };

    struct EditorPrefs {
        bool autoCompile = true;
        bool showGrid = true;
        bool showBounds = true;
        bool showStatsOverlay = true;
        bool snapTimelineToFrames = true;
        bool wireframePreview = false;
        f32 defaultPreviewQuality = 2.0f;  // 0 Low, 1 Medium, 2 High, 3 Ultra
    };

    struct SamplePoint {
        f32 particles = 0.0f;
        f32 tickMs = 0.0f;
        f32 emitters = 0.0f;
    };

    // --- Panels ------------------------------------------------------------
    void DrawToolbar(Slate::Context& ui, const Slate::Rect& rect);
    void DrawStatusBar(Slate::Context& ui, const Slate::Rect& rect);
    void DrawHierarchy(Slate::Context& ui, const Slate::Rect& rect);
    void DrawPreview(Slate::Context& ui, const Slate::Rect& rect);
    void DrawGraph(Slate::Context& ui, const Slate::Rect& rect);
    void InitializeModuleGraph();
    void DrawModuleStack(Slate::Context& ui, const Slate::Rect& rect);
    void DrawAssetBrowser(Slate::Context& ui, const Slate::Rect& rect);
    void DrawTimeline(Slate::Context& ui, const Slate::Rect& rect);
    void DrawCurveEditor(Slate::Context& ui, const Slate::Rect& rect);
    void DrawParameters(Slate::Context& ui, const Slate::Rect& rect);
    void DrawPerformance(Slate::Context& ui, const Slate::Rect& rect);
    void DrawDetails(Slate::Context& ui, const Slate::Rect& rect);

    // --- Commands ----------------------------------------------------------
    void NewAsset(std::string_view templateName);
    void AddEmitter();
    void DuplicateEmitter(int index);
    void DeleteEmitter(int index);
    void AddModule(int emitterIndex, std::string_view moduleType);
    void RemoveModule(int emitterIndex, int moduleIndex);
    void MoveModule(int emitterIndex, int moduleIndex, int delta);
    void EnsureModules(int emitterIndex);
    void EnsureGraph(int emitterIndex);
    void EnsureStandardParameters();
    // Add or remove the link user-parameter -> emitter property (Multiply for
    // scalars, Add for vector parameters), then recompile the preview.
    void ToggleParameterBinding(const std::string& parameter, const std::string& emitterId,
                                const std::string& property);
    void DrawModuleParamRows(Slate::Context& ui, const Slate::Rect& rect, LumeXModuleBinding& binding,
                             const ModuleDef& def, f32& y, f32 rowHeight, f32 labelWidth);
    void ApplyModules(LumeXEmitterAsset& emitter) const;
    // Details-panel edits change emitter fields directly; modules are the
    // compile-time source of truth, so write those fields back into the
    // owning modules (adding a module when the emitter has none for a field
    // that is now in use). Without this, Compile/Save re-applies stale module
    // values and silently discards the Details edit.
    void SyncModulesFromEmitter(int emitterIndex);
    void DrawDetailsPanel(Slate::Context& ui, const Slate::Rect& rect);
    void ApplyAllModules(LumeXSystemAsset& asset) const;
    void Compile();
    void RebuildPreview(bool seekToCurrentTime = true);

    // --- Document ----------------------------------------------------------
    SerialValue SaveDocument() const;
    bool LoadDocument(const SerialValue& root);
    void LoadEditorData(const SerialValue& root);
    SerialValue SaveEditorData() const;
    void PushUndo(std::string_view reason = {});
    void RestoreDocument(const SerialValue& root);
    void MarkDirty();
    void MarkCompileDirty();

    // --- Playback / preview ------------------------------------------------
    f32 Duration() const;
    void ResetPreview();
    int PreviewSeekSteps(f32 time, f32 fixed);
    void SeekTo(f32 time);
    void StepSimulation(f32 dt);
    void DestroyPreview();
    void UpdateSimulation(Slate::Context& ui);
    void CollectPreviewSprites();

    // --- Selection ---------------------------------------------------------
    LumeXEmitterAsset* SelectedEmitter();
    const LumeXEmitterAsset* SelectedEmitter() const;
    LumeXModuleBinding* SelectedModule();
    bool IsSystemSelected() const { return m_selection.kind == SelectionKind::System; }
    void SelectSystem();
    void SelectEmitter(int index);
    void SelectModule(int emitterIndex, int moduleIndex);

    // --- Helpers -----------------------------------------------------------
    std::string UniqueEmitterName(std::string_view base) const;
    const Slate::Font& MonospaceFont(Slate::Context& ui) const { return ui.monoFont(); }
    void Log(std::string_view level, std::string_view message) const;

    // --- State -------------------------------------------------------------
    LumeXEditorServices m_services;
    std::filesystem::path m_assetPath;
    LumeXSystemAsset m_asset;          // authoring document (includes modules)
    LumeXSystemAsset m_compiledAsset;  // last successful compile fed to the preview
    bool m_dirty = false;
    bool m_loaded = false;

    CompileState m_compileState = CompileState::Never;
    std::vector<Diagnostic> m_diagnostics;
    bool m_showDiagnostics = true;
    f32 m_lastEditTime = -1000.0f;
    u64 m_editRevision = 0;  // bumped on every edit (MarkCompileDirty)
    std::string m_statusMessage = "Ready";
    f32 m_statusTime = 0.0f;

    Selection m_selection;
    std::vector<GraphAuthoring> m_graphs;
    std::unique_ptr<GraphEditor::IGraphModel> m_graphModel;
    std::unique_ptr<GraphEditor::GraphController> m_graphController;
    std::unique_ptr<GraphEditor::GraphEditorWidget> m_graphWidget;
    EditorPrefs m_prefs;
    CameraState m_camera;

    // Dock layout
    Slate::DockSpace m_dock;
    SerialValue m_defaultLayout;
    bool m_hasDefaultLayout = false;
    bool m_layoutDirty = false;

    // Playback
    LumeXService m_previewService;
    LumeX::InstanceHandle m_previewInstance;
    bool m_playing = false;
    bool m_loop = true;
    f32 m_simSpeed = 1.0f;
    f32 m_time = 0.0f;
    f32 m_frameTime = 1.0f / 60.0f;
    f32 m_lastUiTime = 0.0f;
    bool m_seekPending = false;
    f32 m_seekTarget = 0.0f;
    bool m_hasPreviewInstance = false;

    // Stats
    std::vector<SamplePoint> m_samples;
    f32 m_lastTickMs = 0.0f;
    f32 m_lastFrameMs = 0.0f;
    f32 m_smoothedTickMs = 0.0f;
    LumeX::LumeXStatistics m_stats;

    // Panels / UI scratch
    std::string m_hierarchySearch;
    std::string m_parameterSearch;
    std::string m_assetSearch;
    std::string m_newParameterName;
    int m_newParameterType = 0;
    int m_moduleAddType = 0;
    std::vector<std::filesystem::path> m_assetFiles;
    f32 m_assetScanTime = -1000.0f;
    f32 m_hierarchyScroll = 0.0f;
    f32 m_detailsScroll = 0.0f;
    f32 m_detailsContentHeight = 1400.0f;
    f32 m_parametersScroll = 0.0f;
    f32 m_assetScroll = 0.0f;
    f32 m_performanceScroll = 0.0f;
    int m_graphSelectedNode = -1;
    int m_curveSelectedKey = -1;
    int m_curveSelectedStop = -1;
    bool m_curveDragging = false;
    f32 m_curveDragValueMax = 0.0f;  // value range frozen for the active key drag
    bool m_curveDraggingStop = false;
    bool m_timelineDragging = false;
    bool m_draggingGraphNode = false;
    CurveMode m_curveMode = CurveMode::Size;
    static LumeX::LumeXCurve* ScalarCurveFor(LumeX::LumeXEmitterAsset& em, CurveMode mode);
    bool m_graphPanning = false;
    bool m_previewOrbiting = false;
    bool m_previewPanning = false;
    std::vector<LumeX::RenderParticleSprite> m_previewSprites;

    // Undo/redo snapshots (document JSON)
    std::vector<SerialValue> m_undo;
    std::vector<SerialValue> m_redo;
    f32 m_lastUndoTime = -1000.0f;

    const Slate::Font* m_watermarkFont = nullptr;
};

}  // namespace Luma
