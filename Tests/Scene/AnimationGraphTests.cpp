#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <algorithm>

#include "Luma/Scene/AnimationGraph.h"
#include "Luma/Scene/AnimationBlueprintDocument.h"
#include "Luma/Math/Transform.h"
#include "Luma/Material/GraphAssets.h"

using Catch::Approx;
using namespace Luma;

namespace {
LumaSkeletonData MakeSkeleton() {
    LumaSkeletonData skeleton;
    skeleton.name = "AnimationGraphTestSkeleton";
    skeleton.joints = {{"Root", -1, Math::Mat4::Identity()}};
    return skeleton;
}

LumaAnimationClipData MakeClip(const AssetId& skeletonId, f32 x) {
    LumaAnimationClipData clip;
    clip.name = "Sample";
    clip.durationSeconds = 1.0;
    clip.skeletonAsset = skeletonId;
    LumaAnimationTrack track;
    track.jointIndex = 0;
    track.translations = {{0.0, {x, 0.0f, 0.0f}}, {1.0, {x, 0.0f, 0.0f}}};
    clip.tracks.push_back(std::move(track));
    return clip;
}

AnimationGraphCompileContext MakeContext(const LumaSkeletonData& skeleton, const AssetId& skeletonId) {
    AnimationGraphCompileContext context;
    context.targetSkeleton = &skeleton;
    context.loadAnimation = [&skeleton, skeletonId](std::string_view path,
                                                    AnimationClipSourceData& result,
                                                    std::string*) {
        result.sourceSkeleton = skeleton;
        if (path == "Idle") result.clip = MakeClip(skeletonId, 0.0f);
        else if (path == "Walk") result.clip = MakeClip(skeletonId, 10.0f);
        else if (path == "Run") result.clip = MakeClip(skeletonId, 20.0f);
        else return false;
        return true;
    };
    return context;
}

TEST_CASE("LABG registry exposes validated metadata for implemented nodes", "[scene][animation][labg]") {
    const auto& registry = BuiltinAnimationNodeRegistry();
    const auto* blendSpace = registry.Find("BlendSpace2D");
    REQUIRE(blendSpace != nullptr);
    CHECK(blendSpace->runtimeImplemented);
    CHECK(blendSpace->iconReference == "labg.BlendSpace2D");
    REQUIRE(blendSpace->properties.size() == 4);

    AnimationNodeRegistry invalidRegistry;
    AnimationNodeDefinition invalid;
    invalid.type = "Invalid";
    invalid.displayName = "Invalid";
    invalid.properties.push_back({"enabled", AnimationGraphPropertyType::Boolean,
                                  MaterialGraph::PropertyValue(0.0f), false});
    std::string error;
    CHECK_FALSE(invalidRegistry.Register(std::move(invalid), &error));
    CHECK(error.find("wrong type") != std::string::npos);
}
}

TEST_CASE("LABG 1D Blend Space interpolates and clamps live float parameters", "[scene][animation][labg]") {
    const auto skeleton = MakeSkeleton();
    const AssetId skeletonId = MakeAssetIdFromKey("labg-test-skeleton");
    MaterialGraph::Graph graph;
    const auto blend = graph.AddNode("BlendSpace1D", {0.0f, 0.0f});
    auto* node = graph.Find(blend);
    node->properties["sampleCount"] = MaterialGraph::PropertyValue(2);
    node->properties["parameterX"] = MaterialGraph::PropertyValue("Speed");
    node->properties["defaultX"] = MaterialGraph::PropertyValue(0.5f);
    node->properties["sample_0_clip"] = MaterialGraph::PropertyValue("Idle");
    node->properties["sample_0_x"] = MaterialGraph::PropertyValue(0.0f);
    node->properties["sample_1_clip"] = MaterialGraph::PropertyValue("Walk");
    node->properties["sample_1_x"] = MaterialGraph::PropertyValue(1.0f);
    REQUIRE(graph.Connect({blend, 0}, {graph.OutputNode(), 0}, nullptr));

    CompiledAnimationGraph compiled;
    AnimationGraphDiagnostic diagnostic;
    REQUIRE(CompileAnimationGraph(graph, MakeContext(skeleton, skeletonId), compiled, &diagnostic));
    AnimationInstance instance;
    REQUIRE(instance.Initialize(std::move(compiled)));
    std::vector<Math::Mat4> pose;
    REQUIRE(instance.Evaluate(skeleton, 0.0, pose));
    REQUIRE(pose.size() == 1);
    Math::Vec3 translation, scale;
    Math::Quat rotation;
    REQUIRE(Math::DecomposeTRS(pose[0], translation, rotation, scale));
    CHECK(translation.x == Approx(5.0f));

    instance.SetFloatParameter("Speed", -1.0f);
    REQUIRE(instance.Evaluate(skeleton, 0.0, pose));
    REQUIRE(Math::DecomposeTRS(pose[0], translation, rotation, scale));
    CHECK(translation.x == Approx(0.0f));
}

