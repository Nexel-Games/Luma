#include "Luma/XGraph/Graph/XGraph.h"

#include <algorithm>

#include "Luma/XGraph/Core/XGraphNodeFactory.h"
#include "Luma/XGraph/Validation/ConnectionValidator.h"

namespace Luma::XGraph {

Graph::Graph(GraphId id, std::string name, GraphContextKind context)
    : m_id(id), m_name(std::move(name)), m_context(context) {}

Graph::Graph(const Graph& other)
    : m_id(other.m_id),
      m_name(other.m_name),
      m_context(other.m_context),
      m_schemaVersion(other.m_schemaVersion),
      m_links(other.m_links),
      m_variables(other.m_variables),
      m_functions(other.m_functions),
      m_nextNodeId(other.m_nextNodeId),
      m_nextPinId(other.m_nextPinId),
      m_nextLinkId(other.m_nextLinkId),
      m_nextVarId(other.m_nextVarId),
      m_nextFuncId(other.m_nextFuncId),
      m_nextSubgraphId(other.m_nextSubgraphId) {
    m_nodes.reserve(other.m_nodes.size());
    for (const auto& n : other.m_nodes) {
        if (n) m_nodes.push_back(std::make_unique<NodeInstance>(*n));
    }
    m_subgraphs.reserve(other.m_subgraphs.size());
    for (const auto& sg : other.m_subgraphs) {
        if (sg) m_subgraphs.push_back(std::make_unique<Graph>(*sg));
    }
}

Graph& Graph::operator=(const Graph& other) {
    if (this == &other) return *this;
    Graph tmp(other);
    *this = std::move(tmp);
    return *this;
}

NodeInstance* Graph::AddNode(const NodeRegistry& registry, std::string_view nodeTypeId,
                             Math::Vec2 position, DiagnosticLog* diagnostics) {
    auto node = NodeFactory::CreateNode(registry, nodeTypeId, m_id, m_nextNodeId++,
                                        m_nextPinId, position, diagnostics);
    NodeInstance* ptr = node.get();
    m_nodes.push_back(std::move(node));
    return ptr;
}

NodeInstance* Graph::AddExistingNode(std::unique_ptr<NodeInstance> node) {
    if (!node) return nullptr;
    node->ownerGraphId = m_id;
    m_nextNodeId = std::max(m_nextNodeId, node->nodeId + 1);
    for (const auto& p : node->inputs) m_nextPinId = std::max(m_nextPinId, p.pinId + 1);
    for (const auto& p : node->outputs) m_nextPinId = std::max(m_nextPinId, p.pinId + 1);
    NodeInstance* ptr = node.get();
    m_nodes.push_back(std::move(node));
    return ptr;
}

NodeInstance* Graph::DuplicateNode(NodeId nodeId, Math::Vec2 offset) {
    const NodeInstance* src = FindNode(nodeId);
    if (!src) return nullptr;
    auto copy = NodeFactory::DuplicateNode(*src, m_nextNodeId++, m_nextPinId, offset);
    NodeInstance* ptr = copy.get();
    m_nodes.push_back(std::move(copy));
    return ptr;
}

bool Graph::RemoveNode(NodeId nodeId) {
    for (auto it = m_nodes.begin(); it != m_nodes.end(); ++it) {
        if ((*it)->nodeId == nodeId) {
            std::vector<PinId> pins;
            for (const auto& p : (*it)->inputs) pins.push_back(p.pinId);
            for (const auto& p : (*it)->outputs) pins.push_back(p.pinId);
            for (PinId pid : pins) BreakPinLinks(pid);
            m_nodes.erase(it);
            return true;
        }
    }
    return false;
}

NodeInstance* Graph::FindNode(NodeId id) noexcept {
    for (auto& n : m_nodes) {
        if (n->nodeId == id) return n.get();
    }
    return nullptr;
}

const NodeInstance* Graph::FindNode(NodeId id) const noexcept {
    for (const auto& n : m_nodes) {
        if (n->nodeId == id) return n.get();
    }
    return nullptr;
}

bool Graph::Connect(PinId fromPinId, PinId toPinId, DiagnosticLog* diagnostics) {
    auto a = FindPin(fromPinId);
    auto b = FindPin(toPinId);
    if (!a.pin || !b.pin) {
        if (diagnostics) diagnostics->Error("XG_CONN_MISSING_PIN", "Cannot connect: pin not found.", {}, m_id);
        return false;
    }
    // Normalize direction so `from` is Output and `to` is Input.
    if (a.pin->direction == PinDirection::Input && b.pin->direction == PinDirection::Output) {
        std::swap(a, b);
        std::swap(fromPinId, toPinId);
    }

    auto check = ConnectionValidator::CanConnect(*this, fromPinId, toPinId);
    if (!check.allowed) {
        if (diagnostics) {
            Diagnostic d;
            d.severity = DiagnosticSeverity::Error;
            d.code = "XG_CONN_INVALID";
            d.message = check.reason;
            d.graphId = m_id;
            d.nodeId = b.node->nodeId;
            d.pinId = b.pin->pinId;
            d.expectedType = check.expectedType;
            d.actualType = check.actualType;
            diagnostics->Add(std::move(d));
        }
        return false;
    }

    // Replace existing link on single-link input (or single-link exec output)
    if (!b.pin->allowMultipleLinks && !b.pin->connectedLinkIds.empty()) {
        BreakPinLinks(b.pin->pinId);
    }
    if (a.pin->isExec && !a.pin->allowMultipleLinks && !a.pin->connectedLinkIds.empty()) {
        BreakPinLinks(a.pin->pinId);
    }

    Connection conn;
    conn.linkId = m_nextLinkId++;
    conn.fromNodeId = a.node->nodeId;
    conn.fromPinId = a.pin->pinId;
    conn.toNodeId = b.node->nodeId;
    conn.toPinId = b.pin->pinId;
    conn.isAutoConverted = check.requiresAutoConversion;

    a.pin->connectedLinkIds.push_back(conn.linkId);
    b.pin->connectedLinkIds.push_back(conn.linkId);
    m_links.push_back(conn);

    NodeFactory::ResolveWildcardTypes(*this, a.node->nodeId);
    NodeFactory::ResolveWildcardTypes(*this, b.node->nodeId);
    return true;
}

bool Graph::ConnectByNodePin(NodeId fromNode, std::string_view fromPinName,
                             NodeId toNode, std::string_view toPinName,
                             DiagnosticLog* diagnostics) {
    const NodeInstance* fn = FindNode(fromNode);
    const NodeInstance* tn = FindNode(toNode);
    if (!fn || !tn) return false;
    const PinInstance* fp = fn->FindPinByName(fromPinName, PinDirection::Output);
    const PinInstance* tp = tn->FindPinByName(toPinName, PinDirection::Input);
    if (!fp || !tp) return false;
    return Connect(fp->pinId, tp->pinId, diagnostics);
}

bool Graph::DisconnectLink(LinkId linkId) {
    for (auto it = m_links.begin(); it != m_links.end(); ++it) {
        if (it->linkId == linkId) {
            NodeId fromNode = it->fromNodeId;
            NodeId toNode = it->toNodeId;
            if (auto f = FindPin(it->fromPinId); f.pin) {
                std::erase(f.pin->connectedLinkIds, linkId);
            }
            if (auto t = FindPin(it->toPinId); t.pin) {
                std::erase(t.pin->connectedLinkIds, linkId);
            }
            m_links.erase(it);
            NodeFactory::ResolveWildcardTypes(*this, fromNode);
            NodeFactory::ResolveWildcardTypes(*this, toNode);
            return true;
        }
    }
    return false;
}

void Graph::BreakPinLinks(PinId pinId) {
    auto lookup = FindPin(pinId);
    if (!lookup.pin) return;
    auto copy = lookup.pin->connectedLinkIds;
    for (LinkId lid : copy) {
        DisconnectLink(lid);
    }
}

const Connection* Graph::FindLink(LinkId id) const noexcept {
    for (const auto& l : m_links) {
        if (l.linkId == id) return &l;
    }
    return nullptr;
}

Graph::PinLookup Graph::FindPin(PinId pinId) noexcept {
    for (auto& n : m_nodes) {
        if (auto* p = n->FindPin(pinId)) return {n.get(), p};
    }
    return {};
}

Graph::ConstPinLookup Graph::FindPin(PinId pinId) const noexcept {
    for (const auto& n : m_nodes) {
        if (const auto* p = n->FindPin(pinId)) return {n.get(), p};
    }
    return {};
}

PinId Graph::AddDynamicPin(const NodeRegistry& registry, NodeId nodeId, PinDirection dir,
                           std::string_view customName) {
    NodeInstance* n = FindNode(nodeId);
    if (!n) return kInvalidPinId;
    return NodeFactory::AddDynamicPin(registry, *n, dir, m_nextPinId, customName);
}

bool Graph::RemoveDynamicPin(NodeId nodeId, PinId pinId) {
    NodeInstance* n = FindNode(nodeId);
    if (!n) return false;
    BreakPinLinks(pinId);
    return NodeFactory::RemoveDynamicPin(*n, pinId);
}

GraphVariable& Graph::AddVariable(std::string name, std::string typeId, SerialValue defaultVal) {
    GraphVariable v;
    v.id = m_nextVarId++;
    v.name = std::move(name);
    v.typeId = std::move(typeId);
    v.defaultValue = std::move(defaultVal);
    m_variables.push_back(std::move(v));
    return m_variables.back();
}

bool Graph::RemoveVariable(VariableId id) {
    return std::erase_if(m_variables, [id](const GraphVariable& v) { return v.id == id; }) > 0;
}

GraphVariable* Graph::FindVariable(VariableId id) noexcept {
    for (auto& v : m_variables) {
        if (v.id == id) return &v;
    }
    return nullptr;
}

const GraphVariable* Graph::FindVariable(VariableId id) const noexcept {
    for (const auto& v : m_variables) {
        if (v.id == id) return &v;
    }
    return nullptr;
}

const GraphVariable* Graph::FindVariableByName(std::string_view name) const noexcept {
    for (const auto& v : m_variables) {
        if (v.name == name) return &v;
    }
    return nullptr;
}

GraphFunction& Graph::AddFunction(std::string name, bool isPure) {
    GraphFunction fn;
    fn.id = m_nextFuncId++;
    fn.name = std::move(name);
    fn.isPure = isPure;
    Graph* sg = AddSubgraph(fn.name, GraphContextKind::FunctionGraph);
    fn.subgraphId = sg->Id();
    m_functions.push_back(std::move(fn));
    return m_functions.back();
}

bool Graph::RemoveFunction(FunctionId id) {
    return std::erase_if(m_functions, [id](const GraphFunction& f) { return f.id == id; }) > 0;
}

GraphFunction* Graph::FindFunction(FunctionId id) noexcept {
    for (auto& f : m_functions) {
        if (f.id == id) return &f;
    }
    return nullptr;
}

const GraphFunction* Graph::FindFunction(FunctionId id) const noexcept {
    for (const auto& f : m_functions) {
        if (f.id == id) return &f;
    }
    return nullptr;
}

Graph* Graph::AddSubgraph(std::string name, GraphContextKind context) {
    auto sg = std::make_unique<Graph>(m_nextSubgraphId++, std::move(name), context);
    Graph* ptr = sg.get();
    m_subgraphs.push_back(std::move(sg));
    return ptr;
}

Graph* Graph::FindSubgraph(GraphId id) noexcept {
    for (auto& sg : m_subgraphs) {
        if (sg->Id() == id) return sg.get();
    }
    return nullptr;
}

const Graph* Graph::FindSubgraph(GraphId id) const noexcept {
    for (const auto& sg : m_subgraphs) {
        if (sg->Id() == id) return sg.get();
    }
    return nullptr;
}

Graph* Graph::FindSubgraphByName(std::string_view name) noexcept {
    for (auto& sg : m_subgraphs) {
        if (sg->Name() == name) return sg.get();
    }
    return nullptr;
}

const Graph* Graph::FindSubgraphByName(std::string_view name) const noexcept {
    for (const auto& sg : m_subgraphs) {
        if (sg->Name() == name) return sg.get();
    }
    return nullptr;
}

GraphFunction* Graph::FindFunctionByName(std::string_view name) noexcept {
    for (auto& f : m_functions) {
        if (f.name == name) return &f;
    }
    return nullptr;
}

const GraphFunction* Graph::FindFunctionByName(std::string_view name) const noexcept {
    for (const auto& f : m_functions) {
        if (f.name == name) return &f;
    }
    return nullptr;
}

void Graph::EnsureNextIds(NodeId n, PinId p, LinkId l) noexcept {
    m_nextNodeId = std::max(m_nextNodeId, n);
    m_nextPinId = std::max(m_nextPinId, p);
    m_nextLinkId = std::max(m_nextLinkId, l);
}

}  // namespace Luma::XGraph
