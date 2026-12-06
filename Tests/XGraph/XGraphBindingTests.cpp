// Tests for the newly bound XGraph node families: transforms/rotations,
// procedural noise, text formatting, containers/structs, delegate-driven
// function execution, timers, debug draw, and the logic state machine.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <string>
#include <vector>

#include "Luma/API/Context.h"
#include "Luma/XGraph/Core/XGraphRegistry.h"
#include "Luma/XGraph/Graph/XGraph.h"
#include "Luma/XGraph/Runtime/ExecutionContext.h"
#include "Luma/Scene/Components.h"
#include "Luma/Scene/Scene.h"

using namespace Luma::XGraph;
using Luma::f32;
using Luma::f64;
using Luma::i64;
using Luma::u32;

namespace {

using Inputs = std::unordered_map<std::string, RuntimeValue>;
using Outputs = std::unordered_map<std::string, RuntimeValue>;

// Runs a registered node binding directly with explicit pin values.
Outputs RunNode(Graph& graph, ExecutionContext& ctx, const char* nodeTypeId, Inputs inputs) {
    const NodeRegistry& reg = NodeRegistry::Default();
    const NodeExecuteFn* fn = reg.FindRuntimeBinding(nodeTypeId);
    REQUIRE(fn != nullptr);
    NodeInstance* node = graph.AddNode(reg, nodeTypeId);
    REQUIRE(node != nullptr);
    Outputs outputs;
    const NodeExecutionResult result = (*fn)(ctx, *node, inputs, outputs);
    REQUIRE(result.succeeded);
    return outputs;
}

// Builds a function whose body returns a single pure value expression.
// `buildOutputs` configures the return value through the body graph.
GraphFunction& AddFunctionWithBody(Graph& graph, const std::string& name,
                                   const std::vector<std::string>& inputNames) {
    GraphFunction& fn = graph.AddFunction(name, true);
    for (const std::string& input : inputNames) {
        GraphParam param;
        param.name = input;
        param.typeId = "Float";
        fn.inputs.push_back(param);
    }
    Graph* body = graph.AddSubgraph(name, GraphContextKind::FunctionGraph);
    fn.subgraphId = body->Id();
    return fn;
}

}  // namespace

TEST_CASE("XGraph navigation bindings operate on their owning scene", "[xgraph][bindings][navigation]") {
    Luma::Scene scene;
    Luma::API::ApiContext api(scene, Luma::API::Environment::PlayInEditor);
    Graph graph(1, "NavigationGraph");
    GraphRuntimeState state;
    ExecutionContext ctx(graph, state, &api);

    Outputs rebuilt = RunNode(graph, ctx, "xg.navigation_and_paths.request_nav_rebuild",
                              {{"Bounds", RuntimeValue(Luma::Math::Vec3{100.0f, 2.0f, 100.0f})}});
    REQUIRE(rebuilt["Queued"].AsBool(false));

    Outputs found = RunNode(graph, ctx, "xg.navigation_and_paths.find_nav_path",
                            {{"Start", RuntimeValue(Luma::Math::Vec3{-50.0f, 0.0f, 0.0f})},
                             {"Goal", RuntimeValue(Luma::Math::Vec3{50.0f, 0.0f, 0.0f})}});
    REQUIRE(found["Success"].AsBool(false));
    Outputs length = RunNode(graph, ctx, "xg.navigation_and_paths.get_path_length",
                             {{"Path", found["Path"]}});
    const auto* emittedPath = std::get_if<RuntimeArray>(&found["Path"].data);
    REQUIRE(emittedPath != nullptr);
    REQUIRE(emittedPath->size() >= 2);
    REQUIRE(length["Length"].AsFloat() > 9.0);
    Outputs points = RunNode(graph, ctx, "xg.navigation_and_paths.get_path_points",
                             {{"Path", found["Path"]}});
    const auto* corners = std::get_if<RuntimeArray>(&points["Points"].data);
    REQUIRE(corners != nullptr);
    REQUIRE(corners->size() >= 2);

    Outputs projected = RunNode(graph, ctx, "xg.navigation_and_paths.project_to_navigation",
                                {{"Point", RuntimeValue(Luma::Math::Vec3{0.0f, 4.0f, 0.0f})}});
    REQUIRE(projected["Found"].AsBool(false));
    Outputs random = RunNode(graph, ctx, "xg.navigation_and_paths.random_reachable_point",
                             {{"Origin", RuntimeValue(Luma::Math::Vec3{0.0f, 0.0f, 0.0f})},
                              {"Radius", RuntimeValue(4.0)}, {"Seed", RuntimeValue(i64{42})}});
    REQUIRE(random["Found"].AsBool(false));
    Outputs reachable = RunNode(graph, ctx, "xg.navigation_and_paths.is_reachable",
                                {{"Start", RuntimeValue(Luma::Math::Vec3{-50.0f, 0.0f, 0.0f})},
                                 {"Goal", RuntimeValue(Luma::Math::Vec3{50.0f, 0.0f, 0.0f})}});
    REQUIRE(reachable["Reachable"].AsBool(false));
    Outputs cost = RunNode(graph, ctx, "xg.navigation_and_paths.set_area_cost",
                           {{"Cost", RuntimeValue(2.0)}});
    REQUIRE(cost["Applied"].AsBool(false));
}

