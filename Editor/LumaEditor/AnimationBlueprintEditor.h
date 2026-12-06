#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "Luma/GraphEditor/GraphController.h"
#include "Luma/GraphEditor/GraphEditorWidget.h"
#include "Luma/Editor/Panels/ContentBrowser.h"
#include "Luma/Material/GraphAssets.h"
#include "Luma/Slate/DockSpace.h"
#include "Luma/Scene/AnimationGraph.h"
#include "Luma/Scene/AnimationBlueprintDocument.h"

namespace Luma {

// Luma Animation Blueprint Graph (LABG): state-machine graph data presented
// through the same node canvas used by the Material Graph Editor.
class AnimationBlueprintEditor {
public:
    AnimationBlueprintEditor(std::string assetPath, std::filesystem::path file,
                             AssetRegistry* assets, Renderer* renderer);
    const std::string& AssetPath() const { return m_assetPath; }
    std::string Title() const;
    bool IsDirty() const { return m_dirty; }
    bool Save(std::string* error);
    void DrawPreview(Slate::Context& ui, const Slate::Rect& area);
    void DrawDetails(Slate::Context& ui, const Slate::Rect& area);
    void DrawVariables(Slate::Context& ui, const Slate::Rect& area);
    void SetToolbarIcons(TextureHandle save, TextureHandle browse, TextureHandle compile) {
        m_saveIcon = save; m_browseIcon = browse; m_compileIcon = compile;
    }
    // The shared "LUMA ___" brand face for the graph's "LUMA ANIMATION" mark, so
    // it reads at the same size/style as every other editor window.
    void SetWatermarkFont(const Slate::Font* font) { m_widget.SetWatermark("LUMA ANIMATION", font); }
    void SetContentBrowserIcons(TextureHandle sortUp, TextureHandle sortDown,
                                TextureHandle searchGlass, TextureHandle folder,
                                TextureHandle reload, TextureHandle importTex,
                                TextureHandle openFolder, TextureHandle expandArrow,
                                TextureHandle retractArrow) {
        m_contentBrowser.SetIcons(sortUp, sortDown, searchGlass, folder, reload,
                                  importTex, openFolder, expandArrow, retractArrow);
    }
    void Draw(Slate::Context& ui, const Slate::Rect& rect,
              Editor::Panels::PanelContext& panelContext);
    void DrawFloating(Slate::Context& ui);

private:
    class Model final : public GraphEditor::IGraphModel {
    public:
        explicit Model(AnimationBlueprintDocument& document)
            : document(document), activeGraphId(document.RootGraphId()) {}
        MaterialGraph::Graph& ActiveGraph();
        const MaterialGraph::Graph& ActiveGraph() const;
        bool OpenNode(GraphEditor::NodeId node) override {
            return onOpenNode ? onOpenNode(node) : false;
        }
        std::function<bool(GraphEditor::NodeId)> onOpenNode;
        std::vector<GraphEditor::NodeView> Nodes() const override;
        std::vector<GraphEditor::LinkView> Links() const override;
        GraphEditor::ConnectCheck CanConnect(GraphEditor::PinKey, GraphEditor::PinKey) const override;
        bool Connect(GraphEditor::PinKey, GraphEditor::PinKey) override;
        void BreakLinks(GraphEditor::PinKey) override;
        void SetPosition(GraphEditor::NodeId, GraphEditor::Vec2) override;
        void SetSize(GraphEditor::NodeId, GraphEditor::Vec2) override;
        void SetCommentText(GraphEditor::NodeId, std::string) override;
        bool RemoveNode(GraphEditor::NodeId) override;
        std::vector<GraphEditor::GraphAction> Actions(const GraphEditor::PinKey*) const override;
        GraphEditor::NodeId Spawn(const std::string&, GraphEditor::Vec2) override;
        GraphEditor::NodeId AddReroute(GraphEditor::Vec2) override;
        GraphEditor::NodeId AddComment(GraphEditor::Vec2, GraphEditor::Vec2, std::string) override;
        std::any Snapshot() const override;
        void Restore(const std::any&) override;
        std::string Copy(const std::vector<GraphEditor::NodeId>&) const override;
        std::vector<GraphEditor::NodeId> Paste(const std::string&, GraphEditor::Vec2) override;
        std::vector<std::string> DropTypes() const override { return {"labg/variable"}; }
        GraphEditor::NodeId DropAsset(const std::string&, const std::string&, GraphEditor::Vec2) override;
        bool SetInlineValue(GraphEditor::PinKey, const std::string&) override;
        struct SnapshotData { AnimationBlueprintDocument document; u64 activeGraphId = 0; };
        AnimationBlueprintDocument& document;
        u64 activeGraphId = 0;
    };

