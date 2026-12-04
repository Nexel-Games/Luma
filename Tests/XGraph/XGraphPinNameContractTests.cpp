// Every pure math / transform node must fill every output pin its definition
// declares. A binding that writes a differently-spelled pin leaves the declared
// one null at runtime, which silently breaks any graph wired to it: the value
// never reaches the linked pin and the graph just does nothing (this shipped in
// Sin / Cos / Divide / Power / Make Vector3 / Get Actor Location).
//
// The families covered here are deterministic and need no scene, ApiContext or
// delegate, so "declared pin but no value" is unambiguously a binding bug.
// Nodes whose outputs are conditional on a lookup or a scene happen are covered
// by their own tests instead.

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "Luma/Core/Types.h"
#include "Luma/XGraph/Core/XGraphRegistry.h"
#include "Luma/XGraph/Graph/XGraph.h"
#include "Luma/XGraph/Runtime/ExecutionContext.h"

using namespace Luma::XGraph;

namespace {

// Categories whose nodes are pure value maths and can be exercised with
// nothing but their pin defaults.
constexpr const char* kPureCategories[] = {
    "Scalar math and trigonometry",
    "Vectors, rotations and transforms",
    "Boolean comparison and conversions",
};

bool IsPureCategory(std::string_view category) {
    for (const char* candidate : kPureCategories) {
        if (category == candidate) return true;
    }
    return false;
}

}  // namespace

TEST_CASE("XGraph math bindings fill every declared output pin", "[xgraph][registry][pins]") {
    const NodeRegistry& registry = NodeRegistry::Default();
    Graph graph(1, "PinContract", GraphContextKind::GameplayEventGraph);
    GraphRuntimeState state;
    ExecutionContext ctx(graph, state, nullptr);  // pure nodes need no scene

    std::vector<std::string> failures;
    Luma::usize checked = 0;
    for (const NodeDefinition* def : registry.GetNodeDefinitions()) {
        if (!registry.FindRuntimeBinding(def->nodeTypeId)) continue;
        if (!IsPureCategory(def->category)) continue;

        NodeInstance* node = graph.AddNode(registry, def->nodeTypeId);
        REQUIRE(node != nullptr);

        std::unordered_map<std::string, RuntimeValue> inputs;
        for (const PinInstance& pin : node->inputs) {
            if (!pin.isExec) {
                inputs[pin.name] = RuntimeValue::FromSerialValue(pin.defaultValue, pin.EffectiveTypeId());
            }
        }
        std::unordered_map<std::string, RuntimeValue> outputs;
        const NodeExecuteFn* fn = registry.FindRuntimeBinding(def->nodeTypeId);
        NodeExecutionResult result = (*fn)(ctx, *node, inputs, outputs);
        if (!result.succeeded) continue;  // division by zero etc.: no pins expected
        if (outputs.empty()) continue;     // nothing produced: not a pin contract node
        ++checked;

        for (const PinDefinition& pin : def->outputPins) {
            if (pin.isExec || pin.isVariadic) continue;  // exec flow comes from the result
            if (!outputs.contains(pin.name)) {
                failures.push_back(def->nodeTypeId + "." + pin.name);
            }
        }
    }

    for (const std::string& failure : failures) {
        UNSCOPED_INFO("declared pin never written: " << failure);
    }
    CHECK(failures.empty());
    CHECK(checked > 40);  // the registry really was populated and scanned
}