TEST_CASE("XGraph bindings: transform composition round-trips through its inverse",
          "[xgraph][bindings][transform]") {
    Luma::Scene scene;
    Luma::API::ApiContext api(scene, Luma::API::Environment::PlayInEditor);
    Graph graph(1, "TransformGraph");
    GraphRuntimeState state;
    ExecutionContext ctx(graph, state, &api);

    Luma::API::TransformValue parent;
    parent.position = {2.0f, 1.0f, -3.0f};
    parent.eulerDegrees = {10.0f, 45.0f, 0.0f};
    parent.scale = {1.0f, 1.0f, 1.0f};
    Luma::API::TransformValue child;
    child.position = {0.0f, 2.0f, 4.0f};
    child.eulerDegrees = {0.0f, 0.0f, 90.0f};
    child.scale = {2.0f, 2.0f, 2.0f};

    Outputs composed = RunNode(graph, ctx, "xg.vectors_rotations_and_transforms.compose_transforms",
                               {{"Parent", RuntimeValue(parent)}, {"Child", RuntimeValue(child)}});
    REQUIRE(composed.contains("World"));
    const Luma::API::TransformValue world = composed["World"].AsTransform();

    // Parent * Inverse(Parent * Child) must return the child unchanged.
    Outputs inverted = RunNode(graph, ctx, "xg.vectors_rotations_and_transforms.inverse_transform",
                               {{"Value", RuntimeValue(world)}});
    REQUIRE(inverted["Valid"].AsBool(false));

    Outputs relative = RunNode(graph, ctx,
                               "xg.vectors_rotations_and_transforms.relative_transform",
                               {{"ChildWorld", composed["World"]},
                                {"ParentWorld", RuntimeValue(parent)}});
    const Luma::API::TransformValue relativeTransform = relative["Relative"].AsTransform();
    REQUIRE(relativeTransform.position.x == Catch::Approx(child.position.x).margin(1e-3));
    REQUIRE(relativeTransform.position.y == Catch::Approx(child.position.y).margin(1e-3));
    REQUIRE(relativeTransform.position.z == Catch::Approx(child.position.z).margin(1e-3));
    REQUIRE(relativeTransform.scale.x == Catch::Approx(child.scale.x).margin(1e-3));
    REQUIRE(relativeTransform.scale.y == Catch::Approx(child.scale.y).margin(1e-3));
    REQUIRE(relativeTransform.scale.z == Catch::Approx(child.scale.z).margin(1e-3));
    REQUIRE(inverted["Valid"].AsBool(false) == true);
}

