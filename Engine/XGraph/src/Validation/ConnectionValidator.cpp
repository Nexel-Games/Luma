#include "Luma/XGraph/Validation/ConnectionValidator.h"

#include <queue>
#include <unordered_set>

#include "Luma/XGraph/Graph/XGraph.h"
#include "Luma/XGraph/Types/TypeConversion.h"
#include "Luma/XGraph/Types/TypeRegistry.h"

namespace Luma::XGraph {

bool ConnectionValidator::WouldCreatePureCycle(const Graph& graph, NodeId producerNode, NodeId consumerNode) {
    if (producerNode == consumerNode) return true;
    // BFS backwards from producerNode through data dependencies; if we reach consumerNode, it's a cycle.
    std::queue<NodeId> q;
    std::unordered_set<NodeId> visited;
    q.push(producerNode);
    visited.insert(producerNode);

    while (!q.empty()) {
        NodeId cur = q.front();
        q.pop();
        const NodeInstance* n = graph.FindNode(cur);
        if (!n) continue;
        for (const auto& inPin : n->inputs) {
            if (inPin.isExec) continue;
            for (LinkId lid : inPin.connectedLinkIds) {
                const Connection* link = graph.FindLink(lid);
                if (!link) continue;
                if (link->fromNodeId == consumerNode) return true;
                if (visited.insert(link->fromNodeId).second) {
                    q.push(link->fromNodeId);
                }
            }
        }
    }
    return false;
}

ConnectionCheckResult ConnectionValidator::CanConnect(const Graph& graph, PinId pinA, PinId pinB) {
    ConnectionCheckResult res;
    auto a = graph.FindPin(pinA);
    auto b = graph.FindPin(pinB);
    if (!a.pin || !b.pin || !a.node || !b.node) {
        res.reason = "Pin does not exist in this graph.";
        return res;
    }
    if (a.node->nodeId == b.node->nodeId) {
        res.reason = "Cannot connect a node to itself.";
        return res;
    }
    if (a.pin->direction == b.pin->direction) {
        res.reason = "Cannot connect two " + std::string(ToString(a.pin->direction)) + " pins.";
        return res;
    }

    // Normalize so `a` is Output and `b` is Input.
    if (a.pin->direction == PinDirection::Input) {
        std::swap(a, b);
    }

    res.actualType = a.pin->EffectiveTypeId();
    res.expectedType = b.pin->EffectiveTypeId();

    if (a.pin->isExec != b.pin->isExec) {
        res.reason = "Cannot connect " + res.actualType + " output to " + res.expectedType +
                     " input.\nExpected: " + res.expectedType + "\nReceived: " + res.actualType;
        return res;
    }

    if (!a.pin->isExec) {
        const auto& types = TypeRegistry::Default();
        if (!types.ArePinsCompatible(a.pin->EffectiveTypeId(), a.pin->EffectiveContainerKind(),
                                     b.pin->EffectiveTypeId(), b.pin->EffectiveContainerKind(), true)) {
            res.reason = "Cannot connect " + res.actualType + " output to " + res.expectedType +
                         " input.\nExpected: " + res.expectedType + "\nReceived: " + res.actualType;
            return res;
        }
        if (a.pin->EffectiveTypeId() != b.pin->EffectiveTypeId() &&
            TypeConversion::CanAutoConvert(a.pin->EffectiveTypeId(), b.pin->EffectiveTypeId())) {
            res.requiresAutoConversion = true;
        }
        if (WouldCreatePureCycle(graph, a.node->nodeId, b.node->nodeId)) {
            res.reason = "Connection would create an illegal pure data dependency cycle.";
            return res;
        }
    }

    res.allowed = true;
    res.replaceExisting = (!b.pin->allowMultipleLinks && !b.pin->connectedLinkIds.empty());
    res.reason = res.replaceExisting ? "Replace existing link" : "Connect";
    return res;
}

}  // namespace Luma::XGraph
