#pragma once

#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "Luma/GraphEditor/GraphController.h"
#include "Luma/GraphEditor/GraphEditorWidget.h"
#include "Luma/GraphEditor/GraphPalette.h"
#include "Luma/Slate/DockSpace.h"
#include "Luma/XGraph/Runtime/ExecutionContext.h"
#include "Luma/XGraph/Validation/GraphCompiler.h"
#include "XGraphGraphModel.h"

namespace Luma {

// Luma Engine's native XGraph visual scripting editor, backed by
// XGraphGraphModel and Luma::XGraph::NodeRegistry.
//
// Layout follows the Unreal Blueprint editor: My Blueprint and the node
// palette on the left, the graph with a breadcrumb in the centre, Details on
// the right, and Compiler Results / Debug Log along the bottom. The toolbar
// compiles the graph with XGraph::GraphCompiler and can simulate the compiled
// entry points against a GraphRuntimeState.
class XGraphEditor {
public:
    XGraphEditor();

    void SetWatermarkFont(const Slate::Font* font);
    bool OpenFile(const std::filesystem::path& file);
    bool SaveFile();
    void Draw(Slate::Context& ui, const Slate::Rect& area);
    void DrawFloating(Slate::Context& ui);

    XGraphGraphModel& Model() noexcept { return m_model; }
    const XGraphGraphModel& Model() const noexcept { return m_model; }
    GraphEditor::GraphController& Controller() noexcept { return m_controller; }

    const std::filesystem::path& AssetPath() const noexcept { return m_assetPath; }
    std::string Title() const;
    bool IsDirty() const noexcept { return m_dirty; }

private:
    void DrawToolbar(Slate::Context& ui, const Slate::Rect& area);
    void DrawGraph(Slate::Context& ui, const Slate::Rect& area);
    void DrawMyBlueprint(Slate::Context& ui, const Slate::Rect& area);
    void DrawPalettePanel(Slate::Context& ui, const Slate::Rect& area);
    void DrawDetails(Slate::Context& ui, const Slate::Rect& area);
    void DrawCompilerResults(Slate::Context& ui, const Slate::Rect& area);
    void DrawDebugLog(Slate::Context& ui, const Slate::Rect& area);
    void DrawBottomPanelToggle(Slate::Context& ui, const Slate::Rect& area);

    void SaveGraph();
    void Compile();
    void StartSimulation(Slate::Context& ui);
    void StopSimulation();
    void FireEntry(XGraph::NodeId entry);
    void SimulateFrame(Slate::Context& ui);
    void RunBeginPlayEntries();

    void MarkDirty();
    void InvalidateCompile();
    void BuildNodeErrors();
    void RefreshEntryList();
    void NavigateToGraph(XGraph::GraphId id);
    void SelectGraph(XGraph::NodeId node);
    XGraph::Graph* FindGraph(XGraph::GraphId id) noexcept;
    std::vector<XGraph::Graph*> GraphPath(XGraph::GraphId id);

    void SetPanelVisible(const std::string& id, bool visible);
    bool PanelVisible(const std::string& id) const;
    void ApplyPanelLayout();
    void ToggleBottomPanels();

    void AddVariable();
    void AddFunction();

    void DrawNodeDetails(Slate::Context& ui, const Slate::Rect& body, f32& y);
    void DrawVariableDetails(Slate::Context& ui, const Slate::Rect& body, f32& y);
    void DrawFunctionDetails(Slate::Context& ui, const Slate::Rect& body, f32& y);

    XGraphGraphModel m_model;
    GraphEditor::GraphController m_controller;
    GraphEditor::GraphEditorWidget m_graph;
    GraphEditor::GraphPalette m_palette{"xgraph.palette"};
    Slate::DockSpace m_dock;
    SerialValue m_fullLayout;
    bool m_hasFullLayout = false;
    std::unordered_map<std::string, bool> m_panelVisible;
    const Slate::Font* m_watermarkFont = nullptr;

    std::filesystem::path m_assetPath;
    std::string m_lastStatusMessage;
    bool m_dirty = false;

    // Compilation.
    bool m_hasCompiled = false;
    bool m_compileSucceeded = false;
    XGraph::CompiledProgram m_program;
    XGraph::DiagnosticLog m_compileDiagnostics;
    f32 m_compilerScroll = 0.0f;

    // Simulation.
    bool m_simulating = false;
    XGraph::GraphRuntimeState m_runtimeState;
    XGraph::DiagnosticLog m_runtimeDiagnostics;
    std::unique_ptr<XGraph::ExecutionContext> m_runtimeContext;
    std::vector<XGraph::NodeId> m_entryNodes;
    std::vector<std::string> m_entryLabels;
    int m_entryIndex = 0;
    f32 m_debugScroll = 0.0f;
    f64 m_lastSimulationTime = 0.0;

    // Details / My Blueprint selection and edit drafts.
    XGraph::VariableId m_selectedVariable = 0;
    XGraph::FunctionId m_selectedFunction = 0;
    std::map<std::string, std::string> m_textDrafts;
    std::unordered_map<XGraph::GraphId, GraphEditor::ViewTransform> m_views;
    Slate::Rect m_graphCanvas{};
    f32 m_detailsScroll = 0.0f;
    f32 m_blueprintScroll = 0.0f;

    // Palette actions are rebuilt only when the active graph (and therefore
    // its allowed node context) changes.
    std::vector<GraphEditor::GraphAction> m_paletteActions;
    XGraph::GraphId m_paletteGraphId = 0;
};

}  // namespace Luma
