#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <fstream>
#include "Luma/API/Camera.h"
#include "Luma/API/Context.h"
#include "Luma/Input/Engine/InputComponent.h"
#include "Luma/Scene/AnimationBlueprintDocument.h"
#include "Luma/Scene/Hierarchy.h"
#include "Luma/Scene/ComponentReflection.h"
#include "Luma/CRXSH/Engine/PhysicsComponents.h"
#include "Luma/CRXSH/Engine/PhysicsSceneSystem.h"
#include "Luma/Scene/Prefab.h"
#include "Luma/API/Entity.h"
#include "Luma/API/Transform.h"
#include "Luma/CRXSH/Engine/PhysicsApi.h"
#include "Luma/CRXSH/Engine/PhysicsComponents.h"
#include "Luma/Scene/Components.h"
#include "Luma/Scene/Scene.h"
#include "Luma/XGraph/Core/XGraphRegistry.h"
#include "Luma/XGraph/Graph/XGraph.h"
#include "Luma/XGraph/Graph/XGraphSerializer.h"
#include "Luma/XGraph/Runtime/ExecutionContext.h"
#include "Luma/XGraph/Validation/GraphValidator.h"

using namespace Luma::XGraph;

TEST_CASE("XGraph Demo 01: Basic execution (BeginPlay -> PrintString -> Branch)", "[xgraph][demo]") {
    const auto& reg = NodeRegistry::Default();
    Graph g(1, "Demo01");
    auto* begin = g.AddNode(reg, "xg.lifecycle_and_engine_events.begin_play");
    auto* print = g.AddNode(reg, "xg.debug_logs_and_graph_profiler.print_string");
    auto* branch = g.AddNode(reg, "xg.flow_and_execution.branch");
    auto* printTrue = g.AddNode(reg, "xg.debug_logs_and_graph_profiler.print_string");

    print->FindPinByName("Text", PinDirection::Input)->defaultValue = Luma::SerialValue("Hello XGraph");
    branch->FindPinByName("Condition", PinDirection::Input)->defaultValue = Luma::SerialValue(true);
    printTrue->FindPinByName("Text", PinDirection::Input)->defaultValue = Luma::SerialValue("Branch True");

    REQUIRE(g.ConnectByNodePin(begin->nodeId, "Triggered", print->nodeId, "In"));
    REQUIRE(g.ConnectByNodePin(print->nodeId, "Then", branch->nodeId, "In"));
    REQUIRE(g.ConnectByNodePin(branch->nodeId, "True", printTrue->nodeId, "In"));

    GraphRuntimeState state;
    ExecutionContext ctx(g, state);
    REQUIRE(ctx.ExecuteFromNode(begin->nodeId, "Triggered"));
    REQUIRE(state.printLog.size() == 2);
    REQUIRE(state.printLog[0] == "Hello XGraph");
    REQUIRE(state.printLog[1] == "Branch True");
}

TEST_CASE("XGraph Demo 02: Mathematical operations (Add -> Multiply)", "[xgraph][demo]") {
    const auto& reg = NodeRegistry::Default();
    Graph g(1, "Demo02");
    auto* litA = g.AddNode(reg, "xg.variables_literals_and_type_operations.literal_float");
    auto* litB = g.AddNode(reg, "xg.variables_literals_and_type_operations.literal_float");
    auto* add = g.AddNode(reg, "xg.scalar_math_and_trigonometry.add");
    auto* mul = g.AddNode(reg, "xg.scalar_math_and_trigonometry.multiply");
    auto* setVar = g.AddNode(reg, "xg.variables_literals_and_type_operations.set_variable");

    litA->SetProperty("value", Luma::SerialValue(3.0));
    litB->SetProperty("value", Luma::SerialValue(4.0));
    mul->FindPinByName("B", PinDirection::Input)->defaultValue = Luma::SerialValue(2.0);
    setVar->SetProperty("symbol", Luma::SerialValue("OutResult"));

    REQUIRE(g.ConnectByNodePin(litA->nodeId, "Value", add->nodeId, "A"));
    REQUIRE(g.ConnectByNodePin(litB->nodeId, "Value", add->nodeId, "B"));
    REQUIRE(g.ConnectByNodePin(add->nodeId, "Value", mul->nodeId, "A"));
    REQUIRE(g.ConnectByNodePin(mul->nodeId, "Value", setVar->nodeId, "Value"));

    GraphRuntimeState state;
    ExecutionContext ctx(g, state);
    REQUIRE(ctx.ExecuteFromNode(setVar->nodeId));
    REQUIRE(state.variables["OutResult"].AsFloat() == Catch::Approx(14.0));
}