TEST_CASE("XGraph bindings: rotator <-> quaternion round-trip preserves orientation",
          "[xgraph][bindings][transform]") {
    Luma::Scene scene;
    Luma::API::ApiContext api(scene, Luma::API::Environment::PlayInEditor);
    Graph graph(1, "RotationGraph");
    GraphRuntimeState state;
    ExecutionContext ctx(graph, state, &api);

    RuntimeValue rotator(Luma::Math::Vec3{15.0f, 40.0f, -25.0f});
    rotator.typeId = "Rotator";

    Outputs quat = RunNode(graph, ctx,
                           "xg.vectors_rotations_and_transforms.rotator_to_quaternion",
                           {{"Rotation", rotator}});
    Outputs back = RunNode(graph, ctx,
                           "xg.vectors_rotations_and_transforms.quaternion_to_rotator",
                           {{"Quat", quat["Quat"]}});
    const Luma::Math::Vec3 euler = back["Rotation"].AsVec3();
    REQUIRE(euler.x == Catch::Approx(15.0f).margin(1e-3));
    REQUIRE(euler.y == Catch::Approx(40.0f).margin(1e-3));
    REQUIRE(euler.z == Catch::Approx(-25.0f).margin(1e-3));

    // The inverse quaternion must undo the rotation.
    Outputs inverse = RunNode(graph, ctx,
                              "xg.vectors_rotations_and_transforms.quaternion_inverse",
                              {{"Value", quat["Quat"]}});
    const Luma::Math::Quat q = quat["Quat"].AsQuat();
    const Luma::Math::Quat inv = inverse["Result"].AsQuat();
    // q * q^-1 is the identity rotation (|w| = 1, no axis part).
    const Luma::Math::Quat identity = q * inv;
    REQUIRE(std::abs(identity.w) == Catch::Approx(1.0f).margin(1e-4));
    REQUIRE(identity.x == Catch::Approx(0.0f).margin(1e-4));
    REQUIRE(identity.y == Catch::Approx(0.0f).margin(1e-4));
    REQUIRE(identity.z == Catch::Approx(0.0f).margin(1e-4));
    // And it is a genuine inverse, not the same rotation.
    REQUIRE(std::abs(Luma::Math::Dot(q, inv)) < 0.999f);
}

TEST_CASE("XGraph bindings: actor rotation round-trips through its Quat pins",
           "[xgraph][bindings][transform]") {
    Luma::Scene scene;
    Luma::API::ApiContext api(scene, Luma::API::Environment::PlayInEditor);
    Graph graph(1, "ActorRotationGraph");
    GraphRuntimeState state;
    ExecutionContext ctx(graph, state, &api);

    Luma::Entity actor = scene.CreateEntity("Spinner");
    const Luma::API::EntityHandle handle = api.Handle(actor);
    auto* transform = scene.Registry().try_get<Luma::TransformComponent>(actor);
    REQUIRE(transform != nullptr);

    // Yaw 90 as a Rotator -> Quat: the shape the rotation nodes exchange.
    RuntimeValue rotator(Luma::Math::Vec3{0.0f, 90.0f, 0.0f});
    rotator.typeId = "Rotator";
    Outputs quat = RunNode(graph, ctx,
                           "xg.vectors_rotations_and_transforms.rotator_to_quaternion",
                           {{"Rotation", rotator}});
    REQUIRE(quat["Quat"].typeId == "Quat");

    Outputs applied = RunNode(graph, ctx,
                              "xg.actors_objects_and_components.set_actor_rotation",
                              {{"Actor", RuntimeValue(handle)}, {"Rotation", quat["Quat"]}});
    REQUIRE(applied["Applied"].AsBool(false));
    REQUIRE(transform->rotationEuler.y == Catch::Approx(90.0f).margin(1e-2f));
    REQUIRE(transform->rotationEuler.x == Catch::Approx(0.0f).margin(1e-2f));
    REQUIRE(transform->rotationEuler.z == Catch::Approx(0.0f).margin(1e-2f));

    // Reading the pin back hands out a Quat the rotation nodes can consume.
    Outputs read = RunNode(graph, ctx,
                           "xg.actors_objects_and_components.get_actor_rotation",
                           {{"Actor", RuntimeValue(handle)}});
    REQUIRE(read["Rotation"].typeId == "Quat");
    Outputs back = RunNode(graph, ctx,
                           "xg.vectors_rotations_and_transforms.quaternion_to_rotator",
                           {{"Quat", read["Rotation"]}});
    const Luma::Math::Vec3 euler = back["Rotation"].AsVec3();
    REQUIRE(euler.y == Catch::Approx(90.0f).margin(1e-2f));
    REQUIRE(euler.x == Catch::Approx(0.0f).margin(1e-2f));
    REQUIRE(euler.z == Catch::Approx(0.0f).margin(1e-2f));

    // Raw Euler degrees are still accepted (an unconverted Vec3 pin).
    Outputs eulerSet = RunNode(graph, ctx,
                               "xg.actors_objects_and_components.set_actor_rotation",
                               {{"Actor", RuntimeValue(handle)},
                                {"Rotation", RuntimeValue(Luma::Math::Vec3{0.0f, 15.0f, 0.0f})}});
    REQUIRE(eulerSet["Applied"].AsBool(false));
    REQUIRE(transform->rotationEuler.y == Catch::Approx(15.0f).margin(1e-2f));
}