TEST_CASE("LABG Sequence Player retargets a differently-named clip through the rig fallback",
          "[scene][animation][labg][rig]") {
    // Target and source skeletons name their single joint differently, so
    // name-based retargeting cannot match them (the Mixamo-vs-other case).
    LumaSkeletonData target;
    target.name = "Target";
    target.joints = {{"Pelvis", -1, Math::Mat4::Identity()}};
    LumaSkeletonData source;
    source.name = "Source";
    source.joints = {{"mixamorig:Hips", -1, Math::Mat4::Identity()}};
    const AssetId sourceId = MakeAssetIdFromKey("rig-fallback-source");

    MaterialGraph::Graph graph;
    const auto player = graph.AddNode("SequencePlayer", {0.0f, 0.0f});
    graph.Find(player)->properties["clip"] = MaterialGraph::PropertyValue("Walk");
    REQUIRE(graph.Connect({player, 0}, {graph.OutputNode(), 0}, nullptr));

    auto makeContext = [&](bool withRig) {
        AnimationGraphCompileContext context;
        context.targetSkeleton = &target;
        context.loadAnimation = [&](std::string_view, AnimationClipSourceData& result, std::string*) {
            result.sourceSkeleton = source;
            result.clip = MakeClip(sourceId, 10.0f);  // joint 0 == "mixamorig:Hips"
            return true;
        };
        if (withRig) {
            // Stand-in for the Luma-rig route: the lone joint maps onto the
            // target's joint 0.
            context.retargetThroughRig = [](const AnimationClipSourceData& src,
                                            LumaAnimationClipData& out, std::string*) {
                out = src.clip;
                return true;
            };
        }
        return context;
    };

    // Without the rig route, name-based retargeting fails the compile.
    CompiledAnimationGraph failCompiled;
    AnimationGraphDiagnostic failDiag;
    CHECK_FALSE(CompileAnimationGraph(graph, makeContext(false), failCompiled, &failDiag));

    // With it, the clip compiles and drives the target's own bone.
    CompiledAnimationGraph compiled;
    AnimationGraphDiagnostic diag;
    REQUIRE(CompileAnimationGraph(graph, makeContext(true), compiled, &diag));
    AnimationInstance instance;
    REQUIRE(instance.Initialize(std::move(compiled)));
    std::vector<Math::Mat4> pose;
    REQUIRE(instance.Evaluate(target, 0.0, pose));
    REQUIRE(pose.size() == 1);
    Math::Vec3 translation, scale;
    Math::Quat rotation;
    REQUIRE(Math::DecomposeTRS(pose[0], translation, rotation, scale));
    CHECK(translation.x == Approx(10.0f));
}