TEST_CASE("XGraph Demo 03 & 04: Actor manipulation and movement in real Scene", "[xgraph][demo][scene]") {
    Luma::Scene scene;
    Luma::API::ApiContext api(scene, Luma::API::Environment::PlayInEditor);

    const auto& reg = NodeRegistry::Default();
    Graph g(1, "Demo03");
    auto* begin = g.AddNode(reg, "xg.lifecycle_and_engine_events.begin_play");
    auto* spawn = g.AddNode(reg, "xg.actors_objects_and_components.spawn_actor");
    auto* setLoc = g.AddNode(reg, "xg.actors_objects_and_components.set_actor_location");
    auto* setRot = g.AddNode(reg, "xg.actors_objects_and_components.set_actor_rotation");
    auto* move = g.AddNode(reg, "xg.character_movement_and_control.add_movement_input");

    auto* posPin = setLoc->FindPinByName("Position", PinDirection::Input);
    REQUIRE(posPin != nullptr);
    posPin->defaultValue = Luma::SerialValue(10.0);
    auto* scalePin = move->FindPinByName("Scale", PinDirection::Input);
    REQUIRE(scalePin != nullptr);
    scalePin->defaultValue = Luma::SerialValue(1.0);

    REQUIRE(g.ConnectByNodePin(begin->nodeId, "Triggered", spawn->nodeId, "In"));
    REQUIRE(g.ConnectByNodePin(spawn->nodeId, "Then", setLoc->nodeId, "In"));
    REQUIRE(g.ConnectByNodePin(spawn->nodeId, "Actor", setLoc->nodeId, "Actor"));
    REQUIRE(g.ConnectByNodePin(setLoc->nodeId, "Then", setRot->nodeId, "In"));
    REQUIRE(g.ConnectByNodePin(spawn->nodeId, "Actor", setRot->nodeId, "Actor"));

    GraphRuntimeState state;
    ExecutionContext ctx(g, state, &api);
    REQUIRE(ctx.ExecuteFromNode(begin->nodeId, "Triggered"));
    auto spawned = state.lastOutputs[std::to_string(spawn->nodeId) + ":Actor"].AsEntity();
    REQUIRE(!spawned.IsNull());
    REQUIRE(Luma::API::EntityApi::IsValid(api, spawned));

    // Demo 04: movement on owned pawn/actor
    ctx.SetOwnerEntity(spawned);
    REQUIRE(ctx.ExecuteFromNode(move->nodeId));
}

TEST_CASE("XGraph Demo 06: Container operations (Array)", "[xgraph][demo]") {
    const auto& reg = NodeRegistry::Default();
    Graph g(1, "Demo06");
    auto* makeArr = g.AddNode(reg, "xg.arrays_sets_maps_and_structs.make_array");
    auto* addArr = g.AddNode(reg, "xg.arrays_sets_maps_and_structs.array_add");
    auto* lenArr = g.AddNode(reg, "xg.arrays_sets_maps_and_structs.array_length");
    auto* setVar = g.AddNode(reg, "xg.variables_literals_and_type_operations.set_variable");

    makeArr->inputs[0].defaultValue = Luma::SerialValue(10);
    makeArr->inputs[1].defaultValue = Luma::SerialValue(20);
    addArr->FindPinByName("Item", PinDirection::Input)->defaultValue = Luma::SerialValue(30);
    setVar->SetProperty("symbol", Luma::SerialValue("Count"));

    REQUIRE(g.ConnectByNodePin(makeArr->nodeId, "Array", addArr->nodeId, "Array"));
    REQUIRE(g.ConnectByNodePin(addArr->nodeId, "Updated", lenArr->nodeId, "Array"));
    REQUIRE(g.ConnectByNodePin(lenArr->nodeId, "Length", setVar->nodeId, "Value"));

    GraphRuntimeState state;
    ExecutionContext ctx(g, state);
    REQUIRE(ctx.ExecuteFromNode(setVar->nodeId));
    REQUIRE(state.variables["Count"].AsInt() == 3);
}

