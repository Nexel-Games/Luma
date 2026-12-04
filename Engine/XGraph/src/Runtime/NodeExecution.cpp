#include "Luma/XGraph/Runtime/ExecutionContext.h"

#include "Luma/XGraph/Graph/XGraph.h"

namespace Luma::XGraph {

// Runs all Event nodes in `graph` matching `eventNodeTypeId` (e.g. "xg.lifecycle_and_engine_events.begin_play").
bool DispatchGraphEvent(const Graph& graph, GraphRuntimeState& state,
                        std::string_view eventNodeTypeId,
                        API::ApiContext* apiCtx, DiagnosticLog* diagnostics) {
    ExecutionContext ctx(graph, state, apiCtx, diagnostics);
    bool anyRan = false;
    for (const auto& node : graph.Nodes()) {
        if (node->nodeTypeId == eventNodeTypeId && node->enabled) {
            anyRan = true;
            ctx.ExecuteFromNode(node->nodeId, "Triggered");
        }
    }
    return anyRan;
}

}  // namespace Luma::XGraph
