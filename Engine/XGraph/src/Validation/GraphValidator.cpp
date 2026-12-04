#include "Luma/XGraph/Validation/GraphValidator.h"

#include "Luma/XGraph/Validation/ConnectionValidator.h"

namespace Luma::XGraph {

bool GraphValidator::Validate(const Graph& graph, const NodeRegistry& registry, DiagnosticLog& outDiagnostics) {
    bool ok = true;
    for (const auto& node : graph.Nodes()) {
        // Reroutes and comment boxes are graph structure owned by the editor,
        // not nodes the registry needs to define or execute.
        if (node->nodeTypeId == "xg.flow_and_execution.reroute" ||
            node->nodeTypeId == "xg.debug_logs_and_graph_profiler.comment_box") {
            continue;
        }
        if (node->isUnresolved) {
            outDiagnostics.Error("XG_VAL_UNRESOLVED",
                                 "Unresolved node type '" + node->nodeTypeId + "'",
                                 "Install the providing plugin or replace the node.",
                                 graph.Id(), node->nodeId);
            ok = false;
            continue;
        }

        const NodeDefinition* def = registry.FindNodeDefinition(node->nodeTypeId);
        if (!def) {
            outDiagnostics.Error("XG_VAL_MISSING_DEF",
                                 "Missing node definition for '" + node->nodeTypeId + "'",
                                 {}, graph.Id(), node->nodeId);
            ok = false;
            continue;
        }

        if (!HasContext(def->allowedContexts, graph.Context())) {
            outDiagnostics.Error("XG_VAL_CONTEXT",
                                 "Node '" + def->displayName + "' is not allowed in " +
                                 std::string(ToString(graph.Context())),
                                 "Move this logic to a compatible graph type.",
                                 graph.Id(), node->nodeId);
            ok = false;
        }

        if (def->isDeprecated) {
            outDiagnostics.Warning("XG_VAL_DEPRECATED",
                                   "Node '" + def->displayName + "' is deprecated.",
                                   def->replacementNodeId.empty() ? "" : ("Replace with " + def->replacementNodeId),
                                   graph.Id(), node->nodeId);
        }

        if (def->availability == ImplementationStatus::ApiPending) {
            std::string deps;
            for (usize i = 0; i < def->missingDependencies.size(); ++i) {
                if (i > 0) deps += ", ";
                deps += def->missingDependencies[i];
            }
            outDiagnostics.Warning("XG_VAL_API_PENDING",
                                   "Node '" + def->displayName + "' requires unavailable engine API(s): " + deps,
                                   "Runtime execution will be blocked until the subsystem is available.",
                                   graph.Id(), node->nodeId);
        }
    }
    return ok && !outDiagnostics.HasErrors();
}

}  // namespace Luma::XGraph
