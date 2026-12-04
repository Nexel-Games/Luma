#pragma once

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "Luma/Serialization/SerialValue.h"
#include "Luma/XGraph/Core/XGraphConnection.h"
#include "Luma/XGraph/Core/XGraphDiagnostics.h"
#include "Luma/XGraph/Core/XGraphNode.h"
#include "Luma/XGraph/Core/XGraphRegistry.h"
#include "Luma/XGraph/Core/XGraphTypes.h"

namespace Luma::XGraph {

struct GraphVariable {
    VariableId id = 0;
    std::string name;
    std::string typeId = "Float";
    ContainerKind containerKind = ContainerKind::None;
    SerialValue defaultValue;
    bool isPublic = true;
    bool isReadOnly = false;
    bool isReplicated = false;
    std::string category = "Default";
    std::string tooltip;
};

struct GraphParam {
    std::string name;
    std::string typeId = "Float";
    ContainerKind containerKind = ContainerKind::None;
    SerialValue defaultValue;
};

struct GraphFunction {
    FunctionId id = 0;
    std::string name;
    std::string category = "Default";
    bool isPure = false;
    std::vector<GraphParam> inputs;
    std::vector<GraphParam> outputs;
    GraphId subgraphId = kInvalidGraphId;
};

class Graph {
public:
    static constexpr i32 kCurrentSchemaVersion = 1;

    Graph(GraphId id = 1, std::string name = "MainGraph",
          GraphContextKind context = GraphContextKind::GameplayEventGraph);
    Graph(const Graph& other);
    Graph& operator=(const Graph& other);
    Graph(Graph&&) noexcept = default;
    Graph& operator=(Graph&&) noexcept = default;

    GraphId Id() const noexcept { return m_id; }
    void SetId(GraphId id) noexcept { m_id = id; }
    const std::string& Name() const noexcept { return m_name; }
    void SetName(std::string name) { m_name = std::move(name); }
    GraphContextKind Context() const noexcept { return m_context; }
    void SetContext(GraphContextKind ctx) noexcept { m_context = ctx; }
    i32 SchemaVersion() const noexcept { return m_schemaVersion; }
    void SetSchemaVersion(i32 v) noexcept { m_schemaVersion = v; }

    // Node lifecycle
    NodeInstance* AddNode(const NodeRegistry& registry, std::string_view nodeTypeId,
                          Math::Vec2 position = {0.0f, 0.0f}, DiagnosticLog* diagnostics = nullptr);
    NodeInstance* AddExistingNode(std::unique_ptr<NodeInstance> node);
    NodeInstance* DuplicateNode(NodeId nodeId, Math::Vec2 offset = {32.0f, 32.0f});
    bool RemoveNode(NodeId nodeId);

    NodeInstance* FindNode(NodeId id) noexcept;
    const NodeInstance* FindNode(NodeId id) const noexcept;
    const std::vector<std::unique_ptr<NodeInstance>>& Nodes() const noexcept { return m_nodes; }

    // Connections
    bool Connect(PinId fromPinId, PinId toPinId, DiagnosticLog* diagnostics = nullptr);
    bool ConnectByNodePin(NodeId fromNode, std::string_view fromPinName,
                          NodeId toNode, std::string_view toPinName,
                          DiagnosticLog* diagnostics = nullptr);
    bool DisconnectLink(LinkId linkId);
    void BreakPinLinks(PinId pinId);
    const std::vector<Connection>& Links() const noexcept { return m_links; }
    const Connection* FindLink(LinkId id) const noexcept;

    // Pin lookup across all nodes in the graph
    struct PinLookup {
        NodeInstance* node = nullptr;
        PinInstance* pin = nullptr;
    };
    struct ConstPinLookup {
        const NodeInstance* node = nullptr;
        const PinInstance* pin = nullptr;
    };
    PinLookup FindPin(PinId pinId) noexcept;
    ConstPinLookup FindPin(PinId pinId) const noexcept;

    // Dynamic pins
    PinId AddDynamicPin(const NodeRegistry& registry, NodeId nodeId, PinDirection dir,
                        std::string_view customName = {});
    bool RemoveDynamicPin(NodeId nodeId, PinId pinId);

    // Variables & Functions
    GraphVariable& AddVariable(std::string name, std::string typeId,
                               SerialValue defaultVal = {});
    bool RemoveVariable(VariableId id);
    GraphVariable* FindVariable(VariableId id) noexcept;
    const GraphVariable* FindVariable(VariableId id) const noexcept;
    const GraphVariable* FindVariableByName(std::string_view name) const noexcept;
    const std::vector<GraphVariable>& Variables() const noexcept { return m_variables; }

    GraphFunction& AddFunction(std::string name, bool isPure = false);
    bool RemoveFunction(FunctionId id);
    GraphFunction* FindFunction(FunctionId id) noexcept;
    const GraphFunction* FindFunction(FunctionId id) const noexcept;
    const std::vector<GraphFunction>& Functions() const noexcept { return m_functions; }

    // Subgraphs (functions, macros, state machines)
    Graph* AddSubgraph(std::string name, GraphContextKind context);
    Graph* FindSubgraph(GraphId id) noexcept;
    const Graph* FindSubgraph(GraphId id) const noexcept;
    // Resolves a function body by subgraph name (functions are named subgraphs).
    Graph* FindSubgraphByName(std::string_view name) noexcept;
    const Graph* FindSubgraphByName(std::string_view name) const noexcept;
    // Function lookup by stable id or declared name.
    GraphFunction* FindFunctionByName(std::string_view name) noexcept;
    const GraphFunction* FindFunctionByName(std::string_view name) const noexcept;
    const std::vector<std::unique_ptr<Graph>>& Subgraphs() const noexcept { return m_subgraphs; }

    // ID generators (preserved across serialization)
    NodeId AllocateNodeId() noexcept { return m_nextNodeId++; }
    PinId AllocatePinId() noexcept { return m_nextPinId++; }
    LinkId AllocateLinkId() noexcept { return m_nextLinkId++; }
    void EnsureNextIds(NodeId n, PinId p, LinkId l) noexcept;

private:
    GraphId m_id = 1;
    std::string m_name;
    GraphContextKind m_context = GraphContextKind::GameplayEventGraph;
    i32 m_schemaVersion = kCurrentSchemaVersion;

    std::vector<std::unique_ptr<NodeInstance>> m_nodes;
    std::vector<Connection> m_links;
    std::vector<GraphVariable> m_variables;
    std::vector<GraphFunction> m_functions;
    std::vector<std::unique_ptr<Graph>> m_subgraphs;

    NodeId m_nextNodeId = 1;
    PinId m_nextPinId = 1;
    LinkId m_nextLinkId = 1;
    VariableId m_nextVarId = 1;
    FunctionId m_nextFuncId = 1;
    GraphId m_nextSubgraphId = 2;
};

}  // namespace Luma::XGraph
