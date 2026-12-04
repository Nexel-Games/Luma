#include "XGraphGraphModel.h"

#include <unordered_map>

#include "Luma/Editor/EditorIcons.h"
#include "Luma/XGraph/Core/XGraphRegistry.h"
#include "Luma/XGraph/Graph/XGraphSerializer.h"
#include "Luma/XGraph/Types/TypeRegistry.h"
#include "Luma/XGraph/Validation/ConnectionValidator.h"
#include "Luma/XGraph/Validation/GraphValidator.h"

namespace Luma {

namespace {
constexpr const char* kRerouteTypeId = "xg.flow_and_execution.reroute";
constexpr const char* kCommentTypeId = "xg.debug_logs_and_graph_profiler.comment_box";
}  // namespace

XGraphGraphModel::XGraphGraphModel()
    : m_rootGraph(1, "EventGraph", XGraph::GraphContextKind::GameplayEventGraph) {
    m_activeGraphId = m_rootGraph.Id();
}

XGraph::Graph& XGraphGraphModel::ActiveGraph() noexcept {
    if (m_activeGraphId == m_rootGraph.Id()) return m_rootGraph;
    if (auto* sg = m_rootGraph.FindSubgraph(m_activeGraphId)) return *sg;
    return m_rootGraph;
}

const XGraph::Graph& XGraphGraphModel::ActiveGraph() const noexcept {
    if (m_activeGraphId == m_rootGraph.Id()) return m_rootGraph;
    if (const auto* sg = m_rootGraph.FindSubgraph(m_activeGraphId)) return *sg;
    return m_rootGraph;
}

XGraph::Graph* XGraphGraphModel::FindGraph(XGraph::GraphId id) noexcept {
    if (id == m_rootGraph.Id()) return &m_rootGraph;
    return m_rootGraph.FindSubgraph(id);
}

const XGraph::Graph* XGraphGraphModel::FindGraph(XGraph::GraphId id) const noexcept {
    if (id == m_rootGraph.Id()) return &m_rootGraph;
    return m_rootGraph.FindSubgraph(id);
}

bool XGraphGraphModel::ValidateActiveGraph() {
    m_diagnostics.Clear();
    return XGraph::GraphValidator::Validate(ActiveGraph(), XGraph::NodeRegistry::Default(), m_diagnostics);
}

GraphEditor::Color XGraphGraphModel::ToSlateColor(XGraph::ColorRGBA c) noexcept {
    return GraphEditor::Color::RGBA(c.r, c.g, c.b, c.a);
}

Slate::Icon XGraphGraphModel::MapIconId(std::string_view iconId) noexcept {
    if (iconId.find("event") != std::string_view::npos) return Editor::IconByName("Play");
    if (iconId.find("warning") != std::string_view::npos) return Editor::IconByName("Warning");
    if (iconId.find("error") != std::string_view::npos) return Editor::IconByName("Error");
    if (iconId.find("search") != std::string_view::npos) return Editor::IconByName("Search");
    return Slate::Icon::None;
}

XGraph::PinId XGraphGraphModel::ResolvePinId(GraphEditor::PinKey key) const {
    const auto* node = ActiveGraph().FindNode(key.node);
    if (!node) return XGraph::kInvalidPinId;
    const auto& list = (key.dir == GraphEditor::PinDir::Input) ? node->inputs : node->outputs;
    if (key.index >= list.size()) return XGraph::kInvalidPinId;
    return list[key.index].pinId;
}

GraphEditor::PinKey XGraphGraphModel::MakePinKey(XGraph::NodeId nodeId, XGraph::PinId pinId) const {
    const auto* node = ActiveGraph().FindNode(nodeId);
    if (!node) return {};
    for (u32 i = 0; i < node->inputs.size(); ++i) {
        if (node->inputs[i].pinId == pinId) return {nodeId, GraphEditor::PinDir::Input, i};
    }
    for (u32 i = 0; i < node->outputs.size(); ++i) {
        if (node->outputs[i].pinId == pinId) return {nodeId, GraphEditor::PinDir::Output, i};
    }
    return {};
}

std::vector<GraphEditor::NodeView> XGraphGraphModel::Nodes() const {
    const auto& g = ActiveGraph();
    const auto& reg = XGraph::NodeRegistry::Default();
    const auto& types = XGraph::TypeRegistry::Default();

    std::vector<GraphEditor::NodeView> out;
    out.reserve(g.Nodes().size());

    for (const auto& n : g.Nodes()) {
        GraphEditor::NodeView v;
        v.id = n->nodeId;
        v.position = {n->position.x, n->position.y};
        v.size = {n->size.x, n->size.y};

        if (n->nodeTypeId == kRerouteTypeId) {
            v.kind = GraphEditor::NodeKind::Reroute;
        } else if (n->nodeTypeId == kCommentTypeId) {
            v.kind = GraphEditor::NodeKind::Comment;
            v.title = n->comment.empty() ? "Comment" : n->comment;
        } else {
            v.kind = GraphEditor::NodeKind::Node;
            v.title = n->displayTitle;

            if (const auto* def = reg.FindNodeDefinition(n->nodeTypeId)) {
                v.headerColor = ToSlateColor(def->headerColor);
                v.icon = MapIconId(def->iconId);
                v.tooltip = def->description;
                if (def->availability == XGraph::ImplementationStatus::ApiPending) {
                    v.subtitle = "API Pending";
                } else if (def->kind == XGraph::NodeKind::Pure) {
                    v.subtitle = "Pure";
                } else if (def->kind == XGraph::NodeKind::Latent) {
                    v.subtitle = "Latent";
                }
            } else if (n->isUnresolved) {
                v.headerColor = GraphEditor::Color::RGB(140, 40, 40);
                v.error = "Unresolved node type: " + n->nodeTypeId;
            }
        }

        if (!n->validationErrors.empty() && v.error.empty()) {
            v.error = n->validationErrors.front();
        }
        if (const std::string* compileError = FindNodeError(g.Id(), n->nodeId)) {
            v.error = *compileError;
        }

        auto convertPin = [&](const XGraph::PinInstance& p) {
            GraphEditor::PinView pv;
            pv.name = p.displayName;
            pv.color = ToSlateColor(types.PinColorForType(p.EffectiveTypeId()));
            pv.tooltip = p.EffectiveTypeId();
            if (!p.isExec && !p.IsConnected() && !p.defaultValue.IsNull()) {
                pv.inlineValue = p.defaultValue.AsString();
            }
            pv.dimmed = p.isHidden;
            return pv;
        };

        for (const auto& p : n->inputs) v.inputs.push_back(convertPin(p));
        for (const auto& p : n->outputs) v.outputs.push_back(convertPin(p));
        out.push_back(std::move(v));
    }
    return out;
}

std::vector<GraphEditor::LinkView> XGraphGraphModel::Links() const {
    const auto& g = ActiveGraph();
    const auto& types = XGraph::TypeRegistry::Default();
    std::vector<GraphEditor::LinkView> out;
    out.reserve(g.Links().size());
    for (const auto& l : g.Links()) {
        GraphEditor::LinkView lv;
        lv.from = MakePinKey(l.fromNodeId, l.fromPinId);
        lv.to = MakePinKey(l.toNodeId, l.toPinId);
        if (auto p = g.FindPin(l.fromPinId); p.pin) {
            lv.color = ToSlateColor(types.PinColorForType(p.pin->EffectiveTypeId()));
        }
        out.push_back(lv);
    }
    return out;
}

GraphEditor::ConnectCheck XGraphGraphModel::CanConnect(GraphEditor::PinKey output,
                                                       GraphEditor::PinKey input) const {
    XGraph::PinId outId = ResolvePinId(output);
    XGraph::PinId inId = ResolvePinId(input);
    auto chk = XGraph::ConnectionValidator::CanConnect(ActiveGraph(), outId, inId);

    GraphEditor::ConnectCheck res;
    if (!chk.allowed) {
        res.response = GraphEditor::ConnectResponse::Disallow;
    } else if (chk.replaceExisting) {
        res.response = GraphEditor::ConnectResponse::Replace;
    } else {
        res.response = GraphEditor::ConnectResponse::Make;
    }
    res.message = chk.reason;
    return res;
}

bool XGraphGraphModel::Connect(GraphEditor::PinKey output, GraphEditor::PinKey input) {
    XGraph::PinId outId = ResolvePinId(output);
    XGraph::PinId inId = ResolvePinId(input);
    return ActiveGraph().Connect(outId, inId, &m_diagnostics);
}

void XGraphGraphModel::BreakLinks(GraphEditor::PinKey pin) {
    XGraph::PinId pid = ResolvePinId(pin);
    if (pid != XGraph::kInvalidPinId) {
        ActiveGraph().BreakPinLinks(pid);
    }
}

void XGraphGraphModel::SetPosition(GraphEditor::NodeId node, GraphEditor::Vec2 position) {
    if (auto* n = ActiveGraph().FindNode(node)) {
        n->position = {position.x, position.y};
    }
}

void XGraphGraphModel::SetSize(GraphEditor::NodeId comment, GraphEditor::Vec2 size) {
    if (auto* n = ActiveGraph().FindNode(comment)) {
        n->size = {size.x, size.y};
    }
}

void XGraphGraphModel::SetCommentText(GraphEditor::NodeId comment, std::string text) {
    if (auto* n = ActiveGraph().FindNode(comment)) {
        n->comment = std::move(text);
    }
}

bool XGraphGraphModel::RemoveNode(GraphEditor::NodeId node) {
    return ActiveGraph().RemoveNode(node);
}

std::vector<GraphEditor::GraphAction> XGraphGraphModel::Actions(const GraphEditor::PinKey* fromPin) const {
    const auto& reg = XGraph::NodeRegistry::Default();
    const auto& types = XGraph::TypeRegistry::Default();
    const auto& g = ActiveGraph();

    const XGraph::PinInstance* draggedPin = nullptr;
    if (fromPin) {
        XGraph::PinId pid = ResolvePinId(*fromPin);
        draggedPin = g.FindPin(pid).pin;
    }

    std::vector<GraphEditor::GraphAction> actions;
    for (const auto* def : reg.GetNodesForGraphContext(g.Context())) {
        if (draggedPin) {
            bool anyMatch = false;
            const auto& candidateList = (draggedPin->direction == XGraph::PinDirection::Output)
                                            ? def->inputPins
                                            : def->outputPins;
            for (const auto& cp : candidateList) {
                if (draggedPin->direction == XGraph::PinDirection::Output) {
                    if (types.ArePinsCompatible(draggedPin->EffectiveTypeId(),
                                                draggedPin->EffectiveContainerKind(),
                                                cp.typeId, cp.containerKind, true)) {
                        anyMatch = true;
                        break;
                    }
                } else {
                    if (types.ArePinsCompatible(cp.typeId, cp.containerKind,
                                                draggedPin->EffectiveTypeId(),
                                                draggedPin->EffectiveContainerKind(), true)) {
                        anyMatch = true;
                        break;
                    }
                }
            }
            if (!anyMatch) continue;
        }

        GraphEditor::GraphAction act;
        act.id = def->nodeTypeId;
        act.category = def->category;
        act.label = def->displayName;
        act.tooltip = def->description;
        for (const auto& kw : def->keywords) {
            if (!act.keywords.empty()) act.keywords += ' ';
            act.keywords += kw;
        }
        actions.push_back(std::move(act));
    }
    return actions;
}

GraphEditor::NodeId XGraphGraphModel::Spawn(const std::string& actionId, GraphEditor::Vec2 position) {
    auto* n = ActiveGraph().AddNode(XGraph::NodeRegistry::Default(), actionId,
                                    {position.x, position.y}, &m_diagnostics);
    return n ? n->nodeId : 0;
}

GraphEditor::NodeId XGraphGraphModel::AddReroute(GraphEditor::Vec2 position) {
    auto* n = ActiveGraph().AddNode(XGraph::NodeRegistry::Default(), kRerouteTypeId,
                                    {position.x, position.y}, &m_diagnostics);
    return n ? n->nodeId : 0;
}

GraphEditor::NodeId XGraphGraphModel::AddComment(GraphEditor::Vec2 position, GraphEditor::Vec2 size,
                                                 std::string text) {
    auto* n = ActiveGraph().AddNode(XGraph::NodeRegistry::Default(), kCommentTypeId,
                                    {position.x, position.y}, &m_diagnostics);
    if (!n) return 0;
    n->size = {size.x, size.y};
    n->comment = std::move(text);
    return n->nodeId;
}

bool XGraphGraphModel::SetInlineValue(GraphEditor::PinKey pin, const std::string& text) {
    XGraph::PinId pid = ResolvePinId(pin);
    auto lookup = ActiveGraph().FindPin(pid);
    if (!lookup.pin) return false;
    lookup.pin->defaultValue = SerialValue(text);
    return true;
}

bool XGraphGraphModel::OpenNode(GraphEditor::NodeId /*node*/) {
    return false;
}

std::any XGraphGraphModel::Snapshot() const {
    return m_rootGraph;
}

void XGraphGraphModel::Restore(const std::any& snapshot) {
    if (const auto* g = std::any_cast<XGraph::Graph>(&snapshot)) {
        m_rootGraph = *g;
    }
}

std::string XGraphGraphModel::Copy(const std::vector<GraphEditor::NodeId>& nodes) const {
    XGraph::Graph temp(1, "Clipboard", ActiveGraph().Context());
    std::unordered_map<XGraph::NodeId, XGraph::NodeId> idMap;
    std::unordered_map<XGraph::PinId, XGraph::PinId> pinMap;

    for (auto nid : nodes) {
        if (const auto* src = ActiveGraph().FindNode(nid)) {
            auto copy = std::make_unique<XGraph::NodeInstance>(*src);
            XGraph::NodeId newId = temp.AllocateNodeId();
            copy->nodeId = newId;
            for (usize i = 0; i < copy->inputs.size(); ++i) {
                XGraph::PinId np = temp.AllocatePinId();
                pinMap[src->inputs[i].pinId] = np;
                copy->inputs[i].pinId = np;
                copy->inputs[i].connectedLinkIds.clear();
            }
            for (usize i = 0; i < copy->outputs.size(); ++i) {
                XGraph::PinId np = temp.AllocatePinId();
                pinMap[src->outputs[i].pinId] = np;
                copy->outputs[i].pinId = np;
                copy->outputs[i].connectedLinkIds.clear();
            }
            idMap[nid] = newId;
            temp.AddExistingNode(std::move(copy));
        }
    }
    for (const auto& l : ActiveGraph().Links()) {
        if (idMap.contains(l.fromNodeId) && idMap.contains(l.toNodeId)) {
            temp.Connect(pinMap[l.fromPinId], pinMap[l.toPinId]);
        }
    }
    return XGraph::GraphSerializer::ToJson(temp, false);
}

std::vector<GraphEditor::NodeId> XGraphGraphModel::Paste(const std::string& text,
                                                         GraphEditor::Vec2 topLeft) {
    XGraph::Graph clip;
    if (!XGraph::GraphSerializer::FromJson(text, XGraph::NodeRegistry::Default(), clip)) {
        return {};
    }
    if (clip.Nodes().empty()) return {};

    Math::Vec2 minPos = clip.Nodes().front()->position;
    for (const auto& n : clip.Nodes()) {
        minPos.x = std::min(minPos.x, n->position.x);
        minPos.y = std::min(minPos.y, n->position.y);
    }

    auto& dst = ActiveGraph();
    std::vector<GraphEditor::NodeId> spawned;
    std::unordered_map<XGraph::PinId, XGraph::PinId> pinMap;

    for (const auto& n : clip.Nodes()) {
        auto copy = std::make_unique<XGraph::NodeInstance>(*n);
        copy->nodeId = dst.AllocateNodeId();
        copy->position = {topLeft.x + (n->position.x - minPos.x),
                          topLeft.y + (n->position.y - minPos.y)};
        for (usize i = 0; i < copy->inputs.size(); ++i) {
            XGraph::PinId np = dst.AllocatePinId();
            pinMap[n->inputs[i].pinId] = np;
            copy->inputs[i].pinId = np;
            copy->inputs[i].connectedLinkIds.clear();
        }
        for (usize i = 0; i < copy->outputs.size(); ++i) {
            XGraph::PinId np = dst.AllocatePinId();
            pinMap[n->outputs[i].pinId] = np;
            copy->outputs[i].pinId = np;
            copy->outputs[i].connectedLinkIds.clear();
        }
        spawned.push_back(copy->nodeId);
        dst.AddExistingNode(std::move(copy));
    }
    for (const auto& l : clip.Links()) {
        if (pinMap.contains(l.fromPinId) && pinMap.contains(l.toPinId)) {
            dst.Connect(pinMap[l.fromPinId], pinMap[l.toPinId]);
        }
    }
    return spawned;
}

}  // namespace Luma