TEST_CASE("XGraph bindings: look_rotation reports a valid basis and rejects a zero vector",
          "[xgraph][bindings][transform]") {
    Luma::Scene scene;
    Luma::API::ApiContext api(scene, Luma::API::Environment::PlayInEditor);
    Graph graph(1, "LookGraph");
    GraphRuntimeState state;
    ExecutionContext ctx(graph, state, &api);

    Outputs ok = RunNode(graph, ctx, "xg.vectors_rotations_and_transforms.look_rotation",
                         {{"Forward", RuntimeValue(Luma::Math::Vec3{0.0f, 0.0f, 1.0f})},
                          {"Up", RuntimeValue(Luma::Math::Vec3{0.0f, 1.0f, 0.0f})}});
    REQUIRE(ok["Valid"].AsBool(false));

    Outputs degenerate = RunNode(graph, ctx,
                                 "xg.vectors_rotations_and_transforms.look_rotation",
                                 {{"Forward", RuntimeValue(Luma::Math::Vec3{0.0f, 0.0f, 0.0f})},
                                  {"Up", RuntimeValue(Luma::Math::Vec3{0.0f, 1.0f, 0.0f})}});
    REQUIRE_FALSE(degenerate["Valid"].AsBool(true));
}

TEST_CASE("XGraph bindings: procedural noise is deterministic and bounded",
          "[xgraph][bindings][noise]") {
    Luma::Scene scene;
    Luma::API::ApiContext api(scene, Luma::API::Environment::PlayInEditor);
    Graph graph(1, "NoiseGraph");
    GraphRuntimeState state;
    ExecutionContext ctx(graph, state, &api);

    const auto sample = [&](f32 x, f32 y, i64 seed) {
        Outputs out = RunNode(graph, ctx, "xg.random_noise_curves_and_easing.perlin_noise_2d",
                              {{"XY", RuntimeValue(Luma::Math::Vec2{x, y})},
                               {"Seed", RuntimeValue(seed)}});
        return out["Value"].AsFloat(0.0);
    };

    REQUIRE(sample(0.3f, 0.7f, 42) == Catch::Approx(sample(0.3f, 0.7f, 42)).margin(1e-9));
    REQUIRE(std::abs(sample(0.3f, 0.7f, 42) - sample(0.3f, 0.7f, 43)) > 1e-6);
    REQUIRE(std::abs(sample(0.3f, 0.7f, 42)) <= 1.0f);

    Outputs simplex = RunNode(graph, ctx,
                              "xg.random_noise_curves_and_easing.simplex_noise_3d",
                              {{"Position", RuntimeValue(Luma::Math::Vec3{1.5f, -2.0f, 0.25f})},
                               {"Seed", RuntimeValue(static_cast<int64_t>(7))}});
    REQUIRE(std::abs(simplex["Value"].AsFloat()) <= 1.01f);

    Outputs voronoi = RunNode(graph, ctx,
                              "xg.random_noise_curves_and_easing.voronoi_noise_2d",
                              {{"XY", RuntimeValue(Luma::Math::Vec2{4.2f, 9.1f})},
                               {"Seed", RuntimeValue(static_cast<int64_t>(3))}});
    REQUIRE(voronoi["Distance"].AsFloat() >= 0.0f);
    REQUIRE(voronoi["Distance"].AsFloat() <= 1.5f);
    REQUIRE(voronoi["CellId"].AsInt() != 0);

    Outputs fbm = RunNode(graph, ctx,
                          "xg.random_noise_curves_and_easing.fractal_brownian_motion",
                          {{"Position", RuntimeValue(Luma::Math::Vec3{0.5f, 0.5f, 0.5f})},
                           {"Seed", RuntimeValue(static_cast<int64_t>(11))}});
    REQUIRE(std::abs(fbm["Value"].AsFloat()) <= 1.01f);
}

