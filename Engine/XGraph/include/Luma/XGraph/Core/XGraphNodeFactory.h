#pragma once

#include <memory>
#include <string_view>

#include "Luma/XGraph/Core/XGraphDiagnostics.h"
#include "Luma/XGraph/Core/XGraphNode.h"
#include "Luma/XGraph/Core/XGraphRegistry.h"

namespace Luma::XGraph {

class Graph;

class NodeFactory {
public:
    static std::unique_ptr<NodeInstance> CreateNode(const NodeRegistry& registry,
                                                    std::string_view nodeTypeId,
                                                    GraphId ownerGraphId,
                                                    NodeId assignedNodeId,
                                                    PinId& nextPinId,
                                                    Math::Vec2 position = {0.0f, 0.0f},
                                                    DiagnosticLog* diagnostics = nullptr);

    static std::unique_ptr<NodeInstance> DuplicateNode(const NodeInstance& source,
                                                       NodeId newNodeId,
                                                       PinId& nextPinId,
                                                       Math::Vec2 offset = {32.0f, 32.0f});

    static PinId AddDynamicPin(const NodeRegistry& registry, NodeInstance& node,
                               PinDirection dir, PinId& nextPinId,
                               std::string_view customName = {});
    static bool RemoveDynamicPin(NodeInstance& node, PinId pinId);

    // Recomputes resolved generic/wildcard types on `node` from its current connections.
    static void ResolveWildcardTypes(Graph& graph, NodeId nodeId);
};

}  // namespace Luma::XGraph