TEST_CASE("LABG 2D Blend Space evaluates barycentric sample weights", "[scene][animation][labg]") {
    const auto skeleton = MakeSkeleton();
    const AssetId skeletonId = MakeAssetIdFromKey("labg-test-skeleton-2d");
    MaterialGraph::Graph graph;
    const auto blend = graph.AddNode("BlendSpace2D", {0.0f, 0.0f});
    auto* node = graph.Find(blend);
    node->properties["sampleCount"] = MaterialGraph::PropertyValue(3);
    node->properties["parameterX"] = MaterialGraph::PropertyValue("Forward");
    node->properties["parameterY"] = MaterialGraph::PropertyValue("Right");
    node->properties["defaultX"] = MaterialGraph::PropertyValue(0.25f);
    node->properties["defaultY"] = MaterialGraph::PropertyValue(0.25f);
    node->properties["sample_0_clip"] = MaterialGraph::PropertyValue("Idle");
    node->properties["sample_0_x"] = MaterialGraph::PropertyValue(0.0f);
    node->properties["sample_0_y"] = MaterialGraph::PropertyValue(0.0f);
    node->properties["sample_1_clip"] = MaterialGraph::PropertyValue("Walk");
    node->properties["sample_1_x"] = MaterialGraph::PropertyValue(1.0f);
    node->properties["sample_1_y"] = MaterialGraph::PropertyValue(0.0f);
    node->properties["sample_2_clip"] = MaterialGraph::PropertyValue("Run");
    node->properties["sample_2_x"] = MaterialGraph::PropertyValue(0.0f);
    node->properties["sample_2_y"] = MaterialGraph::PropertyValue(1.0f);
    REQUIRE(graph.Connect({blend, 0}, {graph.OutputNode(), 0}, nullptr));

    CompiledAnimationGraph compiled;
    AnimationGraphDiagnostic diagnostic;
    REQUIRE(CompileAnimationGraph(graph, MakeContext(skeleton, skeletonId), compiled, &diagnostic));
    AnimationInstance instance;
    REQUIRE(instance.Initialize(std::move(compiled)));
    std::vector<Math::Mat4> pose;
    REQUIRE(instance.Evaluate(skeleton, 0.0, pose));
    Math::Vec3 translation, scale;
    Math::Quat rotation;
    REQUIRE(Math::DecomposeTRS(pose.at(0), translation, rotation, scale));
    CHECK(translation.x == Approx(7.5f));
}

TEST_CASE("LABG Sequence Evaluator and Bool Blend evaluate runtime parameters", "[scene][animation][labg]") {
    const auto skeleton = MakeSkeleton();
    const AssetId skeletonId = MakeAssetIdFromKey("labg-evaluator-bool-blend-skeleton");

    MaterialGraph::Graph evaluatorGraph;
    const auto time = evaluatorGraph.AddNode("FloatParameter", {0.0f, 0.0f});
    evaluatorGraph.Find(time)->properties["name"] = MaterialGraph::PropertyValue("SampleTime");
    const auto evaluator = evaluatorGraph.AddNode("SequenceEvaluator", {180.0f, 0.0f});
    evaluatorGraph.Find(evaluator)->properties["clip"] = MaterialGraph::PropertyValue("Walk");
    evaluatorGraph.Find(evaluator)->properties["looping"] = MaterialGraph::PropertyValue(false);
    REQUIRE(evaluatorGraph.Connect({time, 0}, {evaluator, 0}, nullptr));
    REQUIRE(evaluatorGraph.Connect({evaluator, 0}, {evaluatorGraph.OutputNode(), 0}, nullptr));
    CompiledAnimationGraph evaluatorCompiled;
    AnimationGraphDiagnostic diagnostic;
    REQUIRE(CompileAnimationGraph(evaluatorGraph, MakeContext(skeleton, skeletonId), evaluatorCompiled, &diagnostic));
    AnimationInstance evaluatorInstance;
    REQUIRE(evaluatorInstance.Initialize(std::move(evaluatorCompiled)));
    std::vector<Math::Mat4> pose;
    evaluatorInstance.SetFloatParameter("SampleTime", 0.75f);
    REQUIRE(evaluatorInstance.Evaluate(skeleton, 10.0, pose));
    CHECK(evaluatorInstance.PlaybackTime() == Approx(0.75));

    MaterialGraph::Graph blendGraph;
    const auto idle = blendGraph.AddNode("SequencePlayer", {0.0f, 0.0f});
    const auto walk = blendGraph.AddNode("SequencePlayer", {0.0f, 120.0f});
    const auto active = blendGraph.AddNode("BoolParameter", {0.0f, 240.0f});
    const auto blend = blendGraph.AddNode("BlendListByBool", {240.0f, 80.0f});
    blendGraph.Find(idle)->properties["clip"] = MaterialGraph::PropertyValue("Idle");
    blendGraph.Find(walk)->properties["clip"] = MaterialGraph::PropertyValue("Walk");
    blendGraph.Find(active)->properties["name"] = MaterialGraph::PropertyValue("IsMoving");
    blendGraph.Find(blend)->properties["blendTime"] = MaterialGraph::PropertyValue(0.2f);
    REQUIRE(blendGraph.Connect({idle, 0}, {blend, 0}, nullptr));
    REQUIRE(blendGraph.Connect({walk, 0}, {blend, 1}, nullptr));
    REQUIRE(blendGraph.Connect({active, 0}, {blend, 2}, nullptr));
    REQUIRE(blendGraph.Connect({blend, 0}, {blendGraph.OutputNode(), 0}, nullptr));
    CompiledAnimationGraph blendCompiled;
    REQUIRE(CompileAnimationGraph(blendGraph, MakeContext(skeleton, skeletonId), blendCompiled, &diagnostic));
    AnimationInstance blendInstance;
    REQUIRE(blendInstance.Initialize(std::move(blendCompiled)));
    REQUIRE(blendInstance.Evaluate(skeleton, 0.0, pose));
    Math::Vec3 translation, scale;
    Math::Quat rotation;
    REQUIRE(Math::DecomposeTRS(pose.at(0), translation, rotation, scale));
    CHECK(translation.x == Approx(0.0f));
    blendInstance.SetBooleanParameter("IsMoving", true);
    REQUIRE(blendInstance.Evaluate(skeleton, 0.1, pose));
    REQUIRE(Math::DecomposeTRS(pose.at(0), translation, rotation, scale));
    CHECK(translation.x == Approx(5.0f));
    REQUIRE(blendInstance.Evaluate(skeleton, 0.1, pose));
    REQUIRE(Math::DecomposeTRS(pose.at(0), translation, rotation, scale));
    CHECK(translation.x == Approx(10.0f));
}