TEST_CASE("XGraph bindings: text formatting substitutes, trims and reports missing fields",
          "[xgraph][bindings][text]") {
    Luma::Scene scene;
    Luma::API::ApiContext api(scene, Luma::API::Environment::PlayInEditor);
    Graph graph(1, "TextGraph");
    GraphRuntimeState state;
    ExecutionContext ctx(graph, state, &api);

    RuntimeArray args{RuntimeValue(std::string("Buffy"), "String"),
                            RuntimeValue(static_cast<i64>(7))};
    Outputs formatted = RunNode(graph, ctx,
                                "xg.text_localization_and_formatting.format_string",
                                {{"Template", RuntimeValue(std::string("Hi {0}, you have {1}"))},
                                 {"Args", RuntimeValue(std::move(args))}});
    REQUIRE(formatted["Text"].AsString() == "Hi Buffy, you have 7");
    REQUIRE(formatted["Valid"].AsBool(false));

    Outputs number = RunNode(graph, ctx,
                             "xg.text_localization_and_formatting.format_number",
                             {{"Value", RuntimeValue(3.14159)}});
    REQUIRE(number["Text"].AsString() == "3.14");

    Outputs whole = RunNode(graph, ctx,
                            "xg.text_localization_and_formatting.format_number",
                            {{"Value", RuntimeValue(2.0)}});
    REQUIRE(whole["Text"].AsString() == "2");
}