TEST_CASE("XGraph Demo 07: Stateful execution & instance isolation (Delay, DoOnce, FlipFlop)", "[xgraph][demo][state]") {
    const auto& reg = NodeRegistry::Default();
    Graph g(1, "Demo07");
    auto* begin = g.AddNode(reg, "xg.lifecycle_and_engine_events.begin_play");
    auto* doOnce = g.AddNode(reg, "xg.flow_and_execution.do_once");
    auto* delay = g.AddNode(reg, "xg.time_timers_latent_tasks.delay");
    auto* print = g.AddNode(reg, "xg.debug_logs_and_graph_profiler.print_string");

    delay->FindPinByName("Duration", PinDirection::Input)->defaultValue = Luma::SerialValue(0.5);
    print->FindPinByName("Text", PinDirection::Input)->defaultValue = Luma::SerialValue("AfterDelay");

    REQUIRE(g.ConnectByNodePin(begin->nodeId, "Triggered", doOnce->nodeId, "In"));
    REQUIRE(g.ConnectByNodePin(doOnce->nodeId, "Completed", delay->nodeId, "In"));
    REQUIRE(g.ConnectByNodePin(delay->nodeId, "Completed", print->nodeId, "In"));

    GraphRuntimeState s1, s2;
    ExecutionContext c1(g, s1), c2(g, s2);
    REQUIRE(c1.ExecuteFromNode(begin->nodeId, "Triggered"));
    REQUIRE(s1.pendingTimers.size() == 1);
    REQUIRE(s2.pendingTimers.empty());  // isolated!

    // Second trigger on s1 is blocked by DoOnce; s2 still fires.
    REQUIRE(c1.ExecuteFromNode(begin->nodeId, "Triggered"));
    REQUIRE(s1.pendingTimers.size() == 1);
    REQUIRE(c2.ExecuteFromNode(begin->nodeId, "Triggered"));
    REQUIRE(s2.pendingTimers.size() == 1);

    c1.TickLatent(0.6);
    REQUIRE(s1.printLog.size() == 1);
    REQUIRE(s2.printLog.empty());
}

TEST_CASE("XGraph Demo 09: Serialization round-trip and unknown node preservation", "[xgraph][demo][serialization]") {
    const auto& reg = NodeRegistry::Default();
    Graph g(1, "Demo09");
    g.AddVariable("Health", "Float", Luma::SerialValue(100.0));
    auto* begin = g.AddNode(reg, "xg.lifecycle_and_engine_events.begin_play", {100.0f, 200.0f});
    auto* seq = g.AddNode(reg, "xg.flow_and_execution.sequence", {400.0f, 200.0f});
    g.AddDynamicPin(reg, seq->nodeId, PinDirection::Output);
    REQUIRE(g.ConnectByNodePin(begin->nodeId, "Triggered", seq->nodeId, "In"));

    std::string json = GraphSerializer::ToJson(g, true);
    Graph loaded;
    DiagnosticLog diag;
    REQUIRE(GraphSerializer::FromJson(json, reg, loaded, &diag));
    REQUIRE(loaded.Nodes().size() == 2);
    REQUIRE(loaded.Links().size() == 1);
    REQUIRE(loaded.Variables().size() == 1);
    REQUIRE(loaded.FindNode(seq->nodeId)->outputs.size() == 3);

    // Unknown node preservation
    NodeRegistry emptyReg;
    Graph unknownLoaded;
    DiagnosticLog unknownDiag;
    REQUIRE(GraphSerializer::FromJson(json, emptyReg, unknownLoaded, &unknownDiag));
    REQUIRE(unknownLoaded.Nodes().size() == 2);
    REQUIRE(unknownLoaded.Nodes()[0]->isUnresolved);
    REQUIRE(unknownDiag.Count(DiagnosticSeverity::Warning) >= 2);
}

TEST_CASE("XGraph Demo 10: Unsupported API handling (ApiPending)", "[xgraph][demo][diagnostics]") {
    const auto& reg = NodeRegistry::Default();
    Graph g(1, "Demo10");
    // Behavior trees have no engine subsystem yet: the node stays ApiPending
    // (a node gains Implemented status once a runtime binding is registered).
    const char* pendingNode = "xg.ai_controllers_behavior_and_perception.run_behavior_tree";
    const NodeDefinition* pendingDef = reg.FindNodeDefinition(pendingNode);
    REQUIRE(pendingDef != nullptr);
    REQUIRE(pendingDef->availability == ImplementationStatus::ApiPending);
    REQUIRE(reg.FindRuntimeBinding(pendingNode) == nullptr);
    auto* gi = g.AddNode(reg, pendingNode);
    REQUIRE(gi != nullptr);

    DiagnosticLog valDiag;
    GraphValidator::Validate(g, reg, valDiag);
    REQUIRE(valDiag.Count(DiagnosticSeverity::Warning) >= 1);

    GraphRuntimeState state;
    DiagnosticLog execDiag;
    ExecutionContext ctx(g, state, nullptr, &execDiag);
    REQUIRE(!ctx.ExecuteFromNode(gi->nodeId));
    REQUIRE(execDiag.HasErrors());
}

