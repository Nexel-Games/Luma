#pragma once

#include <string>
#include <unordered_map>
#include <vector>

#include "Luma/XGraph/Core/XGraphDiagnostics.h"
#include "Luma/XGraph/Core/XGraphRegistry.h"
#include "Luma/XGraph/Graph/XGraph.h"

namespace Luma::XGraph {

// One resolved node of a compiled graph. The compiler flattens the graph into
// the data a runtime host needs: the node's definition, whether a native
// handler exists, its exec routing, and whether it is reachable from an entry
// point. There is no bytecode: XGraph executes by walking these resolved
// nodes, exactly like the interpreter, but everything that can fail at load
// time (unknown types, missing handlers, orphaned chains, cycles) is settled
// here instead of at play time.
struct CompiledNode {
    NodeId nodeId = kInvalidNodeId;
    std::string nodeTypeId;
    NodeKind kind = NodeKind::Action;
    ImplementationStatus availability = ImplementationStatus::EditorReady;
    bool hasRuntimeBinding = false;
    bool reachable = false;
    bool structural = false;  // reroute / comment box: edited, never executed
    // Exec output pin name -> nodes wired to it.
    std::unordered_map<std::string, std::vector<NodeId>> execTargets;
};

struct CompiledGraph {
    GraphId graphId = kInvalidGraphId;
    std::string name;
    GraphContextKind context = GraphContextKind::GameplayEventGraph;
    std::vector<CompiledNode> nodes;
    std::vector<NodeId> entries;      // event / function entry nodes
    std::vector<NodeId> unreachable;  // exec nodes with no path from an entry
    usize linkCount = 0;

    const CompiledNode* FindNode(NodeId id) const noexcept;
};

struct CompiledProgram {
    bool succeeded = false;
    double compileMilliseconds = 0.0;
    usize graphCount = 0;
    usize nodeCount = 0;
    usize linkCount = 0;
    usize entryCount = 0;
    usize boundNodeCount = 0;
    usize apiPendingNodeCount = 0;
    std::vector<CompiledGraph> graphs;

    const CompiledGraph* FindGraph(GraphId id) const noexcept;
    const CompiledNode* FindNode(GraphId graph, NodeId node) const noexcept;
};

// Validates and resolves a graph (and every function/subgraph it owns) into a
// CompiledProgram. `diagnostics` receives every problem found; Compile returns
// true when none of them is an error. Structural graph editing (reroute and
// comment nodes) is accepted and never executed.
class GraphCompiler {
public:
    struct Options {
        // Impure nodes without a native handler are compile errors (they could
        // never run). Pure nodes without a handler only warn: they evaluate to
        // their default value.
        bool requireRuntimeBindings = true;
        // Report exec nodes that no entry point can reach.
        bool reportUnreachable = true;
        // Report get/set variable nodes whose symbol is not declared.
        bool reportUnknownVariables = true;
    };

    static bool Compile(const Graph& root, const NodeRegistry& registry,
                        DiagnosticLog& diagnostics, CompiledProgram* program = nullptr,
                        const Options& options = {});
};

}  // namespace Luma::XGraph