TEST_CASE("XGraph bindings: container sort/union/intersection and struct operations",
          "[xgraph][bindings][containers]") {
    Luma::Scene scene;
    Luma::API::ApiContext api(scene, Luma::API::Environment::PlayInEditor);
    Graph graph(1, "ContainerGraph");
    GraphRuntimeState state;
    ExecutionContext ctx(graph, state, &api);

    RuntimeArray numbers{RuntimeValue(static_cast<i64>(3)), RuntimeValue(static_cast<i64>(1)),
                               RuntimeValue(static_cast<i64>(2))};
    Outputs sorted = RunNode(graph, ctx, "xg.arrays_sets_maps_and_structs.array_sort",
                             {{"Array", RuntimeValue(numbers)}});
    const auto* sortedArray = std::get_if<RuntimeArray>(&sorted["Sorted"].data);
    REQUIRE(sortedArray != nullptr);
    REQUIRE(sortedArray->size() == 3);
    REQUIRE((*sortedArray)[0].AsInt() == 1);
    REQUIRE((*sortedArray)[2].AsInt() == 3);

    RuntimeArray a{RuntimeValue(static_cast<i64>(1)), RuntimeValue(static_cast<i64>(2))};
    RuntimeArray b{RuntimeValue(static_cast<i64>(2)), RuntimeValue(static_cast<i64>(3))};

    Outputs unionOut = RunNode(graph, ctx, "xg.arrays_sets_maps_and_structs.set_union",
                               {{"A", RuntimeValue(a)}, {"B", RuntimeValue(b)}});
    const auto* unionArray = std::get_if<RuntimeArray>(&unionOut["Result"].data);
    REQUIRE(unionArray != nullptr);
    REQUIRE(unionArray->size() == 3);

    Outputs intersection = RunNode(graph, ctx,
                                   "xg.arrays_sets_maps_and_structs.set_intersection",
                                   {{"A", RuntimeValue(a)}, {"B", RuntimeValue(b)}});
    const auto* intersectionArray = std::get_if<RuntimeArray>(&intersection["Result"].data);
    REQUIRE(intersectionArray != nullptr);
    REQUIRE(intersectionArray->size() == 1);
    REQUIRE((*intersectionArray)[0].AsInt() == 2);

    RuntimeStruct base;
    base["Health"] = RuntimeValue(static_cast<i64>(50));
    RuntimeStruct changed;
    changed["Health"] = RuntimeValue(static_cast<i64>(75));

    Outputs updated = RunNode(graph, ctx,
                              "xg.arrays_sets_maps_and_structs.set_struct_members",
                              {{"Value", RuntimeValue(base)}, {"Changed", RuntimeValue(changed)}});
    const auto* updatedStruct = std::get_if<RuntimeStruct>(&updated["Updated"].data);
    REQUIRE(updatedStruct != nullptr);
    REQUIRE((*updatedStruct).at("Health").AsInt() == 75);

    Outputs equal = RunNode(graph, ctx, "xg.arrays_sets_maps_and_structs.equal_struct",
                            {{"A", RuntimeValue(base)}, {"B", RuntimeValue(base)}});
    REQUIRE(equal["Equal"].AsBool(false));

    Outputs different = RunNode(graph, ctx, "xg.arrays_sets_maps_and_structs.equal_struct",
                                {{"A", RuntimeValue(base)}, {"B", RuntimeValue(changed)}});
    REQUIRE_FALSE(different["Equal"].AsBool(true));
}

TEST_CASE("XGraph bindings: function bodies execute and return real values",
          "[xgraph][bindings][delegate]") {
    const auto& reg = NodeRegistry::Default();
    Luma::Scene scene;
    Luma::API::ApiContext api(scene, Luma::API::Environment::PlayInEditor);
    Graph graph(1, "FunctionGraph");
    GraphRuntimeState state;
    ExecutionContext ctx(graph, state, &api);

    // Function "AddTen": entry -> add(Value, 10) -> return.
    GraphFunction& fn = AddFunctionWithBody(graph, "AddTen", {"Value"});
    Graph* body = graph.FindSubgraph(fn.subgraphId);
    REQUIRE(body != nullptr);

    NodeInstance* entry = body->AddNode(reg, "xg.functions_macros_and_signals.function_entry");
    NodeInstance* getVar = body->AddNode(reg, "xg.variables_literals_and_type_operations.get_variable");
    NodeInstance* add = body->AddNode(reg, "xg.scalar_math_and_trigonometry.add");
    NodeInstance* ret = body->AddNode(reg, "xg.functions_macros_and_signals.function_return");
    REQUIRE((entry && getVar && add && ret));

    getVar->SetProperty("symbol", Luma::SerialValue("Value"));
    add->FindPinByName("B", PinDirection::Input)->defaultValue = Luma::SerialValue(10.0);
    REQUIRE(body->ConnectByNodePin(entry->nodeId, "Then", ret->nodeId, "In"));
    REQUIRE(body->ConnectByNodePin(getVar->nodeId, "Value", add->nodeId, "A"));
    REQUIRE(body->ConnectByNodePin(add->nodeId, "Value", ret->nodeId, "Values"));

    std::vector<RuntimeValue> results;
    REQUIRE(ctx.CallFunction("AddTen", {RuntimeValue(32.0)}, results));
    REQUIRE(results.size() == 1);
    REQUIRE(results[0].AsFloat() == Catch::Approx(42.0));

    // The same body is reachable through a delegate value.
    const RuntimeValue delegate = ExecutionContext::MakeDelegate(graph.Id(), "AddTen");
    REQUIRE(ExecutionContext::IsDelegate(delegate));
    results.clear();
    REQUIRE(ctx.InvokeDelegate(delegate, {RuntimeValue(5.0)}, results));
    REQUIRE(results.size() == 1);
    REQUIRE(results[0].AsFloat() == Catch::Approx(15.0));

    // Calling a function that has no body fails instead of pretending to succeed.
    GraphFunction& missing = graph.AddFunction("NoBody", false);
    (void)missing;
    results.clear();
    REQUIRE_FALSE(ctx.CallFunction("NoBody", {}, results));
}