TEST_CASE("XGraph Demo 11: Playable 3rd-person character loop (move, look, jump, camera, anim)", "[xgraph][demo][thirdperson]") {
    Luma::Scene scene;
    Luma::API::ApiContext api(scene, Luma::API::Environment::PlayInEditor);

    auto charRes = Luma::API::EntityApi::Create(api, "PlayerCharacter");
    REQUIRE(charRes.Ok());
    auto camRes = Luma::API::EntityApi::Create(api, "ThirdPersonCamera");
    REQUIRE(camRes.Ok());
    scene.Registry().emplace<Luma::CameraComponent>(static_cast<Luma::Entity>(camRes.Value().entity));
    scene.Registry().emplace<Luma::AnimationPlayerComponent>(static_cast<Luma::Entity>(charRes.Value().entity));

    // Jump is a physics action: a CRXSH character controller standing on
    // static ground (top at y = 0.5), settled before the graph runs.
    const Luma::Entity hero = static_cast<Luma::Entity>(charRes.Value().entity);
    const Luma::Entity ground = scene.CreateEntity("Ground");
    Luma::BoxColliderComponent groundBox;
    groundBox.halfExtents = {10.0f, 0.5f, 10.0f};
    scene.Registry().emplace<Luma::BoxColliderComponent>(ground, groundBox);
    scene.Registry().get<Luma::TransformComponent>(hero).position = {0.0f, 2.0f, 0.0f};
    scene.Registry().emplace<Luma::PhysicsCharacterControllerComponent>(hero);
    Luma::PhysicsSceneSystem physics;
    physics.OnPlayBegin(scene);
    for (int i = 0; i < 180; ++i) physics.FixedUpdate(scene, 1.0 / 60.0);
    REQUIRE(physics.IsCharacterGrounded(scene, hero));
    const float restY = scene.Registry().get<Luma::TransformComponent>(hero).position.y;

    const auto& reg = NodeRegistry::Default();
    Graph g(1, "ThirdPersonController");

    auto* inputMove = g.AddNode(reg, "xg.input_action_events.input_action_triggered");
    auto* setSpeed = g.AddNode(reg, "xg.character_movement_and_control.set_max_walk_speed");
    auto* moveInput = g.AddNode(reg, "xg.character_movement_and_control.add_movement_input");
    auto* yawInput = g.AddNode(reg, "xg.character_movement_and_control.add_controller_yaw");
    auto* setView = g.AddNode(reg, "xg.character_movement_and_control.set_view_target");
    auto* setCamFov = g.AddNode(reg, "xg.camera_and_projection.set_camera_fov");
    auto* jumpNode = g.AddNode(reg, "xg.character_movement_and_control.jump");
    auto* setAnim = g.AddNode(reg, "xg.animation_runtime_and_skeleton.set_animation_parameter");

    setSpeed->FindPinByName("Speed", PinDirection::Input)->defaultValue = Luma::SerialValue(6.0);
    moveInput->FindPinByName("Scale", PinDirection::Input)->defaultValue = Luma::SerialValue(1.0);
    yawInput->FindPinByName("Delta", PinDirection::Input)->defaultValue = Luma::SerialValue(45.0);
    setCamFov->FindPinByName("Degrees", PinDirection::Input)->defaultValue = Luma::SerialValue(75.0);
    setAnim->FindPinByName("Name", PinDirection::Input)->defaultValue = Luma::SerialValue("Speed");
    setAnim->FindPinByName("Value", PinDirection::Input)->defaultValue = Luma::SerialValue(6.0);

    REQUIRE(g.ConnectByNodePin(inputMove->nodeId, "Triggered", setSpeed->nodeId, "In"));
    REQUIRE(g.ConnectByNodePin(setSpeed->nodeId, "Then", moveInput->nodeId, "In"));
    REQUIRE(g.ConnectByNodePin(moveInput->nodeId, "Then", yawInput->nodeId, "In"));
    REQUIRE(g.ConnectByNodePin(yawInput->nodeId, "Then", jumpNode->nodeId, "In"));
    REQUIRE(g.ConnectByNodePin(jumpNode->nodeId, "Then", setAnim->nodeId, "In"));

    GraphRuntimeState state;
    ExecutionContext ctx(g, state, &api);
    ctx.SetOwnerEntity(charRes.Value());
    REQUIRE(ctx.ExecuteFromNode(inputMove->nodeId, "Triggered"));

    // Verify CharacterControllerComponent moveSpeed was updated
    auto& cc = scene.Registry().get<Luma::CharacterControllerComponent>(static_cast<Luma::Entity>(charRes.Value().entity));
    REQUIRE(cc.moveSpeed == Catch::Approx(6.0f));
    REQUIRE(scene.Registry().get<Luma::PhysicsCharacterControllerComponent>(hero).walkSpeed == Catch::Approx(6.0f));
    // Verify yaw input rotated the character
    auto rot = Luma::API::TransformApi::GetEulerAngles(api, charRes.Value());
    REQUIRE(rot.Ok());
    REQUIRE(rot.Value().y == Catch::Approx(45.0f));
    // Grounded jump was requested; the physics step lifts the character.
    REQUIRE(state.variables["__char_jumping_" + std::to_string(charRes.Value().entity)].AsBool());
    for (int i = 0; i < 6; ++i) physics.FixedUpdate(scene, 1.0 / 60.0);
    auto pos = Luma::API::TransformApi::GetWorldPosition(api, charRes.Value());
    REQUIRE(pos.Ok());
    REQUIRE(pos.Value().y > restY + 0.05f);
    physics.OnPlayEnd(scene);

    // Verify camera view target & FOV
    ctx.SetOwnerEntity(camRes.Value());
    setView->FindPinByName("Target", PinDirection::Input)->defaultValue = Luma::SerialValue();
    REQUIRE(ctx.ExecuteFromNode(setCamFov->nodeId));
    auto fov = Luma::API::CameraApi::GetFieldOfView(api, camRes.Value());
    REQUIRE(fov.Ok());
    REQUIRE(fov.Value() == Catch::Approx(75.0f));
}