TEST_CASE("LABG state machine crossfades automatic transitions and reports state weights", "[scene][animation][labg]") {
    const auto skeleton = MakeSkeleton();
    const AssetId skeletonId = MakeAssetIdFromKey("labg-state-test-skeleton");
    MaterialGraph::Graph graph;
    const auto idle = graph.AddNode("AnimationState", {0.0f, 0.0f});
    const auto walk = graph.AddNode("AnimationState", {240.0f, 0.0f});
    graph.Find(idle)->properties["name"] = MaterialGraph::PropertyValue("Idle");
    graph.Find(idle)->properties["clip"] = MaterialGraph::PropertyValue("Idle");
    graph.Find(idle)->properties["looping"] = MaterialGraph::PropertyValue(false);
    graph.Find(walk)->properties["name"] = MaterialGraph::PropertyValue("Walk");
    graph.Find(walk)->properties["clip"] = MaterialGraph::PropertyValue("Walk");
    const auto transition = graph.AddNode("Transition", {120.0f, 140.0f});
    graph.Find(transition)->properties["duration"] = MaterialGraph::PropertyValue(0.2f);
    graph.Find(transition)->properties["automatic"] = MaterialGraph::PropertyValue(true);
    graph.Find(transition)->properties["timeRemaining"] = MaterialGraph::PropertyValue(0.2f);
    REQUIRE(graph.Connect({idle, 0}, {graph.OutputNode(), 0}, nullptr));
    REQUIRE(graph.Connect({idle, 0}, {transition, 0}, nullptr));
    REQUIRE(graph.Connect({walk, 0}, {transition, 1}, nullptr));
    REQUIRE(graph.Connect({transition, 0}, {graph.OutputNode(), 1}, nullptr));

    CompiledAnimationGraph compiled;
    AnimationGraphDiagnostic diagnostic;
    REQUIRE(CompileAnimationGraph(graph, MakeContext(skeleton, skeletonId), compiled, &diagnostic));
    AnimationInstance instance;
    REQUIRE(instance.Initialize(std::move(compiled)));
    std::vector<Math::Mat4> pose;
    REQUIRE(instance.Evaluate(skeleton, 0.9, pose));
    REQUIRE(instance.Evaluate(skeleton, 0.1, pose));
    CHECK(instance.IsTransitionActive());
    CHECK(instance.StateWeight("Idle") == Approx(0.5f));
    CHECK(instance.StateWeight("Walk") == Approx(0.5f));
    CHECK(instance.TransitionElapsedTime() == Approx(0.1));
    REQUIRE(instance.Evaluate(skeleton, 0.1, pose));
    CHECK_FALSE(instance.IsTransitionActive());
    CHECK(instance.IsInState("Walk"));
    CHECK(instance.CurrentAnimationAssetPath() == "Walk");
}

