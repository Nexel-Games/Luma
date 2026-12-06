// Tests for XGraph::GraphCompiler: entry discovery, exec routing, missing
// definitions, unbound impure nodes, cycles, unreachable chains, variable and
// function validation, and flattening of function subgraphs.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <string>
#include <string_view>

#include "Luma/Serialization/SerialValue.h"
#include "Luma/XGraph/Core/XGraphRegistry.h"
#include "Luma/XGraph/Graph/XGraph.h"
#include "Luma/XGraph/Validation/GraphCompiler.h"

using namespace Luma;
using namespace Luma::XGraph;

namespace {

constexpr const char* kBeginPlay = "xg.lifecycle_and_engine_events.begin_play";
constexpr const char* kPrintString = "xg.debug_logs_and_graph_profiler.print_string";
constexpr const char* kCallFunction = "xg.functions_macros_and_signals.call_function";
constexpr const char* kGetVariable = "xg.variables_literals_and_type_operations.get_variable";
constexpr const char* kFunctionEntry = "xg.functions_macros_and_signals.function_entry";
constexpr const char* kReroute = "xg.flow_and_execution.reroute";
constexpr const char* kComment = "xg.debug_logs_and_graph_profiler.comment_box";

bool HasCode(const DiagnosticLog& log, std::string_view code) {
    return std::any_of(log.Items().begin(), log.Items().end(),
                       [&](const Diagnostic& d) { return d.code == code; });
}

bool HasError(const DiagnosticLog& log) {
    return log.Count(DiagnosticSeverity::Error) + log.Count(DiagnosticSeverity::Fatal) > 0;
}

}  // namespace

TEST_CASE("XGraph compiler resolves event entries and exec routing", "[xgraph][compiler]") {
    const NodeRegistry& registry = NodeRegistry::Default();
    Graph graph(1, "TestGraph");

    NodeInstance* begin = graph.AddNode(registry, kBeginPlay);
    NodeInstance* print = graph.AddNode(registry, kPrintString);
    REQUIRE(begin != nullptr);
    REQUIRE(print != nullptr);
    REQUIRE(graph.ConnectByNodePin(begin->nodeId, "Triggered", print->nodeId, "In"));

    DiagnosticLog diagnostics;
    CompiledProgram program;
    const bool ok = GraphCompiler::Compile(graph, registry, diagnostics, &program);

    INFO(diagnostics.FormatAll());
    REQUIRE(ok);
    REQUIRE_FALSE(HasError(diagnostics));
    REQUIRE(program.succeeded);
    REQUIRE(program.graphCount == 1);
    REQUIRE(program.nodeCount == 2);
    REQUIRE(program.linkCount == 1);
    REQUIRE(program.entryCount == 1);

    const CompiledGraph* compiled = program.FindGraph(graph.Id());
    REQUIRE(compiled != nullptr);
    REQUIRE(compiled->entries.size() == 1);
    REQUIRE(compiled->entries[0] == begin->nodeId);

    const CompiledNode* beginNode = compiled->FindNode(begin->nodeId);
    REQUIRE(beginNode != nullptr);
    REQUIRE(beginNode->reachable);
    REQUIRE(beginNode->execTargets.count("Triggered") == 1);
    REQUIRE(beginNode->execTargets.at("Triggered").size() == 1);
    REQUIRE(beginNode->execTargets.at("Triggered")[0] == print->nodeId);

    const CompiledNode* printNode = compiled->FindNode(print->nodeId);
    REQUIRE(printNode != nullptr);
    REQUIRE(printNode->reachable);
    REQUIRE(printNode->hasRuntimeBinding);
}

TEST_CASE("XGraph compiler rejects missing definitions and unbound impure nodes",
          "[xgraph][compiler]") {
    const NodeRegistry& registry = NodeRegistry::Default();

    SECTION("missing node definition") {
        Graph graph(2, "MissingDef");
        REQUIRE(graph.AddNode(registry, "xg.test.does_not_exist") != nullptr);

        DiagnosticLog diagnostics;
        CompiledProgram program;
        REQUIRE_FALSE(GraphCompiler::Compile(graph, registry, diagnostics, &program));
        REQUIRE(HasCode(diagnostics, "XG_COMPILE_UNRESOLVED"));
        REQUIRE_FALSE(program.succeeded);
    }

    SECTION("impure node without a runtime handler") {
        // Find a catalog Action that has no native handler and is not declared
        // API-pending: the compiler must reject it as unexecutable.
        const NodeDefinition* unbound = nullptr;
        for (const NodeDefinition* definition : registry.GetNodeDefinitions()) {
            if (definition->kind != NodeKind::Action) continue;
            if (definition->availability == ImplementationStatus::ApiPending) continue;
            if (registry.FindRuntimeBinding(definition->nodeTypeId) != nullptr) continue;
            unbound = definition;
            break;
        }
        REQUIRE(unbound != nullptr);

        Graph graph(3, "UnboundAction");
        NodeInstance* node = graph.AddNode(registry, unbound->nodeTypeId);
        REQUIRE(node != nullptr);

        DiagnosticLog diagnostics;
        CompiledProgram program;
        GraphCompiler::Options options;
        options.reportUnreachable = false;
        REQUIRE_FALSE(GraphCompiler::Compile(graph, registry, diagnostics, &program, options));
        REQUIRE(HasCode(diagnostics, "XG_COMPILE_NO_BINDING"));
    }
}