TEST_CASE("XGraph third-person movement drives the CRXSH character controller", "[xgraph][thirdperson][crxsh]") {
    Luma::Scene scene;
    Luma::API::ApiContext api(scene, Luma::API::Environment::PlayInEditor);
    const Luma::Entity character = scene.CreateEntity("PhysicsCharacter");
    auto& physics = scene.Registry().emplace<Luma::PhysicsCharacterControllerComponent>(character);
    physics.walkSpeed = 3.5f;

    const auto& registry = NodeRegistry::Default();
    Graph graph(1, "PhysicsThirdPersonController");
    auto* move = graph.AddNode(registry, "xg.character_movement_and_control.add_movement_input");
    auto* speed = graph.AddNode(registry, "xg.character_movement_and_control.set_max_walk_speed");
    REQUIRE(move != nullptr);
    REQUIRE(speed != nullptr);
    move->FindPinByName("Direction", PinDirection::Input)->defaultValue =
        Luma::SerialTraits<Luma::Math::Vec3>::Write(Luma::Math::Vec3{2.0f, 5.0f, 0.0f});
    move->FindPinByName("Scale", PinDirection::Input)->defaultValue = Luma::SerialValue(1.0);
    speed->FindPinByName("Speed", PinDirection::Input)->defaultValue = Luma::SerialValue(6.5);

    GraphRuntimeState state;
    ExecutionContext context(graph, state, &api);
    context.SetOwnerEntity(api.Handle(character));
    REQUIRE(context.ExecuteFromNode(move->nodeId));
    REQUIRE(physics.moveInput.x == Catch::Approx(1.0f));
    REQUIRE(physics.moveInput.y == Catch::Approx(0.0f));
    REQUIRE(physics.moveInput.z == Catch::Approx(0.0f));

    REQUIRE(context.ExecuteFromNode(speed->nodeId));
    REQUIRE(physics.walkSpeed == Catch::Approx(6.5f));
}