TEST_CASE("LABG document owns persistent machine state and transition graphs", "[scene][animation][labg]") {
    AnimationBlueprintDocument document;
    auto* root = document.FindGraph(document.RootGraphId());
    REQUIRE(root);
    const auto machineNode = root->graph.AddNode("StateMachine", {120.0f, 80.0f});
    auto* machine = document.CreateOwnedGraph(root->id, machineNode,
        AnimationBlueprintGraphKind::StateMachine, "Locomotion");
    REQUIRE(machine);
    const u64 machineGraphId = machine->id;
    const auto entryCount = std::count_if(document.FindGraph(machineGraphId)->graph.Nodes().begin(), document.FindGraph(machineGraphId)->graph.Nodes().end(),
        [](const auto& node) { return node.type == "StateMachineEntry"; });
    CHECK(entryCount == 1);

    const auto stateNode = document.FindGraph(machineGraphId)->graph.AddNode("AnimationState", {300.0f, 80.0f});
    auto* statePose = document.CreateOwnedGraph(machineGraphId, stateNode,
        AnimationBlueprintGraphKind::StatePose, "Idle");
    REQUIRE(statePose);
    CHECK(statePose->graph.Find(statePose->graph.OutputNode())->type == "AnimationPoseOutput");
    const auto transitionNode = document.FindGraph(machineGraphId)->graph.AddNode("Transition", {500.0f, 160.0f});
    auto* rule = document.CreateOwnedGraph(machineGraphId, transitionNode,
        AnimationBlueprintGraphKind::TransitionRule, "IdleToWalk");
    REQUIRE(rule);
    const auto* result = rule->graph.Find(rule->graph.OutputNode());
    REQUIRE(result);
    CHECK(result->type == "TransitionResult");
    CHECK_FALSE(result->properties.at("defaultValue").AsBool());
    CHECK(document.Validate());

    const std::string serialized = document.ToJsonText();
    REQUIRE_FALSE(serialized.empty());
    AnimationBlueprintDocument restored;
    std::string error;
    INFO(error);
    REQUIRE(AnimationBlueprintDocument::FromJsonText(serialized, restored, &error));
    CHECK(restored.Graphs().size() == 4);
    CHECK(restored.FindOwnedGraph(machineGraphId, stateNode, AnimationBlueprintGraphKind::StatePose) != nullptr);
    CHECK(restored.FindOwnedGraph(machineGraphId, transitionNode, AnimationBlueprintGraphKind::TransitionRule) != nullptr);
    CHECK(restored.Validate(&error));

    MaterialGraph::Graph legacyGraph;
    const auto legacyNode = legacyGraph.AddNode("ReferencePose", {20.0f, 30.0f});
    REQUIRE(legacyGraph.Connect({legacyNode, 0}, {legacyGraph.OutputNode(), 0}, nullptr));
    AnimationBlueprintDocument migrated;
    REQUIRE(AnimationBlueprintDocument::FromJsonText(Material::GraphToJsonText(legacyGraph), migrated, &error));
    CHECK(migrated.Graphs().size() == 1);
    CHECK(migrated.FindGraph(migrated.RootGraphId())->graph.Find(legacyNode) != nullptr);
}