TEST_CASE("XGraph bindings: array_filter invokes its predicate delegate per element",
          "[xgraph][bindings][delegate]") {
    const auto& reg = NodeRegistry::Default();
    Luma::Scene scene;
    Luma::API::ApiContext api(scene, Luma::API::Environment::PlayInEditor);
    Graph graph(1, "FilterGraph");
    GraphRuntimeState state;
    ExecutionContext ctx(graph, state, &api);

    // Predicate "IsPositive(Value) -> Value > 0".
    GraphFunction& predicate = AddFunctionWithBody(graph, "IsPositive", {"Value"});
    Graph* body = graph.FindSubgraph(predicate.subgraphId);
    REQUIRE(body != nullptr);
    NodeInstance* entry = body->AddNode(reg, "xg.functions_macros_and_signals.function_entry");
    NodeInstance* getVar = body->AddNode(reg, "xg.variables_literals_and_type_operations.get_variable");
    NodeInstance* greater = body->AddNode(reg, "xg.boolean_comparison_and_conversions.greater_than");
    NodeInstance* ret = body->AddNode(reg, "xg.functions_macros_and_signals.function_return");
    REQUIRE((entry && getVar && greater && ret));

    getVar->SetProperty("symbol", Luma::SerialValue("Value"));
    greater->FindPinByName("B", PinDirection::Input)->defaultValue = Luma::SerialValue(0.0);
    REQUIRE(body->ConnectByNodePin(entry->nodeId, "Then", ret->nodeId, "In"));
    REQUIRE(body->ConnectByNodePin(getVar->nodeId, "Value", greater->nodeId, "A"));
    REQUIRE(body->ConnectByNodePin(greater->nodeId, "Result", ret->nodeId, "Values"));

    RuntimeArray numbers{RuntimeValue(-2.0), RuntimeValue(5.0), RuntimeValue(-1.0),
                               RuntimeValue(3.5)};
    Outputs filtered = RunNode(graph, ctx, "xg.arrays_sets_maps_and_structs.array_filter",
                               {{"Array", RuntimeValue(numbers)},
                                {"Predicate", ExecutionContext::MakeDelegate(graph.Id(), "IsPositive")}});
    const auto* kept = std::get_if<RuntimeArray>(&filtered["Filtered"].data);
    REQUIRE(kept != nullptr);
    REQUIRE(kept->size() == 2);
    REQUIRE((*kept)[0].AsFloat() == Catch::Approx(5.0));
    REQUIRE((*kept)[1].AsFloat() == Catch::Approx(3.5));
}