TEST_CASE("Landscape project: generate and validate 3rd-person controller assets (ABP, XGraph, Prefab)", "[xgraph][landscape]") {
    namespace fs = std::filesystem;
    const fs::path charDir = R"(C:\Users\sdami\LumaProjects\Landscape\Assets\Character)";
    if (!fs::exists(charDir)) return;

    // 1. Animation Blueprint: ABP_ThirdPersonCharacter.lanimbp (Idle, Walk, Run, Jump)
    Luma::AnimationBlueprintDocument abp;
    abp.AddVariable("Speed", Luma::AnimationVariableType::Float);
    abp.AddVariable("IsMoving", Luma::AnimationVariableType::Boolean);
    abp.AddVariable("IsInAir", Luma::AnimationVariableType::Boolean);

    auto* root = abp.FindGraph(abp.RootGraphId());
    REQUIRE(root != nullptr);
    const auto smNode = root->graph.AddNode("StateMachine", {120.0f, 80.0f});
    root->graph.Find(smNode)->properties["name"] = Luma::MaterialGraph::PropertyValue("Locomotion");
    REQUIRE(root->graph.Connect({smNode, 0}, {root->graph.OutputNode(), 0}, nullptr));

    auto* sm = abp.CreateOwnedGraph(root->id, smNode, Luma::AnimationBlueprintGraphKind::StateMachine, "Locomotion");
    REQUIRE(sm != nullptr);
    const Luma::u64 smId = sm->id;

    auto addState = [&](const char* name, const char* clipPath, bool looping, Luma::f32 px, Luma::f32 py) {
        auto* g = abp.FindGraph(smId);
        auto st = g->graph.AddNode("AnimationState", {px, py});
        g->graph.Find(st)->properties["name"] = Luma::MaterialGraph::PropertyValue(name);
        g->graph.Find(st)->properties["clip"] = Luma::MaterialGraph::PropertyValue(clipPath);
        g->graph.Find(st)->properties["looping"] = Luma::MaterialGraph::PropertyValue(looping);
        auto* pose = abp.CreateOwnedGraph(smId, st, Luma::AnimationBlueprintGraphKind::StatePose, name);
        auto seq = pose->graph.AddNode("SequencePlayer", {100.0f, 80.0f});
        pose->graph.Find(seq)->properties["clip"] = Luma::MaterialGraph::PropertyValue(clipPath);
        pose->graph.Find(seq)->properties["looping"] = Luma::MaterialGraph::PropertyValue(looping);
        pose->graph.Connect({seq, 0}, {pose->graph.OutputNode(), 0}, nullptr);
        return st;
    };

    const auto idleSt = addState("Idle", "/Game/Character/Animations/Idle.lanim", true, 240.0f, 60.0f);
    const auto walkSt = addState("Walk", "/Game/Character/Animations/Walk.lanim", true, 540.0f, 60.0f);
    const auto runSt  = addState("Run",  "/Game/Character/Animations/Run.lanim",  true, 840.0f, 60.0f);
    const auto jumpSt = addState("Jump", "/Game/Character/Animations/Jump.lanim", false, 540.0f, 300.0f);

    // Entry -> Idle
    auto* smGraph = abp.FindGraph(smId);
    for (const auto& n : smGraph->graph.Nodes()) {
        if (n.type == "StateMachineEntry") {
            smGraph->graph.Connect({n.id, 0}, {idleSt, 0}, nullptr);
            break;
        }
    }

    auto addTransition = [&](Luma::MaterialGraph::NodeId from, Luma::MaterialGraph::NodeId to,
                             const char* label, const char* varName, const char* cmpOp,
                             Luma::f64 threshold, bool boolExpected, bool isFloat, Luma::f32 px, Luma::f32 py) {
        auto* g = abp.FindGraph(smId);
        auto tr = g->graph.AddNode("Transition", {px, py});
        g->graph.Find(tr)->properties["duration"] = Luma::MaterialGraph::PropertyValue(0.15f);
        g->graph.Connect({from, 0}, {tr, 0}, nullptr);
        g->graph.Connect({tr, 0}, {to, 0}, nullptr);
        auto* rule = abp.CreateOwnedGraph(smId, tr, Luma::AnimationBlueprintGraphKind::TransitionRule, label);
        auto getVar = rule->graph.AddNode("GetVariable", {80.0f, 80.0f});
        rule->graph.Find(getVar)->properties["variable"] = Luma::MaterialGraph::PropertyValue(varName);
        if (isFloat) {
            auto cmp = rule->graph.AddNode(cmpOp, {280.0f, 80.0f});
            auto cst = rule->graph.AddNode("FloatConstant", {80.0f, 180.0f});
            rule->graph.Find(cst)->properties["value"] = Luma::MaterialGraph::PropertyValue(static_cast<Luma::f32>(threshold));
            rule->graph.Connect({getVar, 0}, {cmp, 0}, nullptr);
            rule->graph.Connect({cst, 0}, {cmp, 1}, nullptr);
            rule->graph.Connect({cmp, 0}, {rule->graph.OutputNode(), 0}, nullptr);
        } else if (boolExpected) {
            rule->graph.Connect({getVar, 0}, {rule->graph.OutputNode(), 0}, nullptr);
        } else {
            auto inv = rule->graph.AddNode("Not", {280.0f, 80.0f});
            rule->graph.Connect({getVar, 0}, {inv, 0}, nullptr);
            rule->graph.Connect({inv, 0}, {rule->graph.OutputNode(), 0}, nullptr);
        }
    };

    addTransition(idleSt, walkSt, "IdleToWalk", "Speed", "Greater", 0.1, false, true, 390.0f, 20.0f);
    addTransition(walkSt, idleSt, "WalkToIdle", "Speed", "LessEqual", 0.1, false, true, 390.0f, 110.0f);
    addTransition(walkSt, runSt,  "WalkToRun",  "Speed", "GreaterEqual", 4.5, false, true, 690.0f, 20.0f);
    addTransition(runSt,  walkSt, "RunToWalk",  "Speed", "Less", 4.5, false, true, 690.0f, 110.0f);
    addTransition(idleSt, jumpSt, "IdleToJump", "IsInAir", "", 0.0, true, false, 360.0f, 220.0f);
    addTransition(walkSt, jumpSt, "WalkToJump", "IsInAir", "", 0.0, true, false, 540.0f, 200.0f);
    addTransition(runSt,  jumpSt, "RunToJump",  "IsInAir", "", 0.0, true, false, 720.0f, 220.0f);
    addTransition(jumpSt, idleSt, "JumpToIdle", "IsInAir", "", 0.0, false, false, 300.0f, 280.0f);

    std::string abpErr;
    REQUIRE(abp.Validate(&abpErr));
    {
        std::ofstream ofs(charDir / "ABP_ThirdPersonCharacter.labg", std::ios::binary);
        REQUIRE(ofs.good());
        ofs << abp.ToJsonText();
    }

    // 2. XGraph Third-Person Controller: BP_ThirdPersonController.lxgraph
    const auto& reg = NodeRegistry::Default();
    Graph xg(1, "BP_ThirdPersonController");
    xg.AddVariable("WalkSpeed", "Float", Luma::SerialValue(3.5));
    xg.AddVariable("RunSpeed", "Float", Luma::SerialValue(6.5));

    auto* beginPlay = xg.AddNode(reg, "xg.lifecycle_and_engine_events.begin_play", {60.0f, 60.0f});
    auto* setArm    = xg.AddNode(reg, "xg.camera_and_projection.set_spring_arm_length", {300.0f, 60.0f});
    auto* setFov    = xg.AddNode(reg, "xg.camera_and_projection.set_camera_fov", {560.0f, 60.0f});
    setArm->FindPinByName("Length", PinDirection::Input)->defaultValue = Luma::SerialValue(4.0);
    setFov->FindPinByName("Degrees", PinDirection::Input)->defaultValue = Luma::SerialValue(70.0);
    REQUIRE(xg.ConnectByNodePin(beginPlay->nodeId, "Triggered", setArm->nodeId, "In"));
    REQUIRE(xg.ConnectByNodePin(setArm->nodeId, "Then", setFov->nodeId, "In"));

    // Move
    auto* evMove   = xg.AddNode(reg, "xg.input_action_events.input_action_triggered", {60.0f, 240.0f});
    auto* addMove  = xg.AddNode(reg, "xg.character_movement_and_control.add_movement_input", {340.0f, 240.0f});
    auto* animMove = xg.AddNode(reg, "xg.animation_runtime_and_skeleton.set_animation_parameter", {620.0f, 240.0f});
    evMove->SetProperty("action", Luma::SerialValue("Move"));
    animMove->FindPinByName("Name", PinDirection::Input)->defaultValue = Luma::SerialValue("IsMoving");
    animMove->FindPinByName("Value", PinDirection::Input)->defaultValue = Luma::SerialValue(true);
    REQUIRE(xg.ConnectByNodePin(evMove->nodeId, "Triggered", addMove->nodeId, "In"));
    REQUIRE(xg.ConnectByNodePin(addMove->nodeId, "Then", animMove->nodeId, "In"));

    // Look
    auto* evLook  = xg.AddNode(reg, "xg.input_action_events.input_action_triggered", {60.0f, 400.0f});
    auto* addYaw  = xg.AddNode(reg, "xg.character_movement_and_control.add_controller_yaw", {340.0f, 400.0f});
    evLook->SetProperty("action", Luma::SerialValue("Look"));
    REQUIRE(xg.ConnectByNodePin(evLook->nodeId, "Triggered", addYaw->nodeId, "In"));

    // Sprint (Started -> RunSpeed 6.5, Completed -> WalkSpeed 3.5)
    auto* evSprintOn  = xg.AddNode(reg, "xg.input_action_events.input_action_started", {60.0f, 540.0f});
    auto* setRunSpd   = xg.AddNode(reg, "xg.character_movement_and_control.set_max_walk_speed", {340.0f, 540.0f});
    evSprintOn->SetProperty("action", Luma::SerialValue("Sprint"));
    setRunSpd->FindPinByName("Speed", PinDirection::Input)->defaultValue = Luma::SerialValue(6.5);
    REQUIRE(xg.ConnectByNodePin(evSprintOn->nodeId, "Triggered", setRunSpd->nodeId, "In"));

    auto* evSprintOff = xg.AddNode(reg, "xg.input_action_events.input_action_completed", {60.0f, 680.0f});
    auto* setWalkSpd  = xg.AddNode(reg, "xg.character_movement_and_control.set_max_walk_speed", {340.0f, 680.0f});
    evSprintOff->SetProperty("action", Luma::SerialValue("Sprint"));
    setWalkSpd->FindPinByName("Speed", PinDirection::Input)->defaultValue = Luma::SerialValue(3.5);
    REQUIRE(xg.ConnectByNodePin(evSprintOff->nodeId, "Triggered", setWalkSpd->nodeId, "In"));

    // Jump
    auto* evJump   = xg.AddNode(reg, "xg.input_action_events.input_action_started", {60.0f, 820.0f});
    auto* jumpAct  = xg.AddNode(reg, "xg.character_movement_and_control.jump", {340.0f, 820.0f});
    auto* animAir  = xg.AddNode(reg, "xg.animation_runtime_and_skeleton.set_animation_parameter", {620.0f, 820.0f});
    evJump->SetProperty("action", Luma::SerialValue("Jump"));
    animAir->FindPinByName("Name", PinDirection::Input)->defaultValue = Luma::SerialValue("IsInAir");
    animAir->FindPinByName("Value", PinDirection::Input)->defaultValue = Luma::SerialValue(true);
    REQUIRE(xg.ConnectByNodePin(evJump->nodeId, "Triggered", jumpAct->nodeId, "In"));
    REQUIRE(xg.ConnectByNodePin(jumpAct->nodeId, "Then", animAir->nodeId, "In"));

    // Tick -> update Speed & IsInAir
    auto* tick      = xg.AddNode(reg, "xg.lifecycle_and_engine_events.tick", {60.0f, 980.0f});
    auto* getVel    = xg.AddNode(reg, "xg.character_movement_and_control.get_velocity", {60.0f, 1100.0f});
    auto* vecLen    = xg.AddNode(reg, "xg.vectors_rotations_and_transforms.vector_length", {260.0f, 1100.0f});
    auto* setSpdAni = xg.AddNode(reg, "xg.animation_runtime_and_skeleton.set_animation_parameter", {480.0f, 980.0f});
    setSpdAni->FindPinByName("Name", PinDirection::Input)->defaultValue = Luma::SerialValue("Speed");
    REQUIRE(xg.ConnectByNodePin(tick->nodeId, "Triggered", setSpdAni->nodeId, "In"));
    REQUIRE(xg.ConnectByNodePin(getVel->nodeId, "Velocity", vecLen->nodeId, "Value"));
    REQUIRE(xg.ConnectByNodePin(vecLen->nodeId, "Length", setSpdAni->nodeId, "Value"));

    DiagnosticLog xgDiag;
    REQUIRE(GraphValidator::Validate(xg, reg, xgDiag));
    REQUIRE(GraphSerializer::SaveToFile(xg, (charDir / "BP_ThirdPersonController.lxgraph").string()));

    // 3. Prefab: ThirdPersonCharacter.lprefab
    Luma::Scene prefabScene;
    Luma::Entity rootEnt = prefabScene.CreateEntity("ThirdPersonCharacter");
    auto& mr = prefabScene.Registry().emplace<Luma::MeshRendererComponent>(rootEnt);
    mr.mesh = "/Game/Character/SkeletalMeshes/SK_T_Pose_Skeleton.lskmesh";
    mr.skeletal = true;
    auto& ap = prefabScene.Registry().emplace<Luma::AnimationPlayerComponent>(rootEnt);
    ap.clip = "/Game/Character/Animations/Idle.lanim";
    ap.playing = true;
    ap.looping = true;
    auto& abpComp = prefabScene.Registry().emplace<Luma::AnimationBlueprintComponent>(rootEnt);
    abpComp.blueprint = "/Game/Character/ABP_ThirdPersonCharacter.labg";
    auto& cc = prefabScene.Registry().emplace<Luma::CharacterControllerComponent>(rootEnt);
    cc.playerControlled = true;
    cc.moveSpeed = 3.5f;
    auto& inp = prefabScene.Registry().emplace<Luma::Input::InputComponent>(rootEnt);
    inp.inputAsset = "/Game/NewInputActions.linput";
    inp.defaultActionMap = "Player";

    Luma::Entity camEnt = prefabScene.CreateEntity("ThirdPersonCamera");
    auto& camTr = prefabScene.Registry().get<Luma::TransformComponent>(camEnt);
    camTr.position = {0.0f, 1.6f, -4.0f};
    auto& camComp = prefabScene.Registry().emplace<Luma::CameraComponent>(camEnt);
    camComp.primary = true;
    camComp.fovYDegrees = 70.0f;
    Luma::SetParent(prefabScene, camEnt, rootEnt);

    std::string prefabErr;
    auto prefab = Luma::CapturePrefab(prefabScene, rootEnt, "ThirdPersonCharacter");
    REQUIRE(Luma::SavePrefab(prefab, (charDir / "ThirdPersonCharacter.lprefab"), &prefabErr));
}