TEST_CASE("LABG compiled nested state machine evaluates per-state poses and crossfades", "[scene][animation][labg]") {
    const auto skeleton = MakeSkeleton();
    const AssetId skeletonId = MakeAssetIdFromKey("labg-nested-state-test-skeleton");
    AnimationBlueprintDocument document;
    auto* root = document.FindGraph(document.RootGraphId());
    REQUIRE(root);
    const auto machineNode = root->graph.AddNode("StateMachine", {100.0f, 60.0f});
    root->graph.Find(machineNode)->properties["name"] = MaterialGraph::PropertyValue("Locomotion");
    auto* machine = document.CreateOwnedGraph(root->id, machineNode,
        AnimationBlueprintGraphKind::StateMachine, "Locomotion");
    REQUIRE(machine);
    const u64 machineGraphId = machine->id;
    auto* rootGraph = document.FindGraph(document.RootGraphId());
    REQUIRE(rootGraph->graph.Connect({machineNode, 0}, {rootGraph->graph.OutputNode(), 0}, nullptr));

    MaterialGraph::NodeId states[2]{};
    const char* names[] = {"Idle", "Walk"};
    const char* clips[] = {"Idle", "Walk"};
    for (int i = 0; i < 2; ++i) {
        states[i] = document.FindGraph(machineGraphId)->graph.AddNode("AnimationState", {250.0f + i * 240.0f, 80.0f});
        auto* state = document.FindGraph(machineGraphId)->graph.Find(states[i]);
        state->properties["name"] = MaterialGraph::PropertyValue(names[i]);
        state->properties["looping"] = MaterialGraph::PropertyValue(false);
        auto* pose = document.CreateOwnedGraph(machineGraphId, states[i], AnimationBlueprintGraphKind::StatePose, names[i]);
        REQUIRE(pose);
        const auto player = pose->graph.AddNode("SequencePlayer", {100.0f, 100.0f});
        pose->graph.Find(player)->properties["clip"] = MaterialGraph::PropertyValue(clips[i]);
        pose->graph.Find(player)->properties["looping"] = MaterialGraph::PropertyValue(false);
        REQUIRE(pose->graph.Connect({player, 0}, {pose->graph.OutputNode(), 0}, nullptr));
    }
    const auto entry = std::find_if(document.FindGraph(machineGraphId)->graph.Nodes().begin(), document.FindGraph(machineGraphId)->graph.Nodes().end(),
        [](const auto& node) { return node.type == "StateMachineEntry"; });
    REQUIRE(entry != document.FindGraph(machineGraphId)->graph.Nodes().end());
    REQUIRE(document.FindGraph(machineGraphId)->graph.Connect({entry->id, 0}, {states[0], 0}, nullptr));
    const auto transitionNode = document.FindGraph(machineGraphId)->graph.AddNode("Transition", {370.0f, 180.0f});
    auto* transition = document.FindGraph(machineGraphId)->graph.Find(transitionNode);
    transition->properties["duration"] = MaterialGraph::PropertyValue(0.2f);
    transition->properties["priority"] = MaterialGraph::PropertyValue(1);
    auto* rule = document.CreateOwnedGraph(machineGraphId, transitionNode,
        AnimationBlueprintGraphKind::TransitionRule, "IdleToWalk");
    REQUIRE(rule);
    const auto parameter = rule->graph.AddNode("BoolParameter", {80.0f, 90.0f});
    rule->graph.Find(parameter)->properties["name"] = MaterialGraph::PropertyValue("ShouldWalk");
    REQUIRE(rule->graph.Connect({parameter, 0}, {rule->graph.OutputNode(), 0}, nullptr));
    REQUIRE(document.FindGraph(machineGraphId)->graph.Connect({states[0], 0}, {transitionNode, 0}, nullptr));
    REQUIRE(document.FindGraph(machineGraphId)->graph.Connect({transitionNode, 0}, {states[1], 0}, nullptr));

    CompiledAnimationGraph compiled;
    AnimationGraphDiagnostic diagnostic;
    REQUIRE(CompileAnimationBlueprintDocument(document, MakeContext(skeleton, skeletonId), compiled, &diagnostic));
    CHECK(compiled.stateMachine);
    CHECK(compiled.states.size() == 2);
    REQUIRE(compiled.transitions.size() == 1);
    CHECK(compiled.transitions[0].priority == 1);
    AnimationInstance instance;
    REQUIRE(instance.Initialize(std::move(compiled)));
    std::vector<Math::Mat4> pose;
    REQUIRE(instance.Evaluate(skeleton, 0.0, pose));
    Math::Vec3 translation, scale;
    Math::Quat rotation;
    REQUIRE(Math::DecomposeTRS(pose.at(0), translation, rotation, scale));
    CHECK(translation.x == Approx(0.0f));
    REQUIRE(instance.Evaluate(skeleton, 0.1, pose));
    CHECK_FALSE(instance.IsTransitionActive());
    instance.SetBooleanParameter("ShouldWalk", true);
    REQUIRE(instance.Evaluate(skeleton, 0.1, pose));
    CHECK(instance.IsTransitionActive());
    CHECK(instance.StateWeight("Walk") == Approx(0.5f));
    REQUIRE(instance.Evaluate(skeleton, 0.1, pose));
    CHECK_FALSE(instance.IsTransitionActive());
    CHECK(instance.IsInState("Walk"));
    REQUIRE(Math::DecomposeTRS(pose.at(0), translation, rotation, scale));
    CHECK(translation.x == Approx(10.0f));
}

