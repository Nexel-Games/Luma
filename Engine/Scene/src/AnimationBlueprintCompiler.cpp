#include "Luma/Scene/AnimationGraph.h"

#include <algorithm>
#include <cmath>
#include <memory>

namespace Luma {
namespace {
void SetDiagnostic(AnimationGraphDiagnostic* diagnostic, MaterialGraph::NodeId node, std::string message) {
    if (diagnostic) { diagnostic->node = node; diagnostic->message = std::move(message); }
}

bool ReadOptionalFloat(const MaterialGraph::Node& node, const char* name, f32 fallback, f32& value) {
    const auto it = node.properties.find(name);
    value = it == node.properties.end() ? fallback : static_cast<f32>(it->second.AsFloat());
    return std::isfinite(value);
}

AnimationBlendCurve ReadCurve(const MaterialGraph::Node& node) {
    const auto it = node.properties.find("blendCurve");
    if (it == node.properties.end()) return AnimationBlendCurve::Cubic;
    const auto text = it->second.AsString();
    if (text == "Linear") return AnimationBlendCurve::Linear;
    if (text == "EaseIn") return AnimationBlendCurve::EaseIn;
    if (text == "EaseOut") return AnimationBlendCurve::EaseOut;
    if (text == "EaseInOut") return AnimationBlendCurve::EaseInOut;
    if (text == "Cubic") return AnimationBlendCurve::Cubic;
    const i64 value = it->second.AsInt();
    if (value >= 0 && value <= static_cast<i64>(AnimationBlendCurve::Cubic))
        return static_cast<AnimationBlendCurve>(value);
    return AnimationBlendCurve::Cubic;
}

std::shared_ptr<CompiledAnimationTransitionRule> RuleConstant(bool value) {
    auto rule = std::make_shared<CompiledAnimationTransitionRule>();
    rule->operation = AnimationTransitionRuleOp::BooleanConstant;
    rule->booleanValue = value;
    return rule;
}

std::shared_ptr<CompiledAnimationTransitionRule> RuleConstant(f32 value) {
    auto rule = std::make_shared<CompiledAnimationTransitionRule>();
    rule->operation = AnimationTransitionRuleOp::FloatConstant;
    rule->floatValue = value;
    return rule;
}

const AnimationBlueprintVariable* ResolveVariable(const AnimationBlueprintDocument& document,
                                                   const MaterialGraph::Node& node,
                                                   AnimationVariableType expected,
                                                   AnimationGraphDiagnostic* diagnostic) {
    const auto id = node.properties.find("variableId");
    const AnimationBlueprintVariable* variable = nullptr;
    if (id != node.properties.end() && id->second.AsInt() > 0)
        variable = document.FindVariable(static_cast<u64>(id->second.AsInt()));
    else if (const auto name = node.properties.find("name"); name != node.properties.end())
        variable = document.FindVariable(name->second.AsString());
    if (id != node.properties.end() && id->second.AsInt() > 0 && !variable) {
        SetDiagnostic(diagnostic, node.id, "Animation variable getter references a variable that no longer exists");
        return nullptr;
    }
    if (variable && variable->type != expected) {
        SetDiagnostic(diagnostic, node.id, "Animation variable getter type does not match its variable declaration");
        return nullptr;
    }
    return variable;
}

std::shared_ptr<CompiledAnimationTransitionRule> CompileFloatRule(
    const MaterialGraph::Graph& graph, const AnimationBlueprintDocument& document,
    MaterialGraph::PinRef source, AnimationGraphDiagnostic* diagnostic, usize depth);

std::shared_ptr<CompiledAnimationTransitionRule> CompileBooleanRule(
    const MaterialGraph::Graph& graph, const AnimationBlueprintDocument& document,
    MaterialGraph::PinRef source, AnimationGraphDiagnostic* diagnostic, usize depth) {
    if (depth > graph.Nodes().size()) {
        SetDiagnostic(diagnostic, source.node, "Transition rule contains a cycle");
        return nullptr;
    }
    const auto* node = graph.Find(source.node);
    if (!node || source.pin != 0) {
        SetDiagnostic(diagnostic, source.node, "Transition rule has an invalid Boolean source");
        return nullptr;
    }
    auto unaryBoolean = [&](AnimationTransitionRuleOp operation, const char* property) {
        auto rule = std::make_shared<CompiledAnimationTransitionRule>();
        rule->operation = operation;
        if (const auto input = graph.Source({node->id, 0}))
            rule->left = CompileBooleanRule(graph, document, *input, diagnostic, depth + 1);
        else {
            const auto value = node->properties.find(property);
            rule->left = RuleConstant(value != node->properties.end() && value->second.AsBool());
        }
        return rule->left ? rule : std::shared_ptr<CompiledAnimationTransitionRule>{};
    };
    auto binaryBoolean = [&](AnimationTransitionRuleOp operation) {
        auto rule = std::make_shared<CompiledAnimationTransitionRule>();
        rule->operation = operation;
        if (const auto input = graph.Source({node->id, 0}))
            rule->left = CompileBooleanRule(graph, document, *input, diagnostic, depth + 1);
        else {
            const auto value = node->properties.find("defaultA");
            rule->left = RuleConstant(value != node->properties.end() && value->second.AsBool());
        }
        if (const auto input = graph.Source({node->id, 1}))
            rule->right = CompileBooleanRule(graph, document, *input, diagnostic, depth + 1);
        else {
            const auto value = node->properties.find("defaultB");
            rule->right = RuleConstant(value != node->properties.end() && value->second.AsBool());
        }
        return rule->left && rule->right ? rule : std::shared_ptr<CompiledAnimationTransitionRule>{};
    };
    if (node->type == "BoolParameter") {
        const auto* variable = ResolveVariable(document, *node, AnimationVariableType::Boolean, diagnostic);
        const auto legacyName = node->properties.contains("name")
            ? node->properties.at("name").AsString() : std::string{};
        if (!variable && ((node->properties.contains("variableId") &&
                           node->properties.at("variableId").AsInt() > 0) ||
                          document.FindVariable(legacyName) != nullptr)) return nullptr;
        const auto name = variable ? variable->name : legacyName;
        if (name.empty()) {
            SetDiagnostic(diagnostic, node->id, "Boolean Parameter requires a variable name");
            return nullptr;
        }
        auto rule = std::make_shared<CompiledAnimationTransitionRule>();
        rule->operation = AnimationTransitionRuleOp::BooleanParameter;
        rule->parameter = name;
        rule->booleanValue = variable ? variable->defaultValue.AsBool() :
            (node->properties.contains("defaultValue") && node->properties.at("defaultValue").AsBool());
        return rule;
    }
    if (node->type == "AnimationFinished") {
        auto rule = std::make_shared<CompiledAnimationTransitionRule>();
        rule->operation = AnimationTransitionRuleOp::AnimationFinished;
        return rule;
    }
    if (node->type == "BoolNot") return unaryBoolean(AnimationTransitionRuleOp::BooleanNot, "defaultValue");
    if (node->type == "BoolAnd") return binaryBoolean(AnimationTransitionRuleOp::BooleanAnd);
    if (node->type == "BoolOr") return binaryBoolean(AnimationTransitionRuleOp::BooleanOr);

    AnimationTransitionRuleOp comparison;
    if (node->type == "FloatGreater") comparison = AnimationTransitionRuleOp::FloatGreater;
    else if (node->type == "FloatGreaterEqual") comparison = AnimationTransitionRuleOp::FloatGreaterEqual;
    else if (node->type == "FloatLess") comparison = AnimationTransitionRuleOp::FloatLess;
    else if (node->type == "FloatLessEqual") comparison = AnimationTransitionRuleOp::FloatLessEqual;
    else if (node->type == "FloatEqual") comparison = AnimationTransitionRuleOp::FloatEqual;
    else {
        SetDiagnostic(diagnostic, node->id, "Node does not produce a Boolean transition-rule value");
        return nullptr;
    }
    auto rule = std::make_shared<CompiledAnimationTransitionRule>();
    rule->operation = comparison;
    if (const auto input = graph.Source({node->id, 0}))
        rule->left = CompileFloatRule(graph, document, *input, diagnostic, depth + 1);
    else {
        const auto value = node->properties.find("defaultA");
        rule->left = RuleConstant(static_cast<f32>(value == node->properties.end() ? 0.0 : value->second.AsFloat()));
    }
    if (const auto input = graph.Source({node->id, 1}))
        rule->right = CompileFloatRule(graph, document, *input, diagnostic, depth + 1);
    else {
        const auto value = node->properties.find("defaultB");
        rule->right = RuleConstant(static_cast<f32>(value == node->properties.end() ? 0.0 : value->second.AsFloat()));
    }
    return rule->left && rule->right ? rule : nullptr;
}

std::shared_ptr<CompiledAnimationTransitionRule> CompileFloatRule(
    const MaterialGraph::Graph& graph, const AnimationBlueprintDocument& document,
    MaterialGraph::PinRef source, AnimationGraphDiagnostic* diagnostic, usize depth) {
    if (depth > graph.Nodes().size()) {
        SetDiagnostic(diagnostic, source.node, "Transition rule contains a cycle");
        return nullptr;
    }
    const auto* node = graph.Find(source.node);
    if (!node || source.pin != 0) {
        SetDiagnostic(diagnostic, source.node, "Transition comparison input has an invalid float source");
        return nullptr;
    }
    AnimationTransitionRuleOp queryOperation;
    if (node->type == "StateElapsedTime") queryOperation = AnimationTransitionRuleOp::StateElapsedTime;
    else if (node->type == "TimeRemaining") queryOperation = AnimationTransitionRuleOp::TimeRemaining;
    else if (node->type == "TimeRemainingRatio") queryOperation = AnimationTransitionRuleOp::TimeRemainingRatio;
    else queryOperation = AnimationTransitionRuleOp::FloatConstant;
    if (node->type == "StateElapsedTime" || node->type == "TimeRemaining" ||
        node->type == "TimeRemainingRatio") {
        auto rule = std::make_shared<CompiledAnimationTransitionRule>();
        rule->operation = queryOperation;
        return rule;
    }
    if (node->type != "FloatParameter") {
        SetDiagnostic(diagnostic, source.node,
                      "Transition comparison inputs require Float Parameter or state timing values");
        return nullptr;
    }
    const auto* variable = ResolveVariable(document, *node, AnimationVariableType::Float, diagnostic);
    const auto legacyName = node->properties.contains("name")
        ? node->properties.at("name").AsString() : std::string{};
    if (!variable && ((node->properties.contains("variableId") &&
                       node->properties.at("variableId").AsInt() > 0) ||
                      document.FindVariable(legacyName) != nullptr)) return nullptr;
    const auto name = variable ? variable->name : legacyName;
    if (name.empty()) {
        SetDiagnostic(diagnostic, node->id, "Float Parameter requires a variable name");
        return nullptr;
    }
    auto rule = std::make_shared<CompiledAnimationTransitionRule>();
    rule->operation = AnimationTransitionRuleOp::FloatParameter;
    rule->parameter = name;
    rule->floatValue = variable ? static_cast<f32>(variable->defaultValue.AsFloat()) :
        static_cast<f32>(node->properties.contains("defaultValue")
            ? node->properties.at("defaultValue").AsFloat() : 0.0);
    return rule;
}
} // namespace

bool CompileAnimationBlueprintDocument(const AnimationBlueprintDocument& document,
                                       const AnimationGraphCompileContext& context,
                                       CompiledAnimationGraph& compiled,
                                       AnimationGraphDiagnostic* diagnostic) {
    compiled = {};
    if (diagnostic) *diagnostic = {};
    std::string validation;
    if (!document.Validate(&validation)) {
        SetDiagnostic(diagnostic, 0, validation);
        return false;
    }
    const auto* root = document.FindGraph(document.RootGraphId());
    if (!root) {
        SetDiagnostic(diagnostic, 0, "Animation Blueprint root graph is missing");
        return false;
    }
    const auto* output = root->graph.Find(root->graph.OutputNode());
    const auto machineInput = output ? root->graph.Source({output->id, 0}) : std::nullopt;
    const auto* machineNode = machineInput ? root->graph.Find(machineInput->node) : nullptr;
    if (!machineNode || machineNode->type != "StateMachine")
        return CompileAnimationGraph(root->graph, context, compiled, diagnostic);
    if (machineInput->pin != 0) {
        SetDiagnostic(diagnostic, machineNode->id, "State Machine must connect through its Pose output");
        return false;
    }
    const auto* machine = document.FindOwnedGraph(root->id, machineNode->id,
                                                   AnimationBlueprintGraphKind::StateMachine);
    if (!machine) {
        SetDiagnostic(diagnostic, machineNode->id, "State Machine has no owned graph definition");
        return false;
    }
    if (context.targetSkeleton == nullptr || !context.targetSkeleton->IsValid()) {
        SetDiagnostic(diagnostic, machineNode->id, "A valid target skeleton is required");
        return false;
    }
    MaterialGraph::NodeId entryId = 0;
    for (const auto& node : machine->graph.Nodes()) if (node.type == "StateMachineEntry") entryId = node.id;
    if (entryId == 0) {
        SetDiagnostic(diagnostic, machineNode->id, "State Machine graph has no Entry node");
        return false;
    }
    MaterialGraph::NodeId initialState = 0;
    for (const auto& link : machine->graph.Links())
        if (link.from.node == entryId && link.from.pin == 0) {
            const auto* destination = machine->graph.Find(link.to.node);
            if (destination && destination->type == "AnimationState") initialState = destination->id;
        }
    if (initialState == 0) {
        SetDiagnostic(diagnostic, entryId, "Connect Entry to the initial animation state");
        return false;
    }
    compiled.stateMachine = true;
    compiled.outputSource = machineNode->id;
    compiled.initialState = initialState;
    compiled.animationAssetPath = machineNode->properties.contains("name")
        ? machineNode->properties.at("name").AsString() : "State Machine";
    for (const auto& node : machine->graph.Nodes()) {
        if (node.type != "AnimationState") continue;
        CompiledAnimationState state;
        state.node = node.id;
        state.name = node.properties.contains("name") ? node.properties.at("name").AsString()
                                                        : "State_" + std::to_string(node.id);
        if (state.name.empty()) {
            SetDiagnostic(diagnostic, node.id, "Animation State name cannot be empty");
            return false;
        }
        if (std::any_of(compiled.states.begin(), compiled.states.end(), [&](const auto& s) { return s.name == state.name; })) {
            SetDiagnostic(diagnostic, node.id, "Animation State names must be unique within a machine");
            return false;
        }
        state.looping = !node.properties.contains("looping") || node.properties.at("looping").AsBool();
        state.alwaysResetOnEntry = !node.properties.contains("alwaysResetOnEntry") ||
                                   node.properties.at("alwaysResetOnEntry").AsBool();
        if (!ReadOptionalFloat(node, "playRate", 1.0f, state.playRate) || state.playRate < 0.0f || state.playRate > 100.0f) {
            SetDiagnostic(diagnostic, node.id, "State play rate must be between 0 and 100");
            return false;
        }
        const auto* pose = document.FindOwnedGraph(machine->id, node.id, AnimationBlueprintGraphKind::StatePose);
        if (!pose) {
            SetDiagnostic(diagnostic, node.id, "Animation State has no owned pose graph");
            return false;
        }
        auto poseGraph = std::make_shared<CompiledAnimationGraph>();
        if (!CompileAnimationGraph(pose->graph, context, *poseGraph, diagnostic)) return false;
        if (poseGraph->stateMachine || !poseGraph->states.empty()) {
            SetDiagnostic(diagnostic, node.id, "Nested state machines inside state pose graphs are not supported yet");
            return false;
        }
        state.animationAssetPath = poseGraph->animationAssetPath;
        state.animation = poseGraph->animation;
        state.poseGraph = std::move(poseGraph);
        compiled.states.push_back(std::move(state));
    }
    const auto initial = std::find_if(compiled.states.begin(), compiled.states.end(),
        [initialState](const auto& state) { return state.node == initialState; });
    if (initial == compiled.states.end()) {
        SetDiagnostic(diagnostic, entryId, "Entry connects to an invalid state");
        return false;
    }
    compiled.hasAnimation = initial->poseGraph->hasAnimation;
    compiled.animation = initial->poseGraph->animation;
    compiled.animationAssetPath = initial->animationAssetPath;
    compiled.looping = initial->poseGraph->looping;
    compiled.playRate = initial->playRate * initial->poseGraph->playRate;

    for (const auto& node : machine->graph.Nodes()) {
        if (node.type != "Transition") continue;
        const auto from = machine->graph.Source({node.id, 0});
        const auto to = std::find_if(machine->graph.Links().begin(), machine->graph.Links().end(),
            [&node](const auto& link) { return link.from.node == node.id && link.from.pin == 0; });
        if (!from || to == machine->graph.Links().end()) {
            SetDiagnostic(diagnostic, node.id, "Transition must connect a source and destination state");
            return false;
        }
        const auto* fromNode = machine->graph.Find(from->node);
        const auto* toNode = machine->graph.Find(to->to.node);
        if (!fromNode || !toNode || fromNode->type != "AnimationState" || toNode->type != "AnimationState") {
            SetDiagnostic(diagnostic, node.id, "Transition endpoints must be valid animation states");
            return false;
        }
        CompiledAnimationTransition transition;
        transition.node = node.id;
        transition.fromState = fromNode->id;
        transition.toState = toNode->id;
        transition.enabled = !node.properties.contains("enabled") || node.properties.at("enabled").AsBool();
        transition.blendDuration = node.properties.contains("duration")
            ? static_cast<f32>(node.properties.at("duration").AsFloat()) : 0.2f;
        transition.priority = node.properties.contains("priority")
            ? static_cast<i32>(node.properties.at("priority").AsInt()) : 0;
        transition.automatic = node.properties.contains("automatic") && node.properties.at("automatic").AsBool();
        transition.automaticTimeRemaining = node.properties.contains("timeRemaining")
            ? static_cast<f32>(node.properties.at("timeRemaining").AsFloat()) : 0.0f;
        transition.blendCurve = ReadCurve(node);
        if (!std::isfinite(transition.blendDuration) || transition.blendDuration < 0.0f || transition.blendDuration > 60.0f ||
            !std::isfinite(transition.automaticTimeRemaining) || transition.automaticTimeRemaining < 0.0f) {
            SetDiagnostic(diagnostic, node.id, "Transition timing values are invalid");
            return false;
        }
        const auto* rule = document.FindOwnedGraph(machine->id, node.id, AnimationBlueprintGraphKind::TransitionRule);
        if (!rule) {
            SetDiagnostic(diagnostic, node.id, "Transition has no owned rule graph");
            return false;
        }
        const auto* result = rule->graph.Find(rule->graph.OutputNode());
        if (!result || result->type != "TransitionResult") {
            SetDiagnostic(diagnostic, node.id, "Transition rule graph has no Boolean result node");
            return false;
        }
        transition.conditionValue = false;
        transition.ruleConstant = true;
        if (const auto ruleSource = rule->graph.Source({result->id, 0})) {
            if (!rule->graph.FindCycle().empty()) {
                SetDiagnostic(diagnostic, result->id, "Transition rule graph contains a cycle");
                return false;
            }
            transition.rule = CompileBooleanRule(rule->graph, document, *ruleSource, diagnostic, 0);
            if (!transition.rule) return false;
            transition.ruleConstant = transition.rule->operation == AnimationTransitionRuleOp::BooleanConstant;
            transition.conditionValue = transition.rule->booleanValue;
            if (transition.rule->operation == AnimationTransitionRuleOp::BooleanParameter) {
                transition.conditionParameter = transition.rule->parameter;
                transition.conditionValue = true;
            }
        } else {
            transition.conditionValue = result->properties.contains("defaultValue") && result->properties.at("defaultValue").AsBool();
            transition.rule = RuleConstant(transition.conditionValue);
        }
        if (!transition.automatic && transition.conditionParameter.empty() && !transition.conditionValue) {
            // A valid intentionally-disabled default-false rule is allowed.
        }
        compiled.transitions.push_back(std::move(transition));
    }
    std::stable_sort(compiled.transitions.begin(), compiled.transitions.end(),
        [](const auto& a, const auto& b) { return a.priority < b.priority; });
    return true;
}

} // namespace Luma