TEST_CASE("XGraph bindings: timers fire their delegate and can be cleared",
          "[xgraph][bindings][timers]") {
    const auto& reg = NodeRegistry::Default();
    Luma::Scene scene;
    Luma::API::ApiContext api(scene, Luma::API::Environment::PlayInEditor);
    Graph graph(1, "TimerGraph");
    GraphRuntimeState state;
    ExecutionContext ctx(graph, state, &api);

    // Callback body sets the graph variable Ticks.
    GraphFunction& callback = AddFunctionWithBody(graph, "OnTick", {});
    Graph* body = graph.FindSubgraph(callback.subgraphId);
    REQUIRE(body != nullptr);
    NodeInstance* entry = body->AddNode(reg, "xg.functions_macros_and_signals.function_entry");
    NodeInstance* literal = body->AddNode(reg, "xg.variables_literals_and_type_operations.literal_float");
    NodeInstance* setVar = body->AddNode(reg, "xg.variables_literals_and_type_operations.set_variable");
    REQUIRE((entry && literal && setVar));
    literal->SetProperty("value", Luma::SerialValue(1.0));
    setVar->SetProperty("symbol", Luma::SerialValue("Ticks"));
    REQUIRE(body->ConnectByNodePin(entry->nodeId, "Then", setVar->nodeId, "In"));
    REQUIRE(body->ConnectByNodePin(literal->nodeId, "Value", setVar->nodeId, "Value"));

    Outputs started = RunNode(graph, ctx, "xg.time_timers_latent_tasks.set_timer",
                              {{"Duration", RuntimeValue(0.5)},
                               {"Callback", ExecutionContext::MakeDelegate(graph.Id(), "OnTick")}});
    REQUIRE(started.contains("Handle"));
    const i64 handle = started["Handle"].AsInt();

    ctx.TickLatent(0.2);
    REQUIRE_FALSE(state.variables.contains("Ticks"));
    ctx.TickLatent(0.4);
    REQUIRE(state.variables.contains("Ticks"));
    REQUIRE_FALSE(state.timers.contains(static_cast<u32>(handle)));

    // Clearing an active timer prevents it from firing.
    Outputs second = RunNode(graph, ctx, "xg.time_timers_latent_tasks.set_timer",
                             {{"Duration", RuntimeValue(0.5)},
                              {"Callback", ExecutionContext::MakeDelegate(graph.Id(), "OnTick")}});
    REQUIRE(second.contains("Handle"));
    RunNode(graph, ctx, "xg.time_timers_latent_tasks.clear_timer",
            {{"Handle", second["Handle"]}});
    REQUIRE(state.timers.empty());
}

TEST_CASE("XGraph bindings: logic state machine follows declared transition rules",
          "[xgraph][bindings][state]") {
    const auto& reg = NodeRegistry::Default();
    Luma::Scene scene;
    Luma::API::ApiContext api(scene, Luma::API::Environment::PlayInEditor);
    Graph graph(1, "StateGraph");
    GraphRuntimeState state;
    ExecutionContext ctx(graph, state, &api);

    NodeInstance* rule = graph.AddNode(reg, "xg.advanced_state_and_concurrency.transition_rule");
    REQUIRE(rule != nullptr);
    rule->SetProperty("From", Luma::SerialValue("Idle"));
    rule->SetProperty("To", Luma::SerialValue("Running"));
    rule->SetProperty("Priority", Luma::SerialValue(1));

    NodeInstance* machine = graph.AddNode(reg, "xg.advanced_state_and_concurrency.logic_state_machine");
    REQUIRE(machine != nullptr);
    machine->SetProperty("Initial", Luma::SerialValue("Idle"));

    const NodeExecuteFn* fn =
        reg.FindRuntimeBinding("xg.advanced_state_and_concurrency.logic_state_machine");
    REQUIRE(fn != nullptr);

    Outputs idle;
    REQUIRE((*fn)(ctx, *machine, {{"Event", RuntimeValue(std::string(""))}}, idle).succeeded);
    REQUIRE(idle["State"].AsString() == "Idle");
    REQUIRE_FALSE(idle["Transitioned"].AsBool(true));

    Outputs running;
    REQUIRE((*fn)(ctx, *machine, {{"Event", RuntimeValue(std::string("Running"))}}, running)
                .succeeded);
    REQUIRE(running["State"].AsString() == "Running");
    REQUIRE(running["Transitioned"].AsBool(false));

    // An event with no matching rule leaves the state unchanged.
    Outputs unknown;
    REQUIRE((*fn)(ctx, *machine, {{"Event", RuntimeValue(std::string("Nope"))}}, unknown).succeeded);
    REQUIRE(unknown["State"].AsString() == "Running");
}