    std::string m_assetPath;
    std::filesystem::path m_file;
    AnimationBlueprintDocument m_document;
    Editor::Panels::ContentBrowserPanel m_contentBrowser;
    Model m_model;
    GraphEditor::GraphController m_controller;
    GraphEditor::GraphEditorWidget m_widget;
    Slate::DockSpace m_dock;
    SerialValue m_savedBottomPanelLayout;
    Editor::Panels::PanelContext* m_panelContext = nullptr;
    std::string m_skeletonAsset;
    std::string m_previewSkeletonAsset;
    std::string m_previewMesh;
    std::string m_previewAnimationBlueprint;
    std::string m_linkedAnimGraphTag;
    std::string m_profileName = "Default";
    std::string m_previewSettingsSearch;
    std::string m_additionalMeshCandidate;
    std::vector<std::string> m_additionalMeshes;
    TextureHandle m_saveIcon = 0, m_browseIcon = 0, m_compileIcon = 0;
    bool m_dirty = false;
    bool m_compiled = false;
    bool m_bottomPanelVisible = true;
    bool m_hasSavedBottomPanelLayout = false;
    bool m_allowDifferentSkeletons = true;
    bool m_allowCustomAnimationBlueprint = false;
    bool m_sharedProfile = true;
    bool m_previewShowSky = true;
    bool m_previewShowFloor = true;
    bool m_previewPostProcessing = true;
    bool m_animationSettingsOpen = true;
    bool m_meshSettingsOpen = true;
    bool m_blueprintSettingsOpen = true;
    bool m_additionalMeshesOpen = true;
    bool m_profileSettingsOpen = true;
    bool m_lightingSettingsOpen = false;
    bool m_environmentSettingsOpen = false;
    bool m_postProcessingSettingsOpen = false;
    bool m_editingSettingsOpen = false;
    bool m_previewSettingsPendingCommit = false;
    bool m_previewBlueprintLoadPending = false;
    f32 m_previewSettingsScroll = 0.0f;
    f32 m_nodeDetailsScroll = 0.0f;
    f32 m_variableScroll = 0.0f;
    int m_previewController = 0;
    int m_applicationMethod = 0;
    int m_lightingMode = 0;
    std::string m_previewClip;
    f64 m_previewStartTime = 0.0;
    std::vector<std::string> m_consoleLines;
    f32 m_consoleScroll = 0.0f;
    f32 m_previewYaw = 0.6f;
    f32 m_previewPitch = 0.2f;
    bool m_previewOrbiting = false;
    bool m_previewPanning = false;
    f32 m_previewZoom = 1.0f;
    f32 m_previewPanX = 0.0f;
    f32 m_previewPanY = 0.0f;
    std::optional<AnimationInstance> m_previewRuntime;
    LumaSkeletonData m_previewRuntimeSkeleton;
    std::vector<Math::Mat4> m_previewRuntimePose;
    f64 m_previewLastTime = 0.0;
    bool m_previewRuntimeActive = false;
    std::unordered_map<std::string, std::string> m_detailTextValues;
    bool Compile(Slate::Context& ui);
    void SetBottomPanelVisible(bool visible);
    void DrawBottomPanelToggle(Slate::Context& ui, const Slate::Rect& area);
    void DrawPreviewSettings(Slate::Context& ui, const Slate::Rect& area);
    bool LoadPreviewAnimationBlueprint(std::string_view assetPath, f64 currentTime,
                                      std::string* error = nullptr);
    void LogCompile(std::string message, bool error = false);
    void DrawConsole(Slate::Context& ui, const Slate::Rect& area);
    void DrawGraphPanel(Slate::Context& ui, const Slate::Rect& area);
    bool NavigateToOwnedGraph(GraphEditor::NodeId ownerNode);
    void NavigateToGraph(u64 graphId);
};

} // namespace Luma