TEST_CASE("LABG document persists typed animation variables with stable ids", "[scene][animation][labg]") {
    AnimationBlueprintDocument document;
    auto* grounded = document.AddVariable("bGrounded", AnimationVariableType::Boolean);
    REQUIRE(grounded != nullptr);
    const u64 groundedId = grounded->id;
    auto* speed = document.AddVariable("Speed", AnimationVariableType::Float);
    REQUIRE(speed != nullptr);
    const u64 speedId = speed->id;
    REQUIRE(document.SetVariableDefault(groundedId, MaterialGraph::PropertyValue(true)));
    REQUIRE(document.SetVariableDefault(speedId, MaterialGraph::PropertyValue(125.0f)));
    REQUIRE(document.RenameVariable(speedId, "GroundSpeed"));
    CHECK(document.FindVariable("GroundSpeed")->id == speedId);
    CHECK_FALSE(document.AddVariable("GroundSpeed", AnimationVariableType::Float));

    AnimationBlueprintDocument restored;
    std::string error;
    REQUIRE(AnimationBlueprintDocument::FromJsonText(document.ToJsonText(), restored, &error));
    REQUIRE(restored.FindVariable(groundedId));
    REQUIRE(restored.FindVariable(speedId));
    CHECK(restored.FindVariable(groundedId)->defaultValue.AsBool());
    CHECK(restored.FindVariable(speedId)->name == "GroundSpeed");
    CHECK(restored.FindVariable(speedId)->defaultValue.AsFloat() == Approx(125.0));
    CHECK(restored.Validate(&error));
}