TEST_CASE("XGraph compiler detects execution cycles", "[xgraph][compiler]") {
    const NodeRegistry& registry = NodeRegistry::Default();

    Graph graph(4, "ExecCycle");
    NodeInstance* begin = graph.AddNode(registry, kBeginPlay);
    NodeInstance* first = graph.AddNode(registry, kPrintString);
    NodeInstance* second = graph.AddNode(registry, kPrintString);
    REQUIRE(graph.ConnectByNodePin(begin->nodeId, "Triggered", first->nodeId, "In"));
    REQUIRE(graph.ConnectByNodePin(first->nodeId, "Then", second->nodeId, "In"));
    REQUIRE(graph.ConnectByNodePin(second->nodeId, "Then", first->nodeId, "In"));

    DiagnosticLog diagnostics;
    CompiledProgram program;
    REQUIRE_FALSE(GraphCompiler::Compile(graph, registry, diagnostics, &program));
    REQUIRE(HasCode(diagnostics, "XG_COMPILE_EXEC_CYCLE"));
}

TEST_CASE("XGraph compiler reports unreachable nodes and accepts structural nodes",
          "[xgraph][compiler]") {
    const NodeRegistry& registry = NodeRegistry::Default();

    SECTION("orphaned exec chain warns") {
        Graph graph(6, "Unreachable");
        NodeInstance* begin = graph.AddNode(registry, kBeginPlay);
        REQUIRE(begin != nullptr);
        REQUIRE(graph.AddNode(registry, kPrintString) != nullptr);

        DiagnosticLog diagnostics;
        CompiledProgram program;
        REQUIRE(GraphCompiler::Compile(graph, registry, diagnostics, &program));
        REQUIRE(HasCode(diagnostics, "XG_COMPILE_UNREACHABLE"));
        const CompiledGraph* compiled = program.FindGraph(graph.Id());
        REQUIRE(compiled != nullptr);
        REQUIRE(compiled->unreachable.size() == 1);
    }

    SECTION("reroute and comment are structural") {
        Graph graph(7, "Structural");
        (void)graph.AddNode(registry, kReroute);
        (void)graph.AddNode(registry, kComment);

        DiagnosticLog diagnostics;
        CompiledProgram program;
        REQUIRE(GraphCompiler::Compile(graph, registry, diagnostics, &program));
        REQUIRE_FALSE(HasError(diagnostics));
        const CompiledGraph* compiled = program.FindGraph(graph.Id());
        REQUIRE(compiled != nullptr);
        REQUIRE(compiled->nodes.size() == 2);
        REQUIRE(compiled->entries.empty());
        for (const auto& node : compiled->nodes) REQUIRE(node.structural);
    }
}

TEST_CASE("XGraph compiler validates variables and function calls", "[xgraph][compiler]") {
    const NodeRegistry& registry = NodeRegistry::Default();

    SECTION("unknown variable warns until declared") {
        Graph graph(8, "Variables");
        NodeInstance* get = graph.AddNode(registry, kGetVariable);
        REQUIRE(get != nullptr);
        get->SetProperty("symbol", SerialValue("Health"));

        DiagnosticLog diagnostics;
        REQUIRE(GraphCompiler::Compile(graph, registry, diagnostics, nullptr));
        REQUIRE(HasCode(diagnostics, "XG_COMPILE_UNKNOWN_VARIABLE"));

        graph.AddVariable("Health", "Float", SerialValue(100.0));
        diagnostics.Clear();
        REQUIRE(GraphCompiler::Compile(graph, registry, diagnostics, nullptr));
        REQUIRE_FALSE(HasCode(diagnostics, "XG_COMPILE_UNKNOWN_VARIABLE"));
    }

    SECTION("call to an undeclared function fails") {
        Graph graph(9, "Calls");
        NodeInstance* call = graph.AddNode(registry, kCallFunction);
        REQUIRE(call != nullptr);
        call->SetProperty("function", SerialValue("MissingFunction"));

        DiagnosticLog diagnostics;
        REQUIRE_FALSE(GraphCompiler::Compile(graph, registry, diagnostics, nullptr));
        REQUIRE(HasCode(diagnostics, "XG_COMPILE_MISSING_FUNCTION"));
    }

    SECTION("function without a body fails") {
        Graph graph(10, "Orphans");
        GraphFunction& function = graph.AddFunction("Original", false);
        function.name = "Orphan";
        function.subgraphId = kInvalidGraphId;

        DiagnosticLog diagnostics;
        REQUIRE_FALSE(GraphCompiler::Compile(graph, registry, diagnostics, nullptr));
        REQUIRE(HasCode(diagnostics, "XG_COMPILE_FUNCTION_NO_BODY"));
    }
}

TEST_CASE("XGraph compiler flattens function subgraphs", "[xgraph][compiler]") {
    const NodeRegistry& registry = NodeRegistry::Default();
    Graph graph(11, "Functions");

    GraphFunction& function = graph.AddFunction("DoThing", false);
    Graph* body = graph.FindSubgraph(function.subgraphId);
    REQUIRE(body != nullptr);
    NodeInstance* entry = body->AddNode(registry, kFunctionEntry);
    REQUIRE(entry != nullptr);

    DiagnosticLog diagnostics;
    CompiledProgram program;
    REQUIRE(GraphCompiler::Compile(graph, registry, diagnostics, &program));
    REQUIRE(program.graphCount == 2);

    const CompiledGraph* compiledBody = program.FindGraph(body->Id());
    REQUIRE(compiledBody != nullptr);
    REQUIRE(compiledBody->context == GraphContextKind::FunctionGraph);
    REQUIRE(compiledBody->entries.size() == 1);
    REQUIRE(compiledBody->entries[0] == entry->nodeId);
}
