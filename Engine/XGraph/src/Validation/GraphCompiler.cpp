#include "Luma/XGraph/Validation/GraphCompiler.h"

#include <algorithm>
#include <chrono>
#include <unordered_map>
#include <unordered_set>

namespace Luma::XGraph {

namespace {

constexpr std::string_view kRerouteId = "xg.flow_and_execution.reroute";
constexpr std::string_view kCommentId = "xg.debug_logs_and_graph_profiler.comment_box";
constexpr std::string_view kFunctionEntryId = "xg.functions_macros_and_signals.function_entry";
constexpr std::string_view kFunctionReturnId = "xg.functions_macros_and_signals.function_return";
constexpr std::string_view kMacroEntryId = "xg.functions_macros_and_signals.macro_entry";
constexpr std::string_view kCallFunctionId = "xg.functions_macros_and_signals.call_function";
constexpr std::string_view kPureFunctionCallId = "xg.functions_macros_and_signals.pure_function_call";
constexpr std::string_view kGetVariableId = "xg.variables_literals_and_type_operations.get_variable";
constexpr std::string_view kSetVariableId = "xg.variables_literals_and_type_operations.set_variable";

bool IsStructural(std::string_view nodeTypeId) {
    return nodeTypeId == kRerouteId || nodeTypeId == kCommentId;
}

bool IsImpure(NodeKind kind) {
    return kind == NodeKind::Action || kind == NodeKind::Flow || kind == NodeKind::Latent;
}

std::string NodeLabel(const NodeInstance& node) {
    return node.displayTitle.empty() ? node.nodeTypeId : node.displayTitle;
}

// Reports one cycle per graph: enough to fix the problem without flooding the
// compile results with every rotation of the same loop.
void DetectCycle(const std::unordered_map<NodeId, std::vector<NodeId>>& edges,
                 const std::unordered_map<NodeId, std::string>& labels,
                 const std::vector<NodeId>& order, GraphId graphId, DiagnosticLog& diagnostics,
                 const char* code, std::string_view what) {
    std::unordered_map<NodeId, u8> color;  // 0 = unseen, 1 = on stack, 2 = done
    std::vector<NodeId> path;

    for (NodeId start : order) {
        if (color[start] != 0) continue;
        std::vector<std::pair<NodeId, usize>> stack;
        stack.emplace_back(start, 0);
        color[start] = 1;
        path.push_back(start);

        while (!stack.empty()) {
            auto& [node, next] = stack.back();
            const auto it = edges.find(node);
            if (it == edges.end() || next >= it->second.size()) {
                color[node] = 2;
                path.pop_back();
                stack.pop_back();
                continue;
            }

            const NodeId target = it->second[next++];
            const u8 state = color[target];
            if (state == 0) {
                color[target] = 1;
                path.push_back(target);
                stack.emplace_back(target, 0);
            } else if (state == 1) {
                std::string chain;
                const auto begin = std::find(path.begin(), path.end(), target);
                for (auto walk = begin; walk != path.end(); ++walk) {
                    chain += labels.at(*walk);
                    chain += " -> ";
                }
                chain += labels.at(target);
                diagnostics.Error(std::string(code),
                                  std::string(what) + ": " + chain,
                                  "Break the loop; use a for/while loop or a latent node instead.",
                                  graphId, node);
                return;
            }
        }
    }
}

struct BuildContext {
    const Graph& root;
    const NodeRegistry& registry;
    DiagnosticLog& diagnostics;
    CompiledProgram& program;
    const GraphCompiler::Options& options;
    std::unordered_set<GraphId> visitedGraphs;
};

void CompileGraph(const Graph& graph, BuildContext& build);

void CompileSubgraphs(const Graph& graph, BuildContext& build) {
    for (const auto& subgraph : graph.Subgraphs()) {
        if (subgraph) CompileGraph(*subgraph, build);
    }
}

void CompileGraph(const Graph& graph, BuildContext& build) {
    if (!build.visitedGraphs.insert(graph.Id()).second) {
        build.diagnostics.Error("XG_COMPILE_DUPLICATE_GRAPH",
                                "Graph id " + std::to_string(graph.Id()) + " appears twice.",
                                "Reopen and re-save the asset; graph ids must be unique.",
                                graph.Id());
        return;
    }

    CompiledGraph compiled;
    compiled.graphId = graph.Id();
    compiled.name = graph.Name();
    compiled.context = graph.Context();
    compiled.linkCount = graph.Links().size();

    // Pin lookup: a link must resolve to a real pin on a real node.
    struct PinOwner {
        NodeId nodeId = kInvalidNodeId;
        const PinInstance* pin = nullptr;
    };
    std::unordered_map<PinId, PinOwner> pins;
    std::unordered_map<NodeId, usize> nodeIndex;
    std::unordered_map<NodeId, std::string> labels;
    std::vector<NodeId> order;
    order.reserve(graph.Nodes().size());
    compiled.nodes.reserve(graph.Nodes().size());

    for (const auto& node : graph.Nodes()) {
        if (!node) continue;
        if (nodeIndex.contains(node->nodeId)) {
            build.diagnostics.Error("XG_COMPILE_DUPLICATE_NODE",
                                    "Node id " + std::to_string(node->nodeId) + " appears twice.",
                                    "Reopen and re-save the asset.", graph.Id(), node->nodeId);
            continue;
        }

        nodeIndex[node->nodeId] = compiled.nodes.size();
        order.push_back(node->nodeId);
        labels[node->nodeId] = NodeLabel(*node);

        CompiledNode cn;
        cn.nodeId = node->nodeId;
        cn.nodeTypeId = node->nodeTypeId;
        cn.structural = IsStructural(node->nodeTypeId);

        if (!cn.structural) {
            if (node->isUnresolved) {
                build.diagnostics.Error("XG_COMPILE_UNRESOLVED",
                                        "Unresolved node type '" + node->nodeTypeId + "'.",
                                        "Install the plugin that provides it or replace the node.",
                                        graph.Id(), node->nodeId);
            } else if (const NodeDefinition* def =
                           build.registry.FindNodeDefinition(node->nodeTypeId)) {
                cn.kind = def->kind;
                cn.availability = def->availability;
                cn.hasRuntimeBinding =
                    build.registry.FindRuntimeBinding(node->nodeTypeId) != nullptr;

                if (!HasContext(def->allowedContexts, graph.Context())) {
                    build.diagnostics.Error(
                        "XG_COMPILE_CONTEXT",
                        "Node '" + def->displayName + "' is not allowed in a " +
                            std::string(ToString(graph.Context())) + " graph.",
                        "Move the node to a compatible graph.", graph.Id(), node->nodeId);
                }

                if (def->isDeprecated) {
                    build.diagnostics.Warning(
                        "XG_COMPILE_DEPRECATED",
                        "Node '" + def->displayName + "' is deprecated.",
                        def->replacementNodeId.empty()
                            ? std::string()
                            : ("Replace it with " + def->replacementNodeId),
                        graph.Id(), node->nodeId);
                }

                if (!cn.hasRuntimeBinding) {
                    if (def->availability == ImplementationStatus::ApiPending) {
                        std::string deps;
                        for (usize i = 0; i < def->missingDependencies.size(); ++i) {
                            if (i > 0) deps += ", ";
                            deps += def->missingDependencies[i];
                        }
                        build.diagnostics.Error(
                            "XG_COMPILE_API_PENDING",
                            "Node '" + def->displayName + "' needs an engine subsystem that is " +
                                "not available" + (deps.empty() ? std::string() : (": " + deps)) + ".",
                            "Remove the node or wait for the subsystem to land.",
                            graph.Id(), node->nodeId);
                    } else if (IsImpure(def->kind) && build.options.requireRuntimeBindings) {
                        build.diagnostics.Error(
                            "XG_COMPILE_NO_BINDING",
                            "Node '" + def->displayName + "' has no runtime handler.",
                            "The node can be authored but not executed; bind it or replace it.",
                            graph.Id(), node->nodeId);
                    } else if (def->kind == NodeKind::Pure) {
                        build.diagnostics.Warning(
                            "XG_COMPILE_PURE_UNBOUND",
                            "Pure node '" + def->displayName +
                                "' has no runtime handler; it evaluates to its default value.",
                            {}, graph.Id(), node->nodeId);
                    }
                }
            } else {
                build.diagnostics.Error("XG_COMPILE_MISSING_DEF",
                                        "Missing node definition for '" + node->nodeTypeId + "'.",
                                        "Install the providing plugin.", graph.Id(), node->nodeId);
            }
        }

        for (const auto& pin : node->inputs) pins[pin.pinId] = {node->nodeId, &pin};
        for (const auto& pin : node->outputs) pins[pin.pinId] = {node->nodeId, &pin};
        compiled.nodes.push_back(std::move(cn));
    }

    // Resolve links into exec and data edges.
    std::unordered_map<NodeId, std::vector<NodeId>> execEdges;
    std::unordered_map<NodeId, std::vector<NodeId>> dataEdges;
    for (const auto& link : graph.Links()) {
        const auto fromIt = pins.find(link.fromPinId);
        const auto toIt = pins.find(link.toPinId);
        if (fromIt == pins.end() || toIt == pins.end()) {
            build.diagnostics.Error("XG_COMPILE_BAD_LINK",
                                    "Link " + std::to_string(link.linkId) +
                                        " references a pin that no longer exists.",
                                    "Delete and re-create the wire.",
                                    graph.Id(), link.fromNodeId);
            continue;
        }

        const PinInstance& fromPin = *fromIt->second.pin;
        const PinInstance& toPin = *toIt->second.pin;
        if (fromPin.direction != PinDirection::Output ||
            toPin.direction != PinDirection::Input || fromPin.isExec != toPin.isExec) {
            build.diagnostics.Error("XG_COMPILE_BAD_LINK",
                                    "Link " + std::to_string(link.linkId) +
                                        " connects incompatible pins.",
                                    "Delete and re-create the wire.",
                                    graph.Id(), fromIt->second.nodeId);
            continue;
        }

        const NodeId fromNode = fromIt->second.nodeId;
        const NodeId toNode = toIt->second.nodeId;
        if (fromPin.isExec) {
            execEdges[fromNode].push_back(toNode);
            auto indexIt = nodeIndex.find(fromNode);
            if (indexIt != nodeIndex.end()) {
                compiled.nodes[indexIt->second].execTargets[fromPin.name].push_back(toNode);
            }
        } else {
            dataEdges[fromNode].push_back(toNode);
        }
    }

    // Entry points: events and function/macro entries, plus standalone nodes
    // with an exec output and no exec input.
    std::unordered_map<NodeId, bool> hasExecInput;
    for (const auto& node : graph.Nodes()) {
        if (!node) continue;
        bool execIn = false;
        bool execOut = false;
        for (const auto& pin : node->inputs) execIn = execIn || pin.isExec;
        for (const auto& pin : node->outputs) execOut = execOut || pin.isExec;
        hasExecInput[node->nodeId] = execIn;

        if (IsStructural(node->nodeTypeId)) continue;
        const NodeDefinition* def = build.registry.FindNodeDefinition(node->nodeTypeId);
        const bool isEvent = def && def->kind == NodeKind::Event;
        const bool isEntryNode =
            node->nodeTypeId == kFunctionEntryId || node->nodeTypeId == kMacroEntryId;
        if (isEvent || isEntryNode || (execOut && !execIn)) {
            compiled.entries.push_back(node->nodeId);
        }
    }

    // Exec reachability from the entry points.
    {
        std::unordered_map<NodeId, bool> reachable;
        std::vector<NodeId> queue = compiled.entries;
        for (NodeId id : queue) reachable[id] = true;
        for (usize head = 0; head < queue.size(); ++head) {
            const NodeId current = queue[head];
            const auto it = execEdges.find(current);
            if (it == execEdges.end()) continue;
            for (NodeId next : it->second) {
                if (!reachable[next]) {
                    reachable[next] = true;
                    queue.push_back(next);
                }
            }
        }

        for (auto& node : compiled.nodes) {
            node.reachable = reachable[node.nodeId];
            if (!node.structural && hasExecInput[node.nodeId] && !node.reachable) {
                compiled.unreachable.push_back(node.nodeId);
                if (build.options.reportUnreachable) {
                    build.diagnostics.Warning(
                        "XG_COMPILE_UNREACHABLE",
                        "Node '" + labels[node.nodeId] +
                            "' is not connected to an execution chain.",
                        "Wire it after an event, or delete it.",
                        graph.Id(), node.nodeId);
                }
            }
        }
    }

    DetectCycle(execEdges, labels, order, graph.Id(), build.diagnostics,
                "XG_COMPILE_EXEC_CYCLE", "Execution cycle");
    DetectCycle(dataEdges, labels, order, graph.Id(), build.diagnostics,
                "XG_COMPILE_DATA_CYCLE", "Data cycle");

    // Semantic checks that need the whole graph.
    std::unordered_set<std::string> writtenSymbols;
    for (const auto& node : graph.Nodes()) {
        if (!node || node->nodeTypeId != kSetVariableId) continue;
        if (const SerialValue* symbol = node->GetProperty("symbol"); symbol && !symbol->IsNull()) {
            writtenSymbols.insert(symbol->AsString());
        }
    }

    const GraphFunction* owningFunction = nullptr;
    if (graph.Context() == GraphContextKind::FunctionGraph) {
        for (const auto& fn : build.root.Functions()) {
            if (fn.subgraphId == graph.Id()) {
                owningFunction = &fn;
                break;
            }
        }
    }

    for (const auto& node : graph.Nodes()) {
        if (!node || IsStructural(node->nodeTypeId)) continue;

        if (node->nodeTypeId == kGetVariableId || node->nodeTypeId == kSetVariableId) {
            const SerialValue* symbol = node->GetProperty("symbol");
            const std::string name = symbol ? symbol->AsString() : std::string();
            if (name.empty() || !build.options.reportUnknownVariables) continue;

            bool declared = graph.FindVariableByName(name) != nullptr;
            if (!declared && owningFunction) {
                for (const auto& param : owningFunction->inputs) {
                    if (param.name == name) declared = true;
                }
                for (const auto& param : owningFunction->outputs) {
                    if (param.name == name) declared = true;
                }
            }
            if (!declared) declared = writtenSymbols.contains(name);
            if (!declared) {
                build.diagnostics.Warning(
                    "XG_COMPILE_UNKNOWN_VARIABLE",
                    "Variable '" + name + "' is not declared in this graph.",
                    "Add it in My Blueprint, or set it before reading it.",
                    graph.Id(), node->nodeId);
            } else if (node->nodeTypeId == kSetVariableId) {
                if (const GraphVariable* variable = graph.FindVariableByName(name);
                    variable && variable->isReadOnly) {
                    build.diagnostics.Warning(
                        "XG_COMPILE_READ_ONLY_VARIABLE",
                        "Variable '" + name + "' is read-only.",
                        "Remove the read-only flag to assign it.",
                        graph.Id(), node->nodeId);
                }
            }
            continue;
        }

        if (node->nodeTypeId == kCallFunctionId ||
            node->nodeTypeId == kPureFunctionCallId) {
            const SerialValue* target = node->GetProperty("function");
            const std::string name = target ? target->AsString() : std::string();
            if (name.empty()) continue;
            const bool known = graph.FindFunctionByName(name) != nullptr ||
                               graph.FindSubgraphByName(name) != nullptr;
            if (!known) {
                build.diagnostics.Error(
                    "XG_COMPILE_MISSING_FUNCTION",
                    "Function '" + name + "' does not exist in this graph.",
                    "Create it in My Blueprint or pick another function.",
                    graph.Id(), node->nodeId);
            }
        }
    }

    // Declared functions and their bodies.
    for (const auto& fn : graph.Functions()) {
        const Graph* body = nullptr;
        if (fn.subgraphId != kInvalidGraphId) body = graph.FindSubgraph(fn.subgraphId);
        if (!body) body = graph.FindSubgraphByName(fn.name);
        if (!body) {
            build.diagnostics.Error("XG_COMPILE_FUNCTION_NO_BODY",
                                    "Function '" + fn.name + "' has no graph body.",
                                    "Open the function and add its entry/return nodes.",
                                    graph.Id());
            continue;
        }

        bool hasEntry = false;
        bool hasReturn = false;
        bool hasImpure = false;
        for (const auto& node : body->Nodes()) {
            if (!node) continue;
            if (node->nodeTypeId == kFunctionEntryId) hasEntry = true;
            if (node->nodeTypeId == kFunctionReturnId) hasReturn = true;
            const NodeDefinition* def = build.registry.FindNodeDefinition(node->nodeTypeId);
            if (def && IsImpure(def->kind)) hasImpure = true;
        }
        if (!hasEntry && hasImpure) {
            build.diagnostics.Error("XG_COMPILE_FUNCTION_NO_ENTRY",
                                    "Function '" + fn.name + "' has logic but no function entry.",
                                    "Add a Function Entry node to the body.",
                                    body->Id());
        }
        if (!fn.outputs.empty() && !hasReturn) {
            build.diagnostics.Warning("XG_COMPILE_FUNCTION_NO_RETURN",
                                      "Function '" + fn.name + "' declares outputs but has no "
                                      "function return node.",
                                      "Add a Function Return node to the body.", body->Id());
        }
    }

    build.program.graphCount += 1;
    build.program.nodeCount += compiled.nodes.size();
    build.program.linkCount += compiled.linkCount;
    build.program.entryCount += compiled.entries.size();
    for (const auto& node : compiled.nodes) {
        if (node.hasRuntimeBinding) ++build.program.boundNodeCount;
        if (node.availability == ImplementationStatus::ApiPending && !node.hasRuntimeBinding) {
            ++build.program.apiPendingNodeCount;
        }
    }

    build.program.graphs.push_back(std::move(compiled));
    CompileSubgraphs(graph, build);
}

}  // namespace

const CompiledNode* CompiledGraph::FindNode(NodeId id) const noexcept {
    for (const auto& node : nodes) {
        if (node.nodeId == id) return &node;
    }
    return nullptr;
}

const CompiledGraph* CompiledProgram::FindGraph(GraphId id) const noexcept {
    for (const auto& graph : graphs) {
        if (graph.graphId == id) return &graph;
    }
    return nullptr;
}

const CompiledNode* CompiledProgram::FindNode(GraphId graph, NodeId node) const noexcept {
    const CompiledGraph* compiled = FindGraph(graph);
    return compiled ? compiled->FindNode(node) : nullptr;
}

bool GraphCompiler::Compile(const Graph& root, const NodeRegistry& registry,
                            DiagnosticLog& diagnostics, CompiledProgram* program,
                            const Options& options) {
    const auto start = std::chrono::steady_clock::now();
    const usize errorsBefore = diagnostics.Count(DiagnosticSeverity::Error) +
                               diagnostics.Count(DiagnosticSeverity::Fatal);

    CompiledProgram scratch;
    CompiledProgram& out = program ? *program : scratch;
    out = CompiledProgram{};

    BuildContext build{root, registry, diagnostics, out, options, {}};
    CompileGraph(root, build);

    const usize errorsAfter = diagnostics.Count(DiagnosticSeverity::Error) +
                              diagnostics.Count(DiagnosticSeverity::Fatal);
    out.succeeded = errorsAfter == errorsBefore;
    out.compileMilliseconds =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    return out.succeeded;
}

}  // namespace Luma::XGraph