TEST_CASE("LABG transition rules compose Boolean variables and float comparisons", "[scene][animation][labg]") {
    const auto skeleton = MakeSkeleton();
    const AssetId skeletonId = MakeAssetIdFromKey("labg-transition-expression-skeleton");
    AnimationBlueprintDocument document;
    const auto* grounded = document.AddVariable("bGrounded", AnimationVariableType::Boolean);
    REQUIRE(grounded);
    const u64 groundedId = grounded->id;
    const auto* speed = document.AddVariable("Speed", AnimationVariableType::Float);
    REQUIRE(speed);
    const u64 speedId = speed->id;

    auto* root = document.FindGraph(document.RootGraphId());
    REQUIRE(root);
    const auto machineNode = root->graph.AddNode("StateMachine", {100.0f, 60.0f});
    auto* machine = document.CreateOwnedGraph(root->id, machineNode,
        AnimationBlueprintGraphKind::StateMachine, "Locomotion");
    REQUIRE(machine);
    const u64 machineId = machine->id;
    root = document.FindGraph(document.RootGraphId());
    REQUIRE(root);
    REQUIRE(root->graph.Connect({machineNode, 0}, {root->graph.OutputNode(), 0}, nullptr));

    MaterialGraph::NodeId states[2]{};
    const char* stateNames[] = {"Idle", "Walk"};
    const char* clips[] = {"Idle", "Walk"};
    for (usize index = 0; index < 2; ++index) {
        auto* machineGraph = document.FindGraph(machineId);
        states[index] = machineGraph->graph.AddNode("AnimationState", {240.0f + index * 220.0f, 90.0f});
        machineGraph->graph.Find(states[index])->properties["name"] =
            MaterialGraph::PropertyValue(stateNames[index]);
        auto* pose = document.CreateOwnedGraph(machineId, states[index],
            AnimationBlueprintGraphKind::StatePose, stateNames[index]);
        REQUIRE(pose);
        const auto player = pose->graph.AddNode("SequencePlayer", {80.0f, 80.0f});
        pose->graph.Find(player)->properties["clip"] = MaterialGraph::PropertyValue(clips[index]);
        REQUIRE(pose->graph.Connect({player, 0}, {pose->graph.OutputNode(), 0}, nullptr));
    }
    const auto entry = std::find_if(document.FindGraph(machineId)->graph.Nodes().begin(),
                                    document.FindGraph(machineId)->graph.Nodes().end(),
        [](const auto& node) { return node.type == "StateMachineEntry"; });
    REQUIRE(entry != document.FindGraph(machineId)->graph.Nodes().end());
    REQUIRE(document.FindGraph(machineId)->graph.Connect({entry->id, 0}, {states[0], 0}, nullptr));

    const auto transition = document.FindGraph(machineId)->graph.AddNode("Transition", {350.0f, 180.0f});
    document.FindGraph(machineId)->graph.Find(transition)->properties["duration"] = MaterialGraph::PropertyValue(0.0f);
    REQUIRE(document.FindGraph(machineId)->graph.Connect({states[0], 0}, {transition, 0}, nullptr));
    REQUIRE(document.FindGraph(machineId)->graph.Connect({transition, 0}, {states[1], 0}, nullptr));
    auto* rule = document.CreateOwnedGraph(machineId, transition,
        AnimationBlueprintGraphKind::TransitionRule, "IdleToWalk");
    REQUIRE(rule);
    const auto speedGetter = rule->graph.AddNode("FloatParameter", {40.0f, 40.0f});
    rule->graph.Find(speedGetter)->properties["variableId"] = MaterialGraph::PropertyValue(static_cast<i64>(speedId));
    rule->graph.Find(speedGetter)->properties["name"] = MaterialGraph::PropertyValue("Speed");
    const auto compare = rule->graph.AddNode("FloatGreater", {220.0f, 40.0f});
    rule->graph.Find(compare)->properties["defaultB"] = MaterialGraph::PropertyValue(0.5f);
    const auto groundedGetter = rule->graph.AddNode("BoolParameter", {220.0f, 150.0f});
    rule->graph.Find(groundedGetter)->properties["variableId"] = MaterialGraph::PropertyValue(static_cast<i64>(groundedId));
    rule->graph.Find(groundedGetter)->properties["name"] = MaterialGraph::PropertyValue("bGrounded");
    const auto both = rule->graph.AddNode("BoolAnd", {420.0f, 80.0f});
    const auto remaining = rule->graph.AddNode("TimeRemainingRatio", {220.0f, 240.0f});
    const auto nearEnd = rule->graph.AddNode("FloatLess", {420.0f, 220.0f});
    rule->graph.Find(nearEnd)->properties["defaultB"] = MaterialGraph::PropertyValue(1.0f);
    const auto all = rule->graph.AddNode("BoolAnd", {610.0f, 120.0f});
    REQUIRE(rule->graph.Connect({speedGetter, 0}, {compare, 0}, nullptr));
    REQUIRE(rule->graph.Connect({compare, 0}, {both, 0}, nullptr));
    REQUIRE(rule->graph.Connect({groundedGetter, 0}, {both, 1}, nullptr));
    REQUIRE(rule->graph.Connect({remaining, 0}, {nearEnd, 0}, nullptr));
    REQUIRE(rule->graph.Connect({both, 0}, {all, 0}, nullptr));
    REQUIRE(rule->graph.Connect({nearEnd, 0}, {all, 1}, nullptr));
    REQUIRE(rule->graph.Connect({all, 0}, {rule->graph.OutputNode(), 0}, nullptr));

    CompiledAnimationGraph compiled;
    AnimationGraphDiagnostic diagnostic;
    INFO(diagnostic.message);
    REQUIRE(CompileAnimationBlueprintDocument(document, MakeContext(skeleton, skeletonId),
                                              compiled, &diagnostic));
    AnimationInstance instance;
    REQUIRE(instance.Initialize(std::move(compiled)));
    std::vector<Math::Mat4> pose;
    instance.SetFloatParameter("Speed", 1.0f);
    instance.SetBooleanParameter("bGrounded", false);
    REQUIRE(instance.Evaluate(skeleton, 0.0, pose));
    CHECK(instance.IsInState("Idle"));
    instance.SetBooleanParameter("bGrounded", true);
    REQUIRE(instance.Evaluate(skeleton, 0.1, pose));
    CHECK(instance.IsInState("Walk"));
}

