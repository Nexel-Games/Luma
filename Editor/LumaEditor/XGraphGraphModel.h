#pragma once

#include <any>
#include <map>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "Luma/GraphEditor/GraphModel.h"
#include "Luma/XGraph/Core/XGraphDiagnostics.h"
#include "Luma/XGraph/Graph/XGraph.h"

namespace Luma {

// Bridges Luma::XGraph::Graph and Luma::XGraph::NodeRegistry to the shared
// Luma::GraphEditor::IGraphModel used by GraphEditorWidget and GraphController.
class XGraphGraphModel final : public GraphEditor::IGraphModel {
public:
    XGraphGraphModel();

    XGraph::Graph& ActiveGraph() noexcept;
    const XGraph::Graph& ActiveGraph() const noexcept;
    XGraph::Graph& RootGraph() noexcept { return m_rootGraph; }
    const XGraph::Graph& RootGraph() const noexcept { return m_rootGraph; }

    void SetActiveGraphId(XGraph::GraphId id) noexcept { m_activeGraphId = id; }
    XGraph::GraphId ActiveGraphId() const noexcept { return m_activeGraphId; }

    const XGraph::DiagnosticLog& Diagnostics() const noexcept { return m_diagnostics; }
    bool ValidateActiveGraph();

    // Compile diagnostics shown as error badges on the nodes. Keyed by
    // (graph, node) because node ids are only unique inside one graph.
    using NodeErrorMap =
        std::map<std::pair<XGraph::GraphId, XGraph::NodeId>, std::string>;
    void SetNodeErrors(NodeErrorMap errors) { m_nodeErrors = std::move(errors); }
    void ClearNodeErrors() { m_nodeErrors.clear(); }
    const std::string* FindNodeError(XGraph::GraphId graph, XGraph::NodeId id) const {
        const auto it = m_nodeErrors.find({graph, id});
        return it == m_nodeErrors.end() ? nullptr : &it->second;
    }

    XGraph::Graph* FindGraph(XGraph::GraphId id) noexcept;
    const XGraph::Graph* FindGraph(XGraph::GraphId id) const noexcept;

    // IGraphModel
    std::vector<GraphEditor::NodeView> Nodes() const override;
    std::vector<GraphEditor::LinkView> Links() const override;
    GraphEditor::ConnectCheck CanConnect(GraphEditor::PinKey output,
                                         GraphEditor::PinKey input) const override;
    bool Connect(GraphEditor::PinKey output, GraphEditor::PinKey input) override;
    void BreakLinks(GraphEditor::PinKey pin) override;
    void SetPosition(GraphEditor::NodeId node, GraphEditor::Vec2 position) override;
    void SetSize(GraphEditor::NodeId comment, GraphEditor::Vec2 size) override;
    void SetCommentText(GraphEditor::NodeId comment, std::string text) override;
    bool RemoveNode(GraphEditor::NodeId node) override;

    std::vector<GraphEditor::GraphAction> Actions(const GraphEditor::PinKey* fromPin) const override;
    GraphEditor::NodeId Spawn(const std::string& actionId, GraphEditor::Vec2 position) override;
    GraphEditor::NodeId AddReroute(GraphEditor::Vec2 position) override;
    GraphEditor::NodeId AddComment(GraphEditor::Vec2 position, GraphEditor::Vec2 size,
                                   std::string text) override;
    bool SetInlineValue(GraphEditor::PinKey pin, const std::string& text) override;
    bool OpenNode(GraphEditor::NodeId node) override;

    std::any Snapshot() const override;
    void Restore(const std::any& snapshot) override;
    std::string Copy(const std::vector<GraphEditor::NodeId>& nodes) const override;
    std::vector<GraphEditor::NodeId> Paste(const std::string& text,
                                           GraphEditor::Vec2 topLeft) override;

private:
    XGraph::PinId ResolvePinId(GraphEditor::PinKey key) const;
    GraphEditor::PinKey MakePinKey(XGraph::NodeId nodeId, XGraph::PinId pinId) const;
    static GraphEditor::Color ToSlateColor(XGraph::ColorRGBA c) noexcept;
    static Slate::Icon MapIconId(std::string_view iconId) noexcept;

    XGraph::Graph m_rootGraph;
    XGraph::GraphId m_activeGraphId = 1;
    XGraph::DiagnosticLog m_diagnostics;
    NodeErrorMap m_nodeErrors;
};

}  // namespace Luma
