#include "XGraphEditor.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <sstream>

#include "Luma/XGraph/Core/XGraphRegistry.h"
#include "Luma/XGraph/Graph/XGraphSerializer.h"

namespace Luma {

namespace {

constexpr std::string_view kBeginPlayId = "xg.lifecycle_and_engine_events.begin_play";
constexpr std::string_view kEndPlayId = "xg.lifecycle_and_engine_events.end_play";
constexpr std::string_view kTickId = "xg.lifecycle_and_engine_events.tick";
constexpr std::string_view kFixedTickId = "xg.lifecycle_and_engine_events.fixed_tick";
constexpr std::string_view kRerouteId = "xg.flow_and_execution.reroute";
constexpr std::string_view kCommentId = "xg.debug_logs_and_graph_profiler.comment_box";

const char* kPanelIds[] = {"graph",       "myblueprint", "palette",
                           "details",     "compiler",    "debug"};

bool IsNumericType(std::string_view typeId) {
    return typeId == "Int32" || typeId == "Int64" || typeId == "Float" ||
           typeId == "Double" || typeId == "Seconds" || typeId == "Hz" ||
           typeId == "Percentage" || typeId == "Degrees" || typeId == "Angle" ||
           typeId == "Distance" || typeId == "Speed";
}

bool IsIntegerType(std::string_view typeId) {
    return typeId == "Int32" || typeId == "Int64" || typeId == "Int" ||
           typeId == "Byte";
}

SerialValue DefaultValueForType(std::string_view typeId) {
    if (typeId == "Bool") return SerialValue(false);
    if (IsIntegerType(typeId)) return SerialValue(i64{0});
    if (IsNumericType(typeId)) return SerialValue(0.0);
    if (typeId == "String" || typeId == "Name" || typeId == "Text") return SerialValue("");
    if (typeId == "Vector2") return SerialValue("(0, 0)");
    if (typeId == "Vector3") return SerialValue("(0, 0, 0)");
    if (typeId == "Vector4") return SerialValue("(0, 0, 0, 0)");
    if (typeId == "Rotator") return SerialValue("(0, 0, 0)");
    if (typeId == "Transform") return SerialValue("(0, 0, 0)");
    if (typeId == "LinearColor") return SerialValue("(1, 1, 1, 1)");
    return SerialValue::MakeArray();
}

std::string FormatValue(const SerialValue& value) {
    if (value.IsNull()) return "None";
    if (value.IsBool()) return value.AsBool() ? "true" : "false";
    if (value.IsInt()) return std::to_string(value.AsInt());
    if (value.IsFloat()) {
        std::ostringstream out;
        out << value.AsFloat();
        return out.str();
    }
    return value.AsString();
}

std::string FormatMilliseconds(double ms) {
    std::ostringstream out;
    out.setf(std::ios::fixed);
    out.precision(ms < 10.0 ? 2 : 1);
    out << ms << " ms";
    return out.str();
}

std::string UniqueName(const XGraph::Graph& graph, std::string_view prefix) {
    for (usize n = 1;; ++n) {
        const std::string candidate = std::string(prefix) + std::to_string(n);
        if (!graph.FindVariableByName(candidate)) return candidate;
    }
}

std::string UniqueFunctionName(const XGraph::Graph& graph, std::string_view prefix) {
    for (usize n = 1;; ++n) {
        const std::string candidate = std::string(prefix) + std::to_string(n);
        if (!graph.FindFunctionByName(candidate) && !graph.FindSubgraphByName(candidate))
            return candidate;
    }
}

const XGraph::NodeDefinition* DefinitionOf(const XGraph::NodeInstance& node) {
    return XGraph::NodeRegistry::Default().FindNodeDefinition(node.nodeTypeId);
}

std::string NodeLabel(const XGraph::NodeInstance& node) {
    if (!node.displayTitle.empty()) return node.displayTitle;
    if (const auto* def = DefinitionOf(node)) return def->displayName;
    return node.nodeTypeId;
}

}  // namespace

XGraphEditor::XGraphEditor()
    : m_controller(m_model), m_graph(m_controller, "xgraph") {
    m_graph.SetWatermark("LUMA XGRAPH");

    m_palette.onPick = [this](const std::string& actionId) {
        const Slate::Vec2 center{
            m_graphCanvas.x + m_graphCanvas.w * 0.5f,
            m_graphCanvas.y + m_graphCanvas.h * 0.5f};
        const Slate::Vec2 graphPos =
            m_graph.View().ToGraph(center, {m_graphCanvas.x, m_graphCanvas.y});
        if (m_controller.SpawnAction(actionId, graphPos) != 0) {
            m_lastStatusMessage = "Added " + actionId;
        }
    };

    m_controller.onChanged = [this] {
        MarkDirty();
        InvalidateCompile();
    };
    m_controller.onSelectionChanged = [this] {
        m_selectedVariable = 0;
        m_selectedFunction = 0;
        m_detailsScroll = 0.0f;
    };

    for (const char* id : kPanelIds) m_panelVisible[id] = true;

    m_dock.AddPanel("graph", "Graph", [this](Slate::Context& ui, const Slate::Rect& r) {
        DrawGraph(ui, r);
    });
    m_dock.AddPanel("myblueprint", "My Blueprint",
                    [this](Slate::Context& ui, const Slate::Rect& r) {
                        DrawMyBlueprint(ui, r);
                    });
    m_dock.AddPanel("palette", "Palette", [this](Slate::Context& ui, const Slate::Rect& r) {
        DrawPalettePanel(ui, r);
    });
    m_dock.AddPanel("details", "Details", [this](Slate::Context& ui, const Slate::Rect& r) {
        DrawDetails(ui, r);
    });
    m_dock.AddPanel("compiler", "Compiler Results",
                    [this](Slate::Context& ui, const Slate::Rect& r) {
                        DrawCompilerResults(ui, r);
                    });
    m_dock.AddPanel("debug", "Debug Log", [this](Slate::Context& ui, const Slate::Rect& r) {
        DrawDebugLog(ui, r);
    });

    m_dock.DockRoot("graph");
    m_dock.DockWith("myblueprint", "graph", Slate::DockDir::Left, 0.22f);
    m_dock.DockWith("palette", "myblueprint", Slate::DockDir::Down, 0.58f);
    m_dock.DockWith("details", "graph", Slate::DockDir::Right, 0.24f);
    m_dock.DockWith("compiler", "graph", Slate::DockDir::Down, 0.28f);
    m_dock.DockWith("debug", "compiler", Slate::DockDir::Center, 0.5f);
    m_dock.FocusPanel("myblueprint");
    m_dock.FocusPanel("compiler");
    m_dock.FocusPanel("graph");

    m_fullLayout = m_dock.SaveLayout();
    m_hasFullLayout = true;
    m_dock.onLayoutChanged = [this] {
        // Keep the user's arrangement as the baseline that panel toggles
        // restore, but only while every panel is actually visible.
        const bool allVisible = std::all_of(std::begin(kPanelIds), std::end(kPanelIds),
                                            [this](const char* id) { return PanelVisible(id); });
        if (allVisible) {
            m_fullLayout = m_dock.SaveLayout();
            m_hasFullLayout = true;
        }
    };
}

void XGraphEditor::SetWatermarkFont(const Slate::Font* font) {
    m_watermarkFont = font;
    m_graph.SetWatermark("LUMA XGRAPH", font);
}

std::string XGraphEditor::Title() const {
    std::string name = m_assetPath.empty() ? "XGraph" : m_assetPath.stem().string();
    if (m_dirty) name += "*";
    return name;
}

bool XGraphEditor::OpenFile(const std::filesystem::path& file) {
    XGraph::Graph loaded;
    XGraph::DiagnosticLog diag;
    if (!XGraph::GraphSerializer::LoadFromFile(file.string(), XGraph::NodeRegistry::Default(),
                                               loaded, &diag)) {
        m_lastStatusMessage = "Failed to load: " + file.filename().string();
        return false;
    }

    StopSimulation();
    m_model.RootGraph() = std::move(loaded);
    m_model.SetActiveGraphId(m_model.RootGraph().Id());
    m_model.ClearNodeErrors();
    m_controller.Sel().Clear();
    m_controller.History().Clear();
    m_views.clear();
    m_textDrafts.clear();
    m_selectedVariable = 0;
    m_selectedFunction = 0;
    m_detailsScroll = 0.0f;
    m_blueprintScroll = 0.0f;
    m_compileDiagnostics.Clear();
    m_hasCompiled = false;
    m_compileSucceeded = false;
    m_program = {};
    m_entryNodes.clear();
    m_entryLabels.clear();
    m_entryIndex = 0;
    m_assetPath = file;
    m_dirty = false;
    m_paletteGraphId = 0;
    m_lastStatusMessage = "Loaded " + file.filename().string();
    m_graph.View() = GraphEditor::ViewTransform{};
    m_graph.RequestFrame();
    m_dock.FocusPanel("graph");
    return true;
}

bool XGraphEditor::SaveFile() {
    if (m_assetPath.empty()) {
        m_lastStatusMessage = "This graph is not associated with a file.";
        return false;
    }
    std::string err;
    if (!XGraph::GraphSerializer::SaveToFile(m_model.RootGraph(), m_assetPath.string(), &err)) {
        m_lastStatusMessage = "Save failed: " + err;
        return false;
    }
    m_dirty = false;
    m_lastStatusMessage = "Saved " + m_assetPath.filename().string();
    return true;
}

void XGraphEditor::Draw(Slate::Context& ui, const Slate::Rect& area) {
    if (m_simulating) SimulateFrame(ui);
    constexpr f32 kToolbarH = 36.0f;
    DrawToolbar(ui, {area.x, area.y, area.w, kToolbarH});
    const Slate::Rect dockArea{area.x, area.y + kToolbarH, area.w,
                               std::max(0.0f, area.h - kToolbarH)};
    m_dock.Draw(ui, dockArea);
    DrawBottomPanelToggle(ui, dockArea);
}

void XGraphEditor::DrawFloating(Slate::Context& ui) {
    m_graph.DrawOverlays(ui);
}

void XGraphEditor::DrawToolbar(Slate::Context& ui, const Slate::Rect& area) {
    const auto& theme = ui.theme();
    ui.Panel(area, theme.surface2);
    ui.Panel({area.x, area.Bottom() - 1.0f, area.w, 1.0f}, theme.separator);
    f32 x = area.x + 8.0f;
    const f32 y = area.y + 4.0f;
    const f32 h = area.h - 8.0f;

    auto toolbarButton = [&](const char* key, Slate::Icon icon, std::string_view label,
                             bool active = false) {
        const u64 id = Slate::Context::ID(std::string("xgraph.toolbar.") + key);
        const f32 width = std::max(54.0f, 34.0f + ui.uiFont().Measure(label).x);
        const Slate::Rect button{x, y, width, h};
        const bool clicked =
            ui.IconTextButton(id, button, icon, label, theme.text, active);
        ui.Tooltip(id ^ 0x9E37ull, button, label);
        x += width + 4.0f;
        return clicked;
    };

    if (toolbarButton("save", Slate::Icon::Save, "Save")) SaveGraph();
    if (toolbarButton("compile", Slate::Icon::Check, "Compile")) Compile();

    x += 6.0f;
    ui.Panel({x - 4.0f, y + 3.0f, 1.0f, h - 6.0f}, theme.separator);
    x += 6.0f;

    if (toolbarButton("simulate", Slate::Icon::Play, "Simulate", m_simulating)) {
        StartSimulation(ui);
    }
    if (toolbarButton("stop", Slate::Icon::Stop, "Stop")) {
        if (m_simulating) StopSimulation();
        else m_lastStatusMessage = "Nothing is simulating.";
    }

    // Compiled event entry point (BeginPlay by default).
    if (!m_entryLabels.empty()) {
        x += 4.0f;
        const Slate::Rect labelRect{x, y, 38.0f, h};
        ui.LabelIn(labelRect, "Entry", theme.textDim);
        x += 38.0f;
        const f32 comboW = std::min(170.0f, std::max(90.0f, area.Right() - x - 420.0f));
        const Slate::Rect comboRect{x, y, comboW, h};
        const int picked = ui.Combo(Slate::Context::ID("xgraph.toolbar.entry"), comboRect,
                                    m_entryLabels, m_entryIndex);
        if (picked >= 0 && picked < static_cast<int>(m_entryLabels.size()) &&
            picked != m_entryIndex) {
            m_entryIndex = picked;
            m_lastStatusMessage = "Entry: " + m_entryLabels[static_cast<usize>(picked)];
        }
        ui.Tooltip(Slate::Context::ID("xgraph.toolbar.entry.tip"), comboRect,
                   "Event fired by Simulate");
        x += comboW + 4.0f;
    }

    // Right-aligned panel toggles.
    struct Toggle {
        const char* id;
        const char* label;
    };
    const std::array<Toggle, 5> toggles{{
        {"myblueprint", "My Blueprint"},
        {"palette", "Palette"},
        {"details", "Details"},
        {"compiler", "Compiler"},
        {"debug", "Debug"},
    }};
    f32 toggleWidth = 0.0f;
    for (const auto& toggle : toggles) {
        toggleWidth += std::max(50.0f, ui.uiFont().Measure(toggle.label).x + 20.0f) + 4.0f;
    }
    f32 toggleX = area.Right() - 8.0f - toggleWidth;
    for (const auto& toggle : toggles) {
        const f32 width = std::max(50.0f, ui.uiFont().Measure(toggle.label).x + 20.0f);
        const Slate::Rect button{toggleX, y, width, h};
        const bool visible = PanelVisible(toggle.id);
        const u64 id = Slate::Context::ID(std::string("xgraph.toolbar.panel.") + toggle.id);
        if (ui.Button(id, button, toggle.label)) SetPanelVisible(toggle.id, !visible);
        if (visible) ui.Panel({button.x + 6.0f, button.Bottom() - 2.0f, button.w - 12.0f, 2.0f},
                              theme.accent);
        ui.Tooltip(id ^ 0x51A7ull, button, visible ? "Hide this panel" : "Show this panel");
        toggleX += width + 4.0f;
    }

    std::string status = m_lastStatusMessage;
    if (status.empty()) {
        if (!m_hasCompiled) status = "Not compiled";
        else if (m_compileSucceeded) status = "Compiled";
        else status = "Compile failed";
    }
    if (m_hasCompiled) {
        status += "  |  " + std::to_string(m_program.nodeCount) + " nodes, " +
                  std::to_string(m_program.entryCount) + " entries, " +
                  FormatMilliseconds(m_program.compileMilliseconds);
    }
    const f32 statusWidth = std::max(0.0f, toggleX - x - 16.0f);
    if (statusWidth > 20.0f) {
        ui.LabelIn({x + 8.0f, y, statusWidth, h}, status, theme.textDim);
    }
}

void XGraphEditor::DrawGraph(Slate::Context& ui, const Slate::Rect& area) {
    constexpr f32 kBreadcrumbH = 26.0f;
    const auto& theme = ui.theme();
    const Slate::Rect bar{area.x, area.y, area.w, kBreadcrumbH};
    ui.Panel(bar, theme.surface2);
    ui.Panel({bar.x, bar.Bottom() - 1.0f, bar.w, 1.0f}, theme.separator);

    f32 x = bar.x + 8.0f;
    const std::vector<XGraph::Graph*> path = GraphPath(m_model.ActiveGraphId());
    for (usize i = 0; i < path.size(); ++i) {
        const std::string label =
            path[i]->Name().empty() ? std::string("Graph") : path[i]->Name();
        const f32 width = std::clamp(14.0f + ui.uiFont().Measure(label).x, 56.0f, 210.0f);
        const Slate::Rect button{x, bar.y + 2.0f, width, 21.0f};
        if (ui.Button(Slate::Context::ID("xgraph.breadcrumb." +
                                        std::to_string(path[i]->Id())),
                      button, label)) {
            NavigateToGraph(path[i]->Id());
        }
        x += width + 5.0f;
        if (i + 1 < path.size()) {
            ui.Label({x, bar.y + 3.0f}, ">", theme.textDim);
            x += 13.0f;
        }
    }

    {
        std::string state;
        Slate::Color color = theme.textDim;
        if (m_simulating) {
            state = "SIMULATING";
            color = theme.success;
        } else if (!m_hasCompiled) {
            state = "NEEDS COMPILE";
            color = theme.warning;
        } else if (m_compileSucceeded) {
            state = "COMPILED";
            color = theme.success;
        } else {
            const usize errors = m_compileDiagnostics.Count(XGraph::DiagnosticSeverity::Error) +
                                 m_compileDiagnostics.Count(XGraph::DiagnosticSeverity::Fatal);
            state = std::to_string(errors) + " ERROR" + (errors == 1 ? "" : "S");
            color = theme.error;
        }
        ui.LabelIn({std::max(x + 8.0f, bar.Right() - 150.0f), bar.y, 142.0f, kBreadcrumbH},
                   state, color, Slate::Align::Right);
    }

    m_graphCanvas = {area.x, area.y + kBreadcrumbH, area.w,
                     std::max(0.0f, area.h - kBreadcrumbH)};
    m_graph.Draw(ui, m_graphCanvas);
}

void XGraphEditor::DrawMyBlueprint(Slate::Context& ui, const Slate::Rect& area) {
    const auto& theme = ui.theme();
    ui.Panel(area, theme.panelBg);
    ui.LabelIn({area.x + 10.0f, area.y + 6.0f, area.w - 20.0f, 22.0f}, "MY BLUEPRINT",
               theme.textDim);

    const Slate::Rect view{area.x + 4.0f, area.y + 30.0f, area.w - 8.0f,
                           std::max(0.0f, area.h - 34.0f)};
    auto& root = m_model.RootGraph();

    constexpr f32 rowH = 22.0f;
    const f32 contentHeight =
        26.0f + static_cast<f32>(root.Variables().size()) * rowH + 18.0f + 26.0f +
        static_cast<f32>(root.Functions().size()) * rowH + 16.0f;
    m_blueprintScroll =
        ui.VerticalScroll(Slate::Context::ID("xgraph.myblueprint.scroll"), view,
                          contentHeight, m_blueprintScroll);
    ui.PushClip(view);

    f32 y = view.y - m_blueprintScroll;
    auto sectionHeader = [&](std::string_view title, const char* addKey,
                             const char* tooltip) {
        const Slate::Rect header{view.x + 6.0f, y, view.w - 12.0f, 20.0f};
        ui.Panel({header.x, header.y + header.h - 1.0f, header.w, 1.0f}, theme.separator);
        ui.LabelIn({header.x + 2.0f, header.y, header.w - 30.0f, header.h}, title,
                   theme.textDim);
        const Slate::Rect add{header.Right() - 20.0f, header.y + 1.0f, 18.0f, 18.0f};
        const u64 id = Slate::Context::ID(std::string("xgraph.myblueprint.add.") + addKey);
        const bool clicked = ui.IconButton(id, add, 0);
        if (!clicked) {
            // IconButton falls back to nothing when the icon atlas is absent;
            // draw a plain glyph so the control is still discoverable.
            ui.drawList().AddRectFilled({add.x + 8.0f, add.y + 4.0f, 2.0f, 10.0f},
                                        theme.textDim);
            ui.drawList().AddRectFilled({add.x + 4.0f, add.y + 8.0f, 10.0f, 2.0f},
                                        theme.textDim);
        }
        ui.Tooltip(id ^ 0x77ull, add, tooltip);
        y += 24.0f;
        return clicked;
    };

    if (sectionHeader("VARIABLES", "variable", "Add a variable")) AddVariable();
    if (root.Variables().empty()) {
        ui.LabelIn({view.x + 16.0f, y, view.w - 28.0f, rowH}, "No variables yet.",
                   theme.textDisabled);
        y += rowH;
    }
    for (const auto& variable : root.Variables()) {
        const Slate::Rect row{view.x + 6.0f, y, view.w - 12.0f, rowH};
        const std::string label = variable.name + "  :  " + variable.typeId;
        if (ui.Selectable(Slate::Context::ID("xgraph.myblueprint.var." +
                                             std::to_string(variable.id)),
                          row, label, m_selectedVariable == variable.id, Slate::Icon::Script)) {
            m_selectedVariable = variable.id;
            m_selectedFunction = 0;
            m_detailsScroll = 0.0f;
            m_controller.ClearSelection();
            m_dock.FocusPanel("details");
        }
        ui.Tooltip(Slate::Context::ID("xgraph.myblueprint.var.tip." +
                                      std::to_string(variable.id)),
                   row, variable.name + "\\nDefault: " + FormatValue(variable.defaultValue));
        y += rowH;
    }

    y += 10.0f;
    if (sectionHeader("FUNCTIONS", "function", "Add a function")) AddFunction();
    if (root.Functions().empty()) {
        ui.LabelIn({view.x + 16.0f, y, view.w - 28.0f, rowH}, "No functions yet.",
                   theme.textDisabled);
        y += rowH;
    }
    for (const auto& function : root.Functions()) {
        const Slate::Rect row{view.x + 6.0f, y, view.w - 12.0f, rowH};
        std::string label = function.name;
        if (function.isPure) label += "  (Pure)";
        const bool active = m_model.ActiveGraphId() == function.subgraphId;
        if (ui.Selectable(Slate::Context::ID("xgraph.myblueprint.fn." +
                                             std::to_string(function.id)),
                          row, label, active, Slate::Icon::Script)) {
            m_selectedFunction = function.id;
            m_selectedVariable = 0;
            m_detailsScroll = 0.0f;
            NavigateToGraph(function.subgraphId);
            m_dock.FocusPanel("details");
        }
        y += rowH;
    }

    ui.PopClip();
}

void XGraphEditor::DrawPalettePanel(Slate::Context& ui, const Slate::Rect& area) {
    const XGraph::GraphId activeId = m_model.ActiveGraphId();
    if (m_paletteGraphId != activeId || m_paletteActions.empty()) {
        m_paletteActions = m_model.Actions(nullptr);
        m_paletteGraphId = activeId;
    }
    m_palette.Draw(ui, area, m_paletteActions);
}

void XGraphEditor::DrawDetails(Slate::Context& ui, const Slate::Rect& area) {
    const auto& theme = ui.theme();
    ui.Panel(area, theme.panelBg);
    ui.LabelIn({area.x + 10.0f, area.y + 6.0f, area.w - 20.0f, 22.0f}, "DETAILS",
               theme.textDim);

    const Slate::Rect body{area.x + 8.0f, area.y + 30.0f, std::max(0.0f, area.w - 16.0f),
                           std::max(0.0f, area.h - 36.0f)};
    ui.PushClip(body);
    f32 y = body.y - m_detailsScroll;

    const auto selectedNodes = m_controller.Sel().Nodes();
    if (!selectedNodes.empty()) {
        DrawNodeDetails(ui, body, y);
    } else if (XGraph::GraphVariable* variable =
                   m_model.RootGraph().FindVariable(m_selectedVariable)) {
        DrawVariableDetails(ui, body, y);
        (void)variable;
    } else if (XGraph::GraphFunction* function =
                   m_model.RootGraph().FindFunction(m_selectedFunction)) {
        DrawFunctionDetails(ui, body, y);
        (void)function;
    } else if (m_model.ActiveGraph().Context() == XGraph::GraphContextKind::FunctionGraph) {
        XGraph::GraphFunction* owner = nullptr;
        for (const auto& candidate : m_model.RootGraph().Functions()) {
            if (candidate.subgraphId == m_model.ActiveGraphId()) {
                m_selectedFunction = candidate.id;
                owner = m_model.RootGraph().FindFunction(candidate.id);
                break;
            }
        }
        if (owner) {
            DrawFunctionDetails(ui, body, y);
        } else {
            ui.LabelIn({body.x + 4.0f, y, body.w - 8.0f, 20.0f},
                       "Function graph has no owning function.", theme.textDim);
            y += 22.0f;
        }
    } else {
        const auto& graph = m_model.ActiveGraph();
        ui.LabelIn({body.x + 4.0f, y, body.w - 8.0f, 20.0f}, "Blueprint", theme.text);
        y += 22.0f;
        ui.LabelIn({body.x + 4.0f, y, body.w - 8.0f, 18.0f}, graph.Name(), theme.textDim);
        y += 20.0f;
        ui.LabelIn({body.x + 4.0f, y, body.w - 8.0f, 18.0f},
                   std::string("Context: ") + XGraph::ToString(graph.Context()), theme.textDim);
        y += 20.0f;
        ui.LabelIn({body.x + 4.0f, y, body.w - 8.0f, 18.0f},
                   std::to_string(graph.Nodes().size()) + " nodes, " +
                       std::to_string(graph.Links().size()) + " links",
                   theme.textDim);
        y += 24.0f;
        ui.LabelIn({body.x + 4.0f, y, body.w - 8.0f, 16.0f},
                   std::to_string(m_model.RootGraph().Variables().size()) +
                       " variables, " +
                       std::to_string(m_model.RootGraph().Functions().size()) + " functions",
                   theme.textDim);
        y += 26.0f;
        ui.LabelIn({body.x + 4.0f, y, body.w - 8.0f, 40.0f},
                   "Select a node in the graph, a variable, or a function to edit its details.",
                   theme.textDisabled);
        y += 44.0f;
    }

    ui.PopClip();
    const f32 contentHeight = (y + m_detailsScroll) - body.y + 16.0f;
    m_detailsScroll =
        ui.VerticalScroll(Slate::Context::ID("xgraph.details.scroll"), body,
                          std::max(contentHeight, body.h), m_detailsScroll);
}

void XGraphEditor::DrawNodeDetails(Slate::Context& ui, const Slate::Rect& body, f32& y) {
    const auto& theme = ui.theme();
    const auto selected = m_controller.Sel().Nodes();
    const XGraph::NodeId nodeId = *selected.begin();
    XGraph::NodeInstance* node = m_model.ActiveGraph().FindNode(nodeId);
    if (!node) {
        ui.LabelIn({body.x + 4.0f, y, body.w - 8.0f, 20.0f}, "Node no longer exists.",
                   theme.textDim);
        y += 22.0f;
        return;
    }
    const auto* def = DefinitionOf(*node);

    // Title (editable) and type.
    const std::string nodeKey =
        std::to_string(m_model.ActiveGraphId()) + "." + std::to_string(node->nodeId);
    const std::string titleKey = "node.title." + nodeKey;
    std::string& title = m_textDrafts.try_emplace(titleKey, NodeLabel(*node)).first->second;
    const u64 titleId = Slate::Context::ID("xgraph.details.title." +
                                          std::to_string(node->nodeId));
    const auto titleEdit = ui.EditableText(titleId, {body.x + 2.0f, y, body.w - 6.0f, 22.0f},
                                           title);
    if (titleEdit.commit == Slate::TextCommit::OnEnter ||
        titleEdit.commit == Slate::TextCommit::OnFocusLost) {
        if (!title.empty() && title != node->displayTitle) {
            m_controller.Transact("Rename Node", [&] { node->displayTitle = title; });
        } else if (title.empty()) {
            title = NodeLabel(*node);
        }
    }
    y += 26.0f;

    // A comment box is just its text (what shows on the block); none of the node
    // metadata applies, so stop here — the title field above renames it.
    if (node->nodeTypeId == kCommentId) {
        ui.LabelIn({body.x + 2.0f, y, body.w - 6.0f, 15.0f},
                   "The title above is the comment's text.", theme.textDisabled);
        y += 17.0f;
        return;
    }

    if (const std::string* error = m_model.FindNodeError(m_model.ActiveGraphId(),
                                                         node->nodeId)) {
        ui.LabelIn({body.x + 2.0f, y, body.w - 6.0f, 34.0f}, *error, theme.error);
        y += 36.0f;
    }

    bool enabled = node->enabled;
    if (ui.Checkbox(Slate::Context::ID("xgraph.details.enabled." +
                                       std::to_string(node->nodeId)),
                    {body.x + 2.0f, y, body.w - 6.0f, 20.0f}, "Enabled", enabled)) {
        m_controller.Transact("Toggle Node Enabled", [&] { node->enabled = enabled; });
    }
    y += 26.0f;

    if (def && !def->properties.empty()) {
        ui.Panel({body.x + 2.0f, y, body.w - 4.0f, 1.0f}, theme.separator);
        y += 6.0f;
        ui.LabelIn({body.x + 4.0f, y, body.w - 8.0f, 18.0f}, "PROPERTIES", theme.textDim);
        y += 20.0f;

        for (const auto& property : def->properties) {
            const Slate::Rect row{body.x + 2.0f, y, body.w - 4.0f, 22.0f};
            const f32 labelW = std::max(60.0f, row.w * 0.42f);
            ui.LabelIn({row.x + 2.0f, row.y, labelW - 4.0f, row.h},
                       property.displayName, theme.textDim);
            const Slate::Rect field{row.x + labelW, row.y, row.Right() - row.x - labelW - 2.0f,
                                    row.h};

            SerialValue current = property.defaultValue;
            if (const SerialValue* value = node->GetProperty(property.id)) current = *value;

            if (property.typeId == "Bool") {
                bool value = current.AsBool(false);
                if (ui.Checkbox(Slate::Context::ID("xgraph.details.prop." +
                                                   std::to_string(node->nodeId) + "." +
                                                   property.id),
                                field, std::string_view{}, value)) {
                    m_controller.Transact("Set " + property.displayName, [&] {
                        node->SetProperty(property.id, SerialValue(value));
                    });
                }
            } else if (IsIntegerType(property.typeId)) {
                i32 value = static_cast<i32>(current.AsInt(property.defaultValue.AsInt()));
                Slate::SpinBoxOptions options;
                if (property.hasMin) options.min = property.minValue.AsFloat();
                if (property.hasMax) options.max = property.maxValue.AsFloat();
                const auto result = ui.SpinBoxInt(
                    Slate::Context::ID("xgraph.details.prop." + std::to_string(node->nodeId) +
                                       "." + property.id),
                    field, value, options);
                if (result.changed) {
                    node->SetProperty(property.id, SerialValue(value));
                    MarkDirty();
                    InvalidateCompile();
                }
            } else if (IsNumericType(property.typeId) || property.typeId == "Int") {
                f32 value = static_cast<f32>(
                    current.IsNumber() ? current.AsFloat() : property.defaultValue.AsFloat());
                Slate::SpinBoxOptions options;
                if (property.hasMin) options.min = property.minValue.AsFloat();
                if (property.hasMax) options.max = property.maxValue.AsFloat();
                if (!property.unitLabel.empty()) options.suffix = property.unitLabel;
                const auto result = ui.SpinBox(
                    Slate::Context::ID("xgraph.details.prop." + std::to_string(node->nodeId) +
                                       "." + property.id),
                    field, value, options);
                if (result.changed) {
                    node->SetProperty(property.id, SerialValue(value));
                    MarkDirty();
                    InvalidateCompile();
                }
            } else if (!property.enumOptions.empty()) {
                int currentIndex = 0;
                const std::string text = current.AsString();
                for (usize i = 0; i < property.enumOptions.size(); ++i) {
                    if (property.enumOptions[i] == text) {
                        currentIndex = static_cast<int>(i);
                        break;
                    }
                }
                const int picked = ui.Combo(
                    Slate::Context::ID("xgraph.details.prop." + std::to_string(node->nodeId) +
                                       "." + property.id),
                    field, property.enumOptions, currentIndex);
                if (picked != currentIndex && picked >= 0 &&
                    picked < static_cast<int>(property.enumOptions.size())) {
                    m_controller.Transact("Set " + property.displayName, [&] {
                        node->SetProperty(property.id,
                                          SerialValue(property.enumOptions[static_cast<usize>(
                                              picked)]));
                    });
                }
            } else {
                const std::string key = "node." + nodeKey + "." + property.id;
                std::string& draft = m_textDrafts.try_emplace(key, current.AsString())
                                         .first->second;
                const u64 id = Slate::Context::ID("xgraph.details.prop." +
                                                  std::to_string(node->nodeId) + "." +
                                                  property.id);
                const auto edit = ui.EditableText(id, field, draft);
                if (edit.commit == Slate::TextCommit::OnEnter ||
                    edit.commit == Slate::TextCommit::OnFocusLost) {
                    if (draft != current.AsString()) {
                        m_controller.Transact("Set " + property.displayName, [&] {
                            node->SetProperty(property.id, SerialValue(draft));
                        });
                    }
                }
            }
            y += 24.0f;
        }
    }

    if (def && (def->supportsDynamicOutputPins || def->supportsDynamicInputPins)) {
        y += 4.0f;
        const XGraph::PinDirection dir = def->supportsDynamicOutputPins
                                             ? XGraph::PinDirection::Output
                                             : XGraph::PinDirection::Input;
        if (ui.Button(Slate::Context::ID("xgraph.details.addpin"),
                      {body.x + 2.0f, y, body.w - 6.0f, 22.0f}, "+ Add Dynamic Pin")) {
            m_controller.Transact("Add Dynamic Pin", [&] {
                m_model.ActiveGraph().AddDynamicPin(XGraph::NodeRegistry::Default(),
                                                    node->nodeId, dir);
            });
        }
        y += 26.0f;
    }

    // Pin summary.
    auto drawPins = [&](std::string_view heading, const std::vector<XGraph::PinInstance>& pins) {
        if (pins.empty()) return;
        ui.Panel({body.x + 2.0f, y, body.w - 4.0f, 1.0f}, theme.separator);
        y += 6.0f;
        ui.LabelIn({body.x + 4.0f, y, body.w - 8.0f, 18.0f}, heading, theme.textDim);
        y += 19.0f;
        for (const auto& pin : pins) {
            const Slate::Rect row{body.x + 8.0f, y, body.w - 14.0f, 17.0f};
            ui.LabelIn(row, pin.displayName, pin.isExec ? theme.warning : theme.textDim);
            ui.LabelIn(row, pin.EffectiveTypeId(), theme.textDisabled, Slate::Align::Right);
            y += 17.0f;
        }
        y += 4.0f;
    };
    drawPins("INPUTS", node->inputs);
    drawPins("OUTPUTS", node->outputs);

    // Footer: the technical details, kept small and muted at the very bottom so the
    // top of the panel stays clean and readable.
    if (def) {
        y += 10.0f;
        ui.Panel({body.x + 2.0f, y, body.w - 4.0f, 1.0f}, theme.separator);
        y += 7.0f;
        ui.LabelIn({body.x + 2.0f, y, body.w - 6.0f, 15.0f}, node->nodeTypeId, theme.textDisabled);
        y += 16.0f;
        if (!def->description.empty()) {
            ui.LabelIn({body.x + 2.0f, y, body.w - 6.0f, 15.0f}, def->description,
                       theme.textDisabled);
            y += 16.0f;
        }
        const bool bound =
            XGraph::NodeRegistry::Default().FindRuntimeBinding(node->nodeTypeId) != nullptr;
        ui.LabelIn({body.x + 2.0f, y, body.w - 6.0f, 15.0f},
                   std::string("Availability: ") + XGraph::ToString(def->availability),
                   def->availability == XGraph::ImplementationStatus::ApiPending ? theme.warning
                                                                                 : theme.textDisabled);
        y += 16.0f;
        ui.LabelIn({body.x + 2.0f, y, body.w - 6.0f, 15.0f},
                   bound ? "Runtime handler: bound" : "Runtime handler: none",
                   bound ? theme.success : theme.warning);
        y += 17.0f;
    }
}

void XGraphEditor::DrawVariableDetails(Slate::Context& ui, const Slate::Rect& body, f32& y) {
    const auto& theme = ui.theme();
    XGraph::GraphVariable* variable = m_model.RootGraph().FindVariable(m_selectedVariable);
    if (!variable) {
        m_selectedVariable = 0;
        return;
    }

    ui.LabelIn({body.x + 4.0f, y, body.w - 8.0f, 20.0f}, "VARIABLE", theme.textDim);
    y += 22.0f;

    ui.LabelIn({body.x + 4.0f, y, 62.0f, 18.0f}, "Name", theme.textDim);
    const std::string nameKey = "var.name." + std::to_string(variable->id);
    std::string& name = m_textDrafts.try_emplace(nameKey, variable->name).first->second;
    const u64 nameId = Slate::Context::ID("xgraph.details.varname." +
                                          std::to_string(variable->id));
    const auto nameEdit =
        ui.EditableText(nameId, {body.x + 68.0f, y, body.w - 72.0f, 21.0f}, name);
    if (nameEdit.commit == Slate::TextCommit::OnEnter ||
        nameEdit.commit == Slate::TextCommit::OnFocusLost) {
        const bool duplicate =
            name != variable->name && m_model.RootGraph().FindVariableByName(name) != nullptr;
        if (!name.empty() && !duplicate && name != variable->name) {
            m_controller.Transact("Rename Variable", [&] { variable->name = name; });
        } else if (name.empty() || duplicate) {
            name = variable->name;
            m_lastStatusMessage = duplicate ? "A variable with that name already exists."
                                            : "Variable names cannot be empty.";
        }
    }
    y += 26.0f;

    ui.LabelIn({body.x + 4.0f, y, 62.0f, 18.0f}, "Type", theme.textDim);
    const std::vector<std::string> types{"Float",  "Double",  "Int32",  "Int64",
                                         "Bool",   "String",  "Name",   "Text",
                                         "Vector2", "Vector3", "Vector4", "Rotator",
                                         "Transform", "LinearColor"};
    int currentType = 0;
    for (usize i = 0; i < types.size(); ++i) {
        if (types[i] == variable->typeId) {
            currentType = static_cast<int>(i);
            break;
        }
    }
    const int pickedType = ui.Combo(Slate::Context::ID("xgraph.details.vartype." +
                                                       std::to_string(variable->id)),
                                    {body.x + 68.0f, y, body.w - 72.0f, 21.0f}, types,
                                    currentType);
    if (pickedType != currentType && pickedType >= 0 &&
        pickedType < static_cast<int>(types.size())) {
        m_controller.Transact("Change Variable Type", [&] {
            variable->typeId = types[static_cast<usize>(pickedType)];
            variable->defaultValue = DefaultValueForType(variable->typeId);
        });
    }
    y += 26.0f;

    ui.LabelIn({body.x + 4.0f, y, 62.0f, 18.0f}, "Default", theme.textDim);
    const Slate::Rect valueRect{body.x + 68.0f, y, body.w - 72.0f, 21.0f};
    if (variable->typeId == "Bool") {
        bool value = variable->defaultValue.AsBool();
        if (ui.Checkbox(Slate::Context::ID("xgraph.details.vardefault." +
                                           std::to_string(variable->id)),
                        valueRect, std::string_view{}, value)) {
            m_controller.Transact("Set Variable Default", [&] {
                variable->defaultValue = SerialValue(value);
            });
        }
    } else if (IsIntegerType(variable->typeId)) {
        i32 value = static_cast<i32>(variable->defaultValue.AsInt());
        const auto result =
            ui.SpinBoxInt(Slate::Context::ID("xgraph.details.vardefault." +
                                             std::to_string(variable->id)),
                          valueRect, value);
        if (result.changed) {
            variable->defaultValue = SerialValue(value);
            MarkDirty();
            InvalidateCompile();
        }
    } else if (IsNumericType(variable->typeId)) {
        f32 value = static_cast<f32>(variable->defaultValue.AsFloat());
        const auto result =
            ui.SpinBox(Slate::Context::ID("xgraph.details.vardefault." +
                                          std::to_string(variable->id)),
                       valueRect, value);
        if (result.changed) {
            variable->defaultValue = SerialValue(value);
            MarkDirty();
            InvalidateCompile();
        }
    } else {
        const std::string key = "var.default." + std::to_string(variable->id);
        std::string& draft =
            m_textDrafts.try_emplace(key, variable->defaultValue.AsString()).first->second;
        const u64 id = Slate::Context::ID("xgraph.details.vardefault." +
                                          std::to_string(variable->id));
        const auto edit = ui.EditableText(id, valueRect, draft);
        if (edit.commit == Slate::TextCommit::OnEnter ||
            edit.commit == Slate::TextCommit::OnFocusLost) {
            if (draft != variable->defaultValue.AsString()) {
                m_controller.Transact("Set Variable Default", [&] {
                    variable->defaultValue = SerialValue(draft);
                });
            }
        }
    }
    y += 27.0f;

    bool isPublic = variable->isPublic;
    if (ui.Checkbox(Slate::Context::ID("xgraph.details.varpublic." +
                                       std::to_string(variable->id)),
                    {body.x + 4.0f, y, body.w - 8.0f, 20.0f}, "Public", isPublic)) {
        m_controller.Transact("Toggle Variable Public", [&] { variable->isPublic = isPublic; });
    }
    y += 22.0f;
    bool readOnly = variable->isReadOnly;
    if (ui.Checkbox(Slate::Context::ID("xgraph.details.varreadonly." +
                                       std::to_string(variable->id)),
                    {body.x + 4.0f, y, body.w - 8.0f, 20.0f}, "Read Only", readOnly)) {
        m_controller.Transact("Toggle Variable Read Only",
                              [&] { variable->isReadOnly = readOnly; });
    }
    y += 22.0f;
    bool replicated = variable->isReplicated;
    if (ui.Checkbox(Slate::Context::ID("xgraph.details.varreplicated." +
                                       std::to_string(variable->id)),
                    {body.x + 4.0f, y, body.w - 8.0f, 20.0f}, "Replicated", replicated)) {
        m_controller.Transact("Toggle Variable Replicated",
                              [&] { variable->isReplicated = replicated; });
    }
    y += 28.0f;

    if (ui.Button(Slate::Context::ID("xgraph.details.vardelete." +
                                     std::to_string(variable->id)),
                  {body.x + 4.0f, y, body.w - 8.0f, 22.0f}, "Delete Variable")) {
        const XGraph::VariableId id = variable->id;
        m_controller.Transact("Delete Variable",
                              [&] { m_model.RootGraph().RemoveVariable(id); });
        m_selectedVariable = 0;
        m_lastStatusMessage = "Variable deleted.";
        return;
    }
    y += 26.0f;
}

void XGraphEditor::DrawFunctionDetails(Slate::Context& ui, const Slate::Rect& body, f32& y) {
    const auto& theme = ui.theme();
    XGraph::GraphFunction* function = m_model.RootGraph().FindFunction(m_selectedFunction);
    if (!function) {
        ui.LabelIn({body.x + 4.0f, y, body.w - 8.0f, 20.0f}, "FUNCTION", theme.textDim);
        y += 22.0f;
        ui.LabelIn({body.x + 4.0f, y, body.w - 8.0f, 18.0f}, "No function selected.",
                   theme.textDisabled);
        y += 20.0f;
        return;
    }

    ui.LabelIn({body.x + 4.0f, y, body.w - 8.0f, 20.0f}, "FUNCTION", theme.textDim);
    y += 22.0f;
    ui.LabelIn({body.x + 4.0f, y, body.w - 8.0f, 22.0f}, function->name, theme.text);
    y += 24.0f;
    ui.LabelIn({body.x + 4.0f, y, body.w - 8.0f, 18.0f},
               std::string("Category: ") + function->category, theme.textDim);
    y += 19.0f;

    bool pure = function->isPure;
    if (ui.Checkbox(Slate::Context::ID("xgraph.details.fnpure." +
                                       std::to_string(function->id)),
                    {body.x + 4.0f, y, body.w - 8.0f, 20.0f}, "Pure", pure)) {
        m_controller.Transact("Toggle Function Pure", [&] { function->isPure = pure; });
    }
    y += 24.0f;

    if (ui.Button(Slate::Context::ID("xgraph.details.fnopen." +
                                     std::to_string(function->id)),
                  {body.x + 4.0f, y, body.w - 8.0f, 22.0f}, "Open Function Graph")) {
        NavigateToGraph(function->subgraphId);
    }
    y += 28.0f;

    auto drawParams = [&](std::string_view heading,
                          const std::vector<XGraph::GraphParam>& params) {
        ui.Panel({body.x + 2.0f, y, body.w - 4.0f, 1.0f}, theme.separator);
        y += 6.0f;
        ui.LabelIn({body.x + 4.0f, y, body.w - 8.0f, 18.0f}, heading, theme.textDim);
        y += 19.0f;
        if (params.empty()) {
            ui.LabelIn({body.x + 8.0f, y, body.w - 14.0f, 16.0f}, "None", theme.textDisabled);
            y += 17.0f;
        }
        for (const auto& param : params) {
            const Slate::Rect row{body.x + 8.0f, y, body.w - 14.0f, 17.0f};
            ui.LabelIn(row, param.name, theme.textDim);
            ui.LabelIn(row, param.typeId, theme.textDisabled, Slate::Align::Right);
            y += 17.0f;
        }
        y += 4.0f;
    };
    drawParams("INPUTS", function->inputs);
    drawParams("OUTPUTS", function->outputs);

    if (const XGraph::Graph* graph = m_model.RootGraph().FindSubgraph(function->subgraphId)) {
        bool hasEntry = false;
        bool hasReturn = false;
        for (const auto& node : graph->Nodes()) {
            if (!node) continue;
            if (node->nodeTypeId == "xg.functions_macros_and_signals.function_entry")
                hasEntry = true;
            if (node->nodeTypeId == "xg.functions_macros_and_signals.function_return")
                hasReturn = true;
        }
        ui.LabelIn({body.x + 4.0f, y, body.w - 8.0f, 18.0f},
                   std::to_string(graph->Nodes().size()) + " nodes | entry " +
                       (hasEntry ? "present" : "missing") + " | return " +
                       (hasReturn ? "present" : "missing"),
                   hasEntry ? theme.textDim : theme.warning);
        y += 20.0f;
    }
}

void XGraphEditor::DrawCompilerResults(Slate::Context& ui, const Slate::Rect& area) {
    const auto& theme = ui.theme();
    ui.Panel(area, theme.windowBg);

    const usize errors = m_compileDiagnostics.Count(XGraph::DiagnosticSeverity::Error) +
                         m_compileDiagnostics.Count(XGraph::DiagnosticSeverity::Fatal);
    const usize warnings = m_compileDiagnostics.Count(XGraph::DiagnosticSeverity::Warning);

    std::string summary;
    if (!m_hasCompiled) summary = "Not compiled";
    else if (m_compileSucceeded)
        summary = "Succeeded in " + FormatMilliseconds(m_program.compileMilliseconds);
    else summary = "Failed";
    summary += "  |  " + std::to_string(errors) + " error" + (errors == 1 ? "" : "s") +
               ", " + std::to_string(warnings) + " warning" + (warnings == 1 ? "" : "s");

    ui.LabelIn({area.x + 8.0f, area.y + 4.0f, area.w - 90.0f, 18.0f}, summary,
               errors > 0 ? theme.error : theme.textDim);
    if (ui.Button(Slate::Context::ID("xgraph.compiler.clear"),
                  {area.Right() - 66.0f, area.y + 3.0f, 58.0f, 18.0f}, "Clear")) {
        m_compileDiagnostics.Clear();
        m_model.ClearNodeErrors();
        m_lastStatusMessage = "Compiler results cleared.";
    }
    ui.Panel({area.x, area.y + 24.0f, area.w, 1.0f}, theme.separator);

    const Slate::Rect body{area.x + 2.0f, area.y + 26.0f, area.w - 10.0f,
                           std::max(0.0f, area.h - 28.0f)};
    const auto& items = m_compileDiagnostics.Items();
    constexpr f32 rowH = 42.0f;
    const f32 contentHeight = std::max(body.h, static_cast<f32>(items.size()) * rowH + 8.0f);
    m_compilerScroll = ui.VerticalScroll(Slate::Context::ID("xgraph.compiler.scroll"), body,
                                         contentHeight, m_compilerScroll);

    ui.PushClip(body);
    f32 y = body.y - m_compilerScroll;
    if (items.empty()) {
        ui.LabelIn({body.x + 8.0f, y + 6.0f, body.w - 16.0f, 20.0f},
                   m_hasCompiled ? "No problems found." : "Press Compile to build the graph.",
                   theme.textDisabled);
    } else {
        for (const auto& diagnostic : items) {
            const Slate::Rect row{body.x + 2.0f, y, body.w - 4.0f, rowH - 2.0f};
            if (row.Bottom() > body.y && row.y < body.Bottom()) {
                const u64 id = Slate::Context::ID(
                    "xgraph.compiler.diag." + std::to_string(&diagnostic - items.data()));
                const bool clicked = ui.Selectable(id, row, std::string_view{}, false);
                Slate::Color color = theme.textDim;
                if (diagnostic.severity == XGraph::DiagnosticSeverity::Error ||
                    diagnostic.severity == XGraph::DiagnosticSeverity::Fatal)
                    color = theme.error;
                else if (diagnostic.severity == XGraph::DiagnosticSeverity::Warning)
                    color = theme.warning;
                ui.PushClip(row);
                ui.LabelIn({row.x + 8.0f, row.y + 3.0f, row.w - 16.0f, 18.0f},
                           std::string(XGraph::ToString(diagnostic.severity)) + "  " +
                               diagnostic.message,
                           color);
                std::string detail = diagnostic.code;
                if (!diagnostic.suggestion.empty()) detail += "  |  " + diagnostic.suggestion;
                if (diagnostic.graphId != XGraph::kInvalidGraphId)
                    detail += "  [graph " + std::to_string(diagnostic.graphId) + "]";
                if (diagnostic.nodeId != XGraph::kInvalidNodeId)
                    detail += " [node " + std::to_string(diagnostic.nodeId) + "]";
                ui.LabelIn({row.x + 8.0f, row.y + 21.0f, row.w - 16.0f, 16.0f}, detail,
                           theme.textDisabled);
                ui.PopClip();
                if (clicked) {
                    if (diagnostic.graphId != XGraph::kInvalidGraphId &&
                        FindGraph(diagnostic.graphId)) {
                        NavigateToGraph(diagnostic.graphId);
                    }
                    if (diagnostic.nodeId != XGraph::kInvalidNodeId) {
                        SelectGraph(diagnostic.nodeId);
                    }
                }
            }
            y += rowH;
        }
    }
    ui.PopClip();
}

void XGraphEditor::DrawDebugLog(Slate::Context& ui, const Slate::Rect& area) {
    const auto& theme = ui.theme();
    ui.Panel(area, theme.windowBg);

    std::string header = m_simulating ? "SIMULATING" : "OUTPUT LOG";
    header += "  |  steps " + std::to_string(m_runtimeState.executionSteps);
    if (!m_runtimeState.pendingTimers.empty())
        header += "  |  timers " + std::to_string(m_runtimeState.pendingTimers.size());
    if (!m_runtimeState.variables.empty())
        header += "  |  variables " + std::to_string(m_runtimeState.variables.size());
    ui.LabelIn({area.x + 8.0f, area.y + 4.0f, area.w - 80.0f, 18.0f}, header,
               m_simulating ? theme.success : theme.textDim);
    if (ui.Button(Slate::Context::ID("xgraph.debug.clear"),
                  {area.Right() - 66.0f, area.y + 3.0f, 58.0f, 18.0f}, "Clear")) {
        m_runtimeState.printLog.clear();
        m_runtimeDiagnostics.Clear();
        m_debugScroll = 0.0f;
    }
    ui.Panel({area.x, area.y + 24.0f, area.w, 1.0f}, theme.separator);

    struct Line {
        std::string text;
        Slate::Color color;
    };
    std::vector<Line> lines;
    for (const auto& item : m_runtimeDiagnostics.Items()) {
        Slate::Color color = item.severity == XGraph::DiagnosticSeverity::Warning
                                 ? theme.warning
                                 : theme.error;
        lines.push_back({std::string(XGraph::ToString(item.severity)) + "  " + item.message,
                         color});
    }
    for (const std::string& line : m_runtimeState.printLog) {
        lines.push_back({line, theme.text});
    }
    if (lines.empty()) {
        lines.push_back(
            {m_hasCompiled ? "Press Simulate to run the compiled event graph."
                           : "Compile the graph, then press Simulate.",
             theme.textDisabled});
    }

    const Slate::Rect body{area.x + 4.0f, area.y + 26.0f, area.w - 14.0f,
                           std::max(0.0f, area.h - 30.0f)};
    constexpr f32 lineH = 18.0f;
    const f32 contentHeight = std::max(body.h, static_cast<f32>(lines.size()) * lineH + 6.0f);
    m_debugScroll = ui.VerticalScroll(Slate::Context::ID("xgraph.debug.scroll"), body,
                                      contentHeight, m_debugScroll);
    ui.PushClip(body);
    f32 y = body.y - m_debugScroll;
    for (const auto& line : lines) {
        if (y + lineH > body.y && y < body.Bottom()) {
            ui.LabelInMono({body.x + 4.0f, y, body.w - 8.0f, lineH}, line.text, line.color);
        }
        y += lineH;
    }
    ui.PopClip();
}

void XGraphEditor::DrawBottomPanelToggle(Slate::Context& ui, const Slate::Rect& area) {
    const bool visible = PanelVisible("compiler") || PanelVisible("debug");
    Slate::Rect bottom = m_dock.PanelRect("compiler");
    if (bottom.h <= 0.0f) bottom = m_dock.PanelRect("debug");
    constexpr f32 handleW = 66.0f;
    constexpr f32 handleH = 14.0f;
    const f32 centerX = area.x + area.w * 0.5f;
    const f32 edgeY = visible && bottom.h > 0.0f ? bottom.y : area.Bottom();
    const Slate::Rect handle{centerX - handleW * 0.5f, edgeY - handleH * 0.5f, handleW,
                             handleH};
    const auto& theme = ui.theme();
    const bool hovered = handle.Contains(ui.mouse()) && !ui.inputBlocked() && !ui.AnyMenuOpen();
    ui.PanelRoundedBordered(handle, hovered ? theme.surface3 : theme.surface2,
                            hovered ? theme.accent : theme.outline, 7.0f, 1.0f);
    const f32 cx = handle.x + handle.w * 0.5f;
    const f32 cy = handle.y + handle.h * 0.5f;
    const f32 direction = visible ? 1.0f : -1.0f;
    const Slate::Color color = hovered ? theme.text : theme.textDim;
    for (f32 offset : {-3.0f, 3.0f}) {
        ui.drawList().AddLine({cx - 5.0f, cy + offset - 2.0f * direction},
                              {cx, cy + offset + 2.0f * direction}, color, 1.5f);
        ui.drawList().AddLine({cx, cy + offset + 2.0f * direction},
                              {cx + 5.0f, cy + offset - 2.0f * direction}, color, 1.5f);
    }
    if (hovered && ui.mousePressed(0)) ToggleBottomPanels();
    ui.Tooltip(Slate::Context::ID("xgraph.bottom.toggle"), handle,
               visible ? "Hide Compiler Results and Debug Log"
                       : "Show Compiler Results and Debug Log");
}

void XGraphEditor::SaveGraph() {
    if (SaveFile()) {
        m_lastStatusMessage = "Saved " + m_assetPath.filename().string();
    }
}

void XGraphEditor::Compile() {
    m_compileDiagnostics.Clear();
    m_program = {};
    XGraph::GraphCompiler::Options options;
    m_compileSucceeded = XGraph::GraphCompiler::Compile(
        m_model.RootGraph(), XGraph::NodeRegistry::Default(), m_compileDiagnostics,
        &m_program, options);
    m_hasCompiled = true;
    BuildNodeErrors();
    RefreshEntryList();

    const usize errors = m_compileDiagnostics.Count(XGraph::DiagnosticSeverity::Error) +
                         m_compileDiagnostics.Count(XGraph::DiagnosticSeverity::Fatal);
    const usize warnings = m_compileDiagnostics.Count(XGraph::DiagnosticSeverity::Warning);
    m_lastStatusMessage =
        (m_compileSucceeded ? "Compile succeeded" : "Compile failed") + std::string(": ") +
        std::to_string(errors) + " error" + (errors == 1 ? "" : "s") + ", " +
        std::to_string(warnings) + " warning" + (warnings == 1 ? "" : "s");

    if (!m_compileSucceeded) {
        SetPanelVisible("compiler", true);
        m_dock.FocusPanel("compiler");
    }
}

void XGraphEditor::BuildNodeErrors() {
    XGraphGraphModel::NodeErrorMap errors;
    for (const auto& diagnostic : m_compileDiagnostics.Items()) {
        if (diagnostic.severity != XGraph::DiagnosticSeverity::Error &&
            diagnostic.severity != XGraph::DiagnosticSeverity::Fatal)
            continue;
        if (diagnostic.graphId == XGraph::kInvalidGraphId ||
            diagnostic.nodeId == XGraph::kInvalidNodeId)
            continue;
        auto& message = errors[{diagnostic.graphId, diagnostic.nodeId}];
        if (message.empty()) {
            message = diagnostic.message;
            if (!diagnostic.suggestion.empty()) message += "\n" + diagnostic.suggestion;
        }
    }
    m_model.SetNodeErrors(std::move(errors));
}

void XGraphEditor::RefreshEntryList() {
    const std::string previous =
        m_entryIndex >= 0 && m_entryIndex < static_cast<int>(m_entryLabels.size())
            ? m_entryLabels[static_cast<usize>(m_entryIndex)]
            : std::string();
    m_entryNodes.clear();
    m_entryLabels.clear();
    m_entryIndex = 0;

    const XGraph::CompiledGraph* graph = m_program.FindGraph(m_model.RootGraph().Id());
    if (!graph) return;

    int beginPlayIndex = -1;
    int previousIndex = -1;
    std::unordered_map<std::string, int> labelCounts;
    for (XGraph::NodeId id : graph->entries) {
        const XGraph::NodeInstance* node = m_model.RootGraph().FindNode(id);
        if (!node) continue;
        const auto* def = DefinitionOf(*node);
        if (!def || def->kind != XGraph::NodeKind::Event) continue;
        std::string label = NodeLabel(*node);
        const int duplicate = labelCounts[label]++;
        if (duplicate > 0) label += " #" + std::to_string(duplicate + 1);
        if (node->nodeTypeId == kBeginPlayId && beginPlayIndex < 0)
            beginPlayIndex = static_cast<int>(m_entryNodes.size());
        if (!previous.empty() && label == previous) previousIndex = static_cast<int>(m_entryNodes.size());
        m_entryNodes.push_back(id);
        m_entryLabels.push_back(std::move(label));
    }
    if (previousIndex >= 0) m_entryIndex = previousIndex;
    else if (beginPlayIndex >= 0) m_entryIndex = beginPlayIndex;
    m_entryIndex = std::clamp(m_entryIndex, 0, std::max(0, static_cast<int>(m_entryNodes.size()) - 1));
}

void XGraphEditor::StartSimulation(Slate::Context& ui) {
    if (!m_hasCompiled || !m_compileSucceeded) {
        m_lastStatusMessage = "Compile successfully before simulating.";
        SetPanelVisible("compiler", true);
        m_dock.FocusPanel("compiler");
        return;
    }
    if (m_entryNodes.empty()) {
        m_lastStatusMessage = "The compiled graph has no event entry points.";
        return;
    }

    if (m_simulating) StopSimulation();
    m_runtimeState = XGraph::GraphRuntimeState{};
    m_runtimeDiagnostics.Clear();
    m_runtimeContext = std::make_unique<XGraph::ExecutionContext>(
        m_model.RootGraph(), m_runtimeState, nullptr, &m_runtimeDiagnostics);
    m_simulating = true;
    m_lastSimulationTime = ui.time();

    const XGraph::NodeId entry =
        m_entryNodes[static_cast<usize>(std::clamp(m_entryIndex, 0,
                                                   static_cast<int>(m_entryNodes.size()) - 1))];
    const XGraph::NodeInstance* node = m_model.RootGraph().FindNode(entry);
    const bool isBeginPlay = node && node->nodeTypeId == kBeginPlayId;
    FireEntry(entry);
    if (!isBeginPlay) RunBeginPlayEntries();
    m_lastStatusMessage = "Simulating " + m_entryLabels[static_cast<usize>(m_entryIndex)];
    SetPanelVisible("debug", true);
    m_dock.FocusPanel("debug");
}

void XGraphEditor::StopSimulation() {
    if (!m_simulating && !m_runtimeContext) return;
    if (m_simulating && m_runtimeContext) {
        for (XGraph::NodeId entry : m_entryNodes) {
            const XGraph::NodeInstance* node = m_model.RootGraph().FindNode(entry);
            if (node && node->nodeTypeId == kEndPlayId) FireEntry(entry);
        }
    }
    m_simulating = false;
    m_runtimeContext.reset();
    m_lastStatusMessage = "Simulation stopped.";
}

void XGraphEditor::FireEntry(XGraph::NodeId entry) {
    if (!m_runtimeContext) return;
    const XGraph::NodeInstance* node = m_model.RootGraph().FindNode(entry);
    if (!node) return;
    bool routed = false;
    for (const auto& pin : node->outputs) {
        if (!pin.isExec) continue;
        routed = true;
        m_runtimeContext->ExecuteFromNode(entry, pin.name);
    }
    if (!routed) m_runtimeContext->ExecuteFromNode(entry);
}

void XGraphEditor::RunBeginPlayEntries() {
    for (XGraph::NodeId entry : m_entryNodes) {
        const XGraph::NodeInstance* node = m_model.RootGraph().FindNode(entry);
        if (node && node->nodeTypeId == kBeginPlayId) FireEntry(entry);
    }
}

void XGraphEditor::SimulateFrame(Slate::Context& ui) {
    if (!m_runtimeContext) {
        m_simulating = false;
        return;
    }
    const f64 now = ui.time();
    const f64 dt = std::clamp(now - m_lastSimulationTime, 0.0, 0.1);
    m_lastSimulationTime = now;

    // Impure outputs are per frame; pure nodes recompute as the chain asks.
    m_runtimeState.lastOutputs.clear();
    for (XGraph::NodeId entry : m_entryNodes) {
        const XGraph::NodeInstance* node = m_model.RootGraph().FindNode(entry);
        if (!node) continue;
        if (node->nodeTypeId == kTickId || node->nodeTypeId == kFixedTickId) FireEntry(entry);
    }
    m_runtimeContext->TickLatent(dt);

    if (m_runtimeState.printLog.size() > 500) {
        m_runtimeState.printLog.erase(m_runtimeState.printLog.begin(),
                                      m_runtimeState.printLog.begin() + 100);
    }
    if (m_runtimeState.aborted) {
        m_lastStatusMessage = "Simulation aborted: execution step limit reached.";
        StopSimulation();
    }
}

void XGraphEditor::MarkDirty() {
    m_dirty = true;
}

void XGraphEditor::InvalidateCompile() {
    if (!m_hasCompiled && !m_simulating) {
        m_model.ClearNodeErrors();
        return;
    }
    if (m_simulating) StopSimulation();
    m_hasCompiled = false;
    m_compileSucceeded = false;
    m_program = {};
    m_entryNodes.clear();
    m_entryLabels.clear();
    m_entryIndex = 0;
    m_model.ClearNodeErrors();
    m_lastStatusMessage = "Graph changed. Compile to update.";
}

void XGraphEditor::NavigateToGraph(XGraph::GraphId id) {
    if (m_model.ActiveGraphId() == id) return;
    XGraph::Graph* target = FindGraph(id);
    if (!target) return;

    m_views[m_model.ActiveGraphId()] = m_graph.View();
    m_model.SetActiveGraphId(id);
    m_controller.Sel().Clear();
    m_controller.ClearSelection();
    m_selectedFunction = 0;
    m_selectedVariable = 0;
    m_detailsScroll = 0.0f;
    const auto it = m_views.find(id);
    m_graph.View() = it != m_views.end() ? it->second : GraphEditor::ViewTransform{};
    m_graph.RequestFrame();
    m_paletteGraphId = 0;  // rebuild the palette for the new context
}

void XGraphEditor::SelectGraph(XGraph::NodeId node) {
    if (!m_model.ActiveGraph().FindNode(node)) return;
    m_selectedVariable = 0;
    m_selectedFunction = 0;
    m_detailsScroll = 0.0f;
    m_controller.SelectOnly(node);
    m_graph.RequestFrame(true);
    m_dock.FocusPanel("graph");
}

XGraph::Graph* XGraphEditor::FindGraph(XGraph::GraphId id) noexcept {
    return m_model.FindGraph(id);
}

std::vector<XGraph::Graph*> XGraphEditor::GraphPath(XGraph::GraphId id) {
    std::vector<XGraph::Graph*> path;
    std::function<bool(XGraph::Graph*)> walk = [&](XGraph::Graph* graph) {
        if (!graph) return false;
        path.push_back(graph);
        if (graph->Id() == id) return true;
        for (const auto& subgraph : graph->Subgraphs()) {
            if (walk(subgraph.get())) return true;
        }
        path.pop_back();
        return false;
    };
    walk(&m_model.RootGraph());
    return path;
}

bool XGraphEditor::PanelVisible(const std::string& id) const {
    const auto it = m_panelVisible.find(id);
    return it == m_panelVisible.end() ? true : it->second;
}

void XGraphEditor::SetPanelVisible(const std::string& id, bool visible) {
    if (PanelVisible(id) == visible) return;
    m_panelVisible[id] = visible;
    ApplyPanelLayout();
    if (visible) m_dock.FocusPanel(id);
}

void XGraphEditor::ApplyPanelLayout() {
    if (!m_hasFullLayout) return;
    std::vector<std::string> allowed;
    allowed.reserve(std::size(kPanelIds));
    for (const char* id : kPanelIds) {
        if (PanelVisible(id)) allowed.emplace_back(id);
    }
    m_dock.ApplyLayout(m_fullLayout, allowed);
}

void XGraphEditor::ToggleBottomPanels() {
    const bool visible = PanelVisible("compiler") || PanelVisible("debug");
    m_panelVisible["compiler"] = !visible;
    m_panelVisible["debug"] = !visible;
    ApplyPanelLayout();
    if (!visible) m_dock.FocusPanel("compiler");
}

void XGraphEditor::AddVariable() {
    auto& root = m_model.RootGraph();
    const std::string name = UniqueName(root, "NewVar");
    XGraph::VariableId id = 0;
    m_controller.Transact("Add Variable", [&] {
        id = root.AddVariable(name, "Float", SerialValue(0.0)).id;
    });
    m_selectedVariable = id;
    m_selectedFunction = 0;
    m_detailsScroll = 0.0f;
    m_lastStatusMessage = "Added variable " + name;
    m_dock.FocusPanel("details");
}

void XGraphEditor::AddFunction() {
    auto& root = m_model.RootGraph();
    const std::string name = UniqueFunctionName(root, "NewFunction");
    XGraph::GraphId bodyId = XGraph::kInvalidGraphId;
    m_controller.Transact("Add Function", [&] {
        XGraph::GraphFunction& function = root.AddFunction(name, false);
        bodyId = function.subgraphId;
        if (XGraph::Graph* body = root.FindSubgraph(bodyId)) {
            body->AddNode(XGraph::NodeRegistry::Default(),
                          "xg.functions_macros_and_signals.function_entry", {80.0f, 120.0f});
        }
    });
    if (bodyId != XGraph::kInvalidGraphId) NavigateToGraph(bodyId);
    m_lastStatusMessage = "Added function " + name;
}

}  // namespace Luma
