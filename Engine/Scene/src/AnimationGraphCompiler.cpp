#include "Luma/Scene/AnimationGraph.h"
#include "AnimationGraphInternal.h"

#include <algorithm>
#include <cmath>
#include <map>

#include "Luma/Scene/AnimationSystem.h"

namespace Luma {
namespace {
void SetDiagnostic(AnimationGraphDiagnostic* diagnostic, MaterialGraph::NodeId node, std::string message) {
    if (diagnostic) { diagnostic->node = node; diagnostic->message = std::move(message); }
}
const CompiledAnimationState* FindState(const CompiledAnimationGraph& graph, MaterialGraph::NodeId node) {
    const auto found = std::find_if(graph.states.begin(), graph.states.end(), [node](const auto& state) { return state.node == node; });
    return found == graph.states.end() ? nullptr : &*found;
}
// Retargets a loaded clip onto the graph's target skeleton. Same-naming
// skeletons go by bone name (lossless — it keeps fingers and any bone the rig
// has no semantic slot for); only when that fails do we route through the Luma
// control rig, so a differently-named skeleton (e.g. a Mixamo rig vs. a
// Blender-named one) still animates via the shared slot vocabulary.
bool RetargetClipOnto(const AnimationGraphCompileContext& context,
                      const AnimationClipSourceData& source,
                      LumaAnimationClipData& out, std::string* error) {
    if (RetargetAnimationToSkeleton(source.sourceSkeleton, *context.targetSkeleton,
                                    source.clip, out, error)) {
        return true;
    }
    if (context.retargetThroughRig && context.retargetThroughRig(source, out, error)) {
        return true;
    }
    return false;
}
}  // namespace
using namespace AnimationGraphDetail;
bool CompileAnimationGraph(const MaterialGraph::Graph& graph,
                           const AnimationGraphCompileContext& context,
                           CompiledAnimationGraph& compiled,
                           AnimationGraphDiagnostic* diagnostic) {
    compiled = {};
    if (diagnostic != nullptr) *diagnostic = {};
    const auto& registry = BuiltinAnimationNodeRegistry();
    const MaterialGraph::Node* output = graph.Find(graph.OutputNode());
    if (output == nullptr || (output->type != "MaterialOutput" && output->type != "AnimationPoseOutput")) {
        SetDiagnostic(diagnostic, graph.OutputNode(), "Animation graph output node is missing");
        return false;
    }
    if (context.targetSkeleton == nullptr || !context.targetSkeleton->IsValid()) {
        SetDiagnostic(diagnostic, output->id, "A valid target skeleton is required");
        return false;
    }
    std::map<std::string, MaterialGraph::NodeId> parameterNames;
    for (const MaterialGraph::Node& candidate : graph.Nodes()) {
        if (candidate.type != "BoolParameter" && candidate.type != "FloatParameter") continue;
        const auto name = candidate.properties.find("name");
        if (name == candidate.properties.end() || name->second.AsString().empty()) {
            SetDiagnostic(diagnostic, candidate.id, "Animation parameter needs a name");
            return false;
        }
        const std::string key = candidate.type + ":" + name->second.AsString();
        if (!parameterNames.emplace(key, candidate.id).second) {
            SetDiagnostic(diagnostic, candidate.id, "Animation parameter names must be unique per value type");
            return false;
        }
        if (candidate.type == "FloatParameter" && candidate.properties.contains("defaultValue") &&
            !std::isfinite(candidate.properties.at("defaultValue").AsFloat())) {
            SetDiagnostic(diagnostic, candidate.id, "Float Parameter default must be finite");
            return false;
        }
    }
    const auto source = graph.Source({output->id, 0});
    if (!source) {
        SetDiagnostic(diagnostic, output->id, "Connect a pose node to Output Pose");
        return false;
    }
    const MaterialGraph::Node* node = graph.Find(source->node);
    if (node == nullptr) {
        SetDiagnostic(diagnostic, source->node, "Output references a missing graph node");
        return false;
    }
    const AnimationNodeDefinition* definition = registry.Find(node->type);
    if (definition == nullptr) {
        SetDiagnostic(diagnostic, node->id, "Unsupported animation node type: " + node->type);
        return false;
    }
    if (node->type == "BlendPoses" || node->type == "BlendListByBool") {
        if (source->pin != 0) {
            SetDiagnostic(diagnostic, node->id, "Blend Poses output pin is invalid");
            return false;
        }
        auto compileSource = [&](u32 inputPin, CompiledAnimationPoseSource& poseSource) {
            const auto poseLink = graph.Source({node->id, inputPin});
            if (!poseLink) {
                SetDiagnostic(diagnostic, node->id, "Blend node requires both pose inputs");
                return false;
            }
            const MaterialGraph::Node* sourceNode = graph.Find(poseLink->node);
            if (!sourceNode) {
                SetDiagnostic(diagnostic, poseLink->node, "Blend input references a missing node");
                return false;
            }
            poseSource.node = sourceNode->id;
            if (poseLink->pin != 0) {
                SetDiagnostic(diagnostic, sourceNode->id, "Blend input must use a pose-producing output pin");
                return false;
            }
            if (sourceNode->type == "ReferencePose") return true;
            if (sourceNode->type != "SequencePlayer" && sourceNode->type != "SequenceEvaluator") {
                SetDiagnostic(diagnostic, sourceNode->id,
                              "Blend nodes accept Sequence Player, Sequence Evaluator, or Reference Pose inputs");
                return false;
            }
            const auto clip = sourceNode->properties.find("clip");
            poseSource.animationAssetPath = clip == sourceNode->properties.end()
                                                ? std::string{}
                                                : clip->second.AsString();
            if (poseSource.animationAssetPath.empty() || !context.loadAnimation) {
                SetDiagnostic(diagnostic, sourceNode->id, "Sequence Player has no loadable animation clip");
                return false;
            }
            AnimationClipSourceData sourceData;
            std::string error;
            if (!context.loadAnimation(poseSource.animationAssetPath, sourceData, &error) ||
                !RetargetClipOnto(context, sourceData, poseSource.animation, &error)) {
                SetDiagnostic(diagnostic, sourceNode->id,
                              error.empty() ? "Animation rig is incompatible" : error);
                return false;
            }
            poseSource.hasAnimation = true;
            poseSource.looping = !sourceNode->properties.contains("looping") ||
                                 sourceNode->properties.at("looping").AsBool();
            poseSource.playRate = sourceNode->properties.contains("playRate")
                                      ? static_cast<f32>(sourceNode->properties.at("playRate").AsFloat())
                                      : 1.0f;
            if (!std::isfinite(poseSource.playRate) || poseSource.playRate < 0.0f ||
                poseSource.playRate > 100.0f) {
                SetDiagnostic(diagnostic, sourceNode->id, "Sequence Player play rate must be between 0 and 100");
                return false;
            }
            poseSource.sequenceEvaluator = sourceNode->type == "SequenceEvaluator";
            if (poseSource.sequenceEvaluator) {
                poseSource.evaluatorTime = sourceNode->properties.contains("explicitTime")
                    ? static_cast<f32>(sourceNode->properties.at("explicitTime").AsFloat()) : 0.0f;
                if (!std::isfinite(poseSource.evaluatorTime) || poseSource.evaluatorTime < 0.0f) {
                    SetDiagnostic(diagnostic, sourceNode->id, "Sequence Evaluator time must be finite and non-negative");
                    return false;
                }
                if (const auto timeSource = graph.Source({sourceNode->id, 0})) {
                    const auto* parameter = graph.Find(timeSource->node);
                    if (!parameter || parameter->type != "FloatParameter" || timeSource->pin != 0 ||
                        !parameter->properties.contains("name") || parameter->properties.at("name").AsString().empty()) {
                        SetDiagnostic(diagnostic, sourceNode->id, "Sequence Evaluator time must connect to a Float Parameter");
                        return false;
                    }
                    poseSource.evaluatorTimeParameter = parameter->properties.at("name").AsString();
                }
            }
            return true;
        };
        if (!compileSource(0, compiled.blendFrom) || !compileSource(1, compiled.blendTo)) return false;
        compiled.blendsPoses = true;
        compiled.outputSource = node->id;
        compiled.blendAlpha = node->properties.contains("alpha")
                                  ? static_cast<f32>(node->properties.at("alpha").AsFloat())
                                  : 0.5f;
        if (!std::isfinite(compiled.blendAlpha) || compiled.blendAlpha < 0.0f ||
            compiled.blendAlpha > 1.0f) {
            SetDiagnostic(diagnostic, node->id, "Blend alpha must be between 0 and 1");
            return false;
        }
        if (node->type == "BlendListByBool") {
            compiled.blendByBoolean = true;
            compiled.blendBooleanDefault = node->properties.contains("defaultValue") &&
                node->properties.at("defaultValue").AsBool();
            compiled.blendDuration = node->properties.contains("blendTime")
                ? static_cast<f32>(node->properties.at("blendTime").AsFloat()) : 0.2f;
            if (!std::isfinite(compiled.blendDuration) || compiled.blendDuration < 0.0f ||
                compiled.blendDuration > 60.0f) {
                SetDiagnostic(diagnostic, node->id, "Bool Blend time must be between 0 and 60 seconds");
                return false;
            }
            compiled.blendBooleanParameter = node->properties.contains("parameter")
                ? node->properties.at("parameter").AsString() : std::string{};
            if (const auto condition = graph.Source({node->id, 2})) {
                const auto* parameter = graph.Find(condition->node);
                if (!parameter || parameter->type != "BoolParameter" || condition->pin != 0 ||
                    !parameter->properties.contains("name") || parameter->properties.at("name").AsString().empty()) {
                    SetDiagnostic(diagnostic, node->id, "Bool Blend condition must connect to a Boolean Parameter");
                    return false;
                }
                compiled.blendBooleanParameter = parameter->properties.at("name").AsString();
            }
            if (compiled.blendBooleanParameter.empty()) {
                SetDiagnostic(diagnostic, node->id, "Bool Blend needs a Boolean Parameter or a connected condition");
                return false;
            }
            compiled.blendAlpha = compiled.blendBooleanDefault ? 1.0f : 0.0f;
        }
        const auto& relevant = compiled.blendAlpha >= 0.5f ? compiled.blendTo : compiled.blendFrom;
        compiled.animationAssetPath = relevant.animationAssetPath;
        if (relevant.hasAnimation) {
            compiled.animation = relevant.animation;
            compiled.hasAnimation = true;
            compiled.looping = relevant.looping;
            compiled.playRate = relevant.playRate;
        }
        return true;
    }
    if (node->type == "BlendSpace1D" || node->type == "BlendSpace2D") {
        if (source->pin != 0) {
            SetDiagnostic(diagnostic, node->id, "Blend Space output pin is invalid");
            return false;
        }
        const bool twoDimensional = node->type == "BlendSpace2D";
        const i64 sampleCount = node->properties.contains("sampleCount")
                                    ? node->properties.at("sampleCount").AsInt()
                                    : (twoDimensional ? 3 : 2);
        if (sampleCount < (twoDimensional ? 3 : 2) || sampleCount > 64) {
            SetDiagnostic(diagnostic, node->id, "Blend Space needs 2-64 samples in 1D or 3-64 in 2D");
            return false;
        }
        compiled.blendSpaceDimensions = twoDimensional ? 2 : 1;
        compiled.blendSpacePlayRate = node->properties.contains("playRate")
                                          ? static_cast<f32>(node->properties.at("playRate").AsFloat())
                                          : 1.0f;
        compiled.blendSpaceLooping = !node->properties.contains("looping") ||
                                     node->properties.at("looping").AsBool();
        if (!std::isfinite(compiled.blendSpacePlayRate) || compiled.blendSpacePlayRate < 0.0f ||
            compiled.blendSpacePlayRate > 100.0f) {
            SetDiagnostic(diagnostic, node->id, "Blend Space play rate must be between 0 and 100");
            return false;
        }
        compiled.blendParameterDefaultX = node->properties.contains("defaultX")
                                              ? static_cast<f32>(node->properties.at("defaultX").AsFloat())
                                              : 0.0f;
        compiled.blendParameterDefaultY = node->properties.contains("defaultY")
                                              ? static_cast<f32>(node->properties.at("defaultY").AsFloat())
                                              : 0.0f;
        auto resolveParameter = [&](u32 inputPin, std::string_view propertyName,
                                    std::string& parameter, f32& defaultValue) {
            parameter = node->properties.contains(std::string(propertyName))
                            ? node->properties.at(std::string(propertyName)).AsString()
                            : std::string{};
            const auto link = graph.Source({node->id, inputPin});
            if (!link) return true;
            const MaterialGraph::Node* parameterNode = graph.Find(link->node);
            if (!parameterNode || parameterNode->type != "FloatParameter" || link->pin != 0 ||
                !parameterNode->properties.contains("name")) {
                SetDiagnostic(diagnostic, node->id, "Blend Space axes must connect to Float Parameter outputs");
                return false;
            }
            parameter = parameterNode->properties.at("name").AsString();
            defaultValue = parameterNode->properties.contains("defaultValue")
                               ? static_cast<f32>(parameterNode->properties.at("defaultValue").AsFloat())
                               : 0.0f;
            return !parameter.empty();
        };
        if (!resolveParameter(0, "parameterX", compiled.blendParameterX,
                              compiled.blendParameterDefaultX) ||
            (twoDimensional && !resolveParameter(1, "parameterY", compiled.blendParameterY,
                                                  compiled.blendParameterDefaultY))) {
            if (!diagnostic || diagnostic->message.empty())
                SetDiagnostic(diagnostic, node->id, "Blend Space parameter names cannot be empty");
            return false;
        }
        if (!std::isfinite(compiled.blendParameterDefaultX) ||
            !std::isfinite(compiled.blendParameterDefaultY)) {
            SetDiagnostic(diagnostic, node->id, "Blend Space parameter defaults must be finite numbers");
            return false;
        }
        for (i64 index = 0; index < sampleCount; ++index) {
            const std::string suffix = std::to_string(index);
            const auto clipIt = node->properties.find("sample_" + suffix + "_clip");
            if (clipIt == node->properties.end() || clipIt->second.AsString().empty()) {
                SetDiagnostic(diagnostic, node->id, "Every Blend Space sample needs an Animation Clip");
                return false;
            }
            CompiledBlendSpaceSample sample;
            sample.animationAssetPath = clipIt->second.AsString();
            const auto xIt = node->properties.find("sample_" + suffix + "_x");
            const auto yIt = node->properties.find("sample_" + suffix + "_y");
            sample.x = xIt == node->properties.end() ? static_cast<f32>(index) : static_cast<f32>(xIt->second.AsFloat());
            sample.y = yIt == node->properties.end() ? 0.0f : static_cast<f32>(yIt->second.AsFloat());
            if (!std::isfinite(sample.x) || !std::isfinite(sample.y)) {
                SetDiagnostic(diagnostic, node->id, "Blend Space sample coordinates must be finite");
                return false;
            }
            AnimationClipSourceData sourceData;
            std::string error;
            if (!context.loadAnimation || !context.loadAnimation(sample.animationAssetPath, sourceData, &error)) {
                SetDiagnostic(diagnostic, node->id,
                              error.empty() ? "Blend Space animation asset could not be loaded" : error);
                return false;
            }
            if (!RetargetClipOnto(context, sourceData, sample.animation, &error)) {
                SetDiagnostic(diagnostic, node->id, "Blend Space animation rig is incompatible: " + error);
                return false;
            }
            for (const auto& existing : compiled.blendSpaceSamples) {
                if (twoDimensional && std::abs(existing.x - sample.x) < 1e-6f &&
                    std::abs(existing.y - sample.y) < 1e-6f) {
                    SetDiagnostic(diagnostic, node->id, "Blend Space sample coordinates must be unique");
                    return false;
                }
                if (!twoDimensional && std::abs(existing.x - sample.x) < 1e-6f) {
                    SetDiagnostic(diagnostic, node->id, "Blend Space 1D sample coordinates must be unique");
                    return false;
                }
            }
            compiled.blendSpaceSamples.push_back(std::move(sample));
        }
        if (twoDimensional) {
            if (!BuildBlendTriangles(compiled.blendSpaceSamples, compiled.blendSpaceTriangles)) {
                SetDiagnostic(diagnostic, node->id, "Blend Space 2D sample points must form a non-degenerate area");
                return false;
            }
        }
        std::vector<f32> weights;
        if (!ComputeBlendSpaceWeights(compiled.blendSpaceSamples, compiled.blendSpaceDimensions,
                                      compiled.blendParameterDefaultX, compiled.blendParameterDefaultY,
                                      weights, nullptr, &compiled.blendSpaceTriangles)) {
            SetDiagnostic(diagnostic, node->id, "Blend Space samples could not be triangulated");
            return false;
        }
        const usize dominant = static_cast<usize>(std::distance(weights.begin(),
            std::max_element(weights.begin(), weights.end())));
        compiled.animationAssetPath = compiled.blendSpaceSamples[dominant].animationAssetPath;
        compiled.animation = compiled.blendSpaceSamples[dominant].animation;
        compiled.hasAnimation = true;
        compiled.looping = compiled.blendSpaceLooping;
        compiled.playRate = compiled.blendSpacePlayRate;
        compiled.outputSource = node->id;
        return true;
    }
    if (node->type == "AnimationState") {
        compiled.initialState = node->id;
        auto loadStateAnimation = [&](const MaterialGraph::Node& stateNode,
                                      CompiledAnimationState& state) {
            const auto clipProperty = stateNode.properties.find("clip");
            state.animationAssetPath = clipProperty == stateNode.properties.end()
                                           ? std::string{}
                                           : clipProperty->second.AsString();
            if (state.animationAssetPath.empty()) {
                SetDiagnostic(diagnostic, stateNode.id, "Animation State has no animation clip assigned");
                return false;
            }
            if (!context.loadAnimation) {
                SetDiagnostic(diagnostic, stateNode.id, "Animation asset loading is unavailable");
                return false;
            }
            AnimationClipSourceData sourceData;
            std::string error;
            if (!context.loadAnimation(state.animationAssetPath, sourceData, &error)) {
                SetDiagnostic(diagnostic, stateNode.id,
                              error.empty() ? "Could not load animation clip: " + state.animationAssetPath
                                            : error);
                return false;
            }
            if (!RetargetClipOnto(context, sourceData, state.animation, &error)) {
                SetDiagnostic(diagnostic, stateNode.id, "Animation rig is incompatible: " + error);
                return false;
            }
            state.looping = !stateNode.properties.contains("looping") ||
                            stateNode.properties.at("looping").AsBool();
            state.playRate = stateNode.properties.contains("playRate")
                                 ? static_cast<f32>(stateNode.properties.at("playRate").AsFloat())
                                 : 1.0f;
            if (!std::isfinite(state.playRate) || state.playRate < 0.0f || state.playRate > 100.0f) {
                SetDiagnostic(diagnostic, stateNode.id, "Animation State play rate must be between 0 and 100");
                return false;
            }
            state.node = stateNode.id;
            state.name = stateNode.properties.contains("name")
                             ? stateNode.properties.at("name").AsString()
                             : "State_" + std::to_string(stateNode.id);
            if (state.name.empty()) {
                SetDiagnostic(diagnostic, stateNode.id, "Animation State name cannot be empty");
                return false;
            }
            return true;
        };

        for (const MaterialGraph::Node& candidate : graph.Nodes()) {
            if (candidate.type != "AnimationState") continue;
            CompiledAnimationState state;
            if (!loadStateAnimation(candidate, state)) return false;
            if (std::any_of(compiled.states.begin(), compiled.states.end(),
                            [&](const auto& existing) { return existing.name == state.name; })) {
                SetDiagnostic(diagnostic, candidate.id, "Animation State names must be unique");
                return false;
            }
            compiled.states.push_back(std::move(state));
        }

        u32 transitionPin = 0;
        for (const MaterialGraph::Node& candidate : graph.Nodes()) {
            if (candidate.type != "Transition") continue;
            const u32 outputPin = ++transitionPin;
            const auto connectedTransition = graph.Source({output->id, outputPin});
            if (!connectedTransition || connectedTransition->node != candidate.id) {
                SetDiagnostic(diagnostic, candidate.id, "Connect this transition to the Animation Blueprint output");
                return false;
            }
            const auto from = graph.Source({candidate.id, 0});
            const auto to = graph.Source({candidate.id, 1});
            if (!from || !to) {
                SetDiagnostic(diagnostic, candidate.id, "Transition needs both source and destination states");
                return false;
            }
            const MaterialGraph::Node* fromNode = graph.Find(from->node);
            const MaterialGraph::Node* toNode = graph.Find(to->node);
            if (!fromNode || !toNode || fromNode->type != "AnimationState" ||
                toNode->type != "AnimationState" || !FindState(compiled, from->node) ||
                !FindState(compiled, to->node)) {
                SetDiagnostic(diagnostic, candidate.id, "Transition endpoints must be valid Animation State nodes");
                return false;
            }
            CompiledAnimationTransition transition;
            transition.node = candidate.id;
            transition.fromState = from->node;
            transition.toState = to->node;
            transition.blendDuration = candidate.properties.contains("duration")
                                           ? static_cast<f32>(candidate.properties.at("duration").AsFloat())
                                           : 0.2f;
            transition.priority = candidate.properties.contains("priority")
                                      ? static_cast<i32>(candidate.properties.at("priority").AsInt())
                                      : 0;
            transition.automatic = candidate.properties.contains("automatic") &&
                                   candidate.properties.at("automatic").AsBool();
            transition.automaticTimeRemaining = candidate.properties.contains("timeRemaining")
                                                    ? static_cast<f32>(candidate.properties.at("timeRemaining").AsFloat())
                                                    : 0.0f;
            transition.conditionValue = !candidate.properties.contains("conditionValue") ||
                                        candidate.properties.at("conditionValue").AsBool();
            if (!std::isfinite(transition.blendDuration) || transition.blendDuration < 0.0f ||
                transition.blendDuration > 60.0f ||
                !std::isfinite(transition.automaticTimeRemaining) ||
                transition.automaticTimeRemaining < 0.0f) {
                SetDiagnostic(diagnostic, candidate.id, "Transition timing settings are invalid");
                return false;
            }
            if (const auto condition = graph.Source({candidate.id, 2})) {
                const MaterialGraph::Node* parameter = graph.Find(condition->node);
                if (!parameter || parameter->type != "BoolParameter" || condition->pin != 0 ||
                    !parameter->properties.contains("name")) {
                    SetDiagnostic(diagnostic, candidate.id,
                                  "Transition condition must reference a Boolean Parameter");
                    return false;
                }
                transition.conditionParameter = parameter->properties.at("name").AsString();
            } else if (!transition.automatic) {
                SetDiagnostic(diagnostic, candidate.id,
                              "Transition needs a Boolean Parameter condition or Automatic Rule enabled");
                return false;
            }
            compiled.transitions.push_back(std::move(transition));
        }
        std::stable_sort(compiled.transitions.begin(), compiled.transitions.end(),
                         [](const auto& a, const auto& b) { return a.priority < b.priority; });
        const CompiledAnimationState* initial = FindState(compiled, compiled.initialState);
        if (initial == nullptr) {
            SetDiagnostic(diagnostic, node->id, "Initial state is not present in the compiled state list");
            return false;
        }
        compiled.animationAssetPath = initial->animationAssetPath;
        return true;
    }
    if (source->pin >= definition->outputs.size() ||
        definition->outputs[source->pin].type != AnimationGraphPinType::LocalPose) {
        SetDiagnostic(diagnostic, node->id, "Output connection is not a local-space pose");
        return false;
    }
    compiled.outputSource = node->id;
    if (node->type == "ReferencePose") return true;
    if (node->type != "SequencePlayer" && node->type != "SequenceEvaluator") {
        SetDiagnostic(diagnostic, node->id, "This animation node has no runtime evaluator yet");
        return false;
    }

    const auto clipProperty = node->properties.find("clip");
    const std::string clipPath = clipProperty == node->properties.end()
                                     ? std::string{}
                                     : clipProperty->second.AsString();
    if (clipPath.empty()) {
        SetDiagnostic(diagnostic, node->id, "Sequence Player has no animation clip assigned");
        return false;
    }
    if (!context.loadAnimation) {
        SetDiagnostic(diagnostic, node->id, "Animation asset loading is unavailable");
        return false;
    }
    AnimationClipSourceData sourceData;
    std::string error;
    if (!context.loadAnimation(clipPath, sourceData, &error)) {
        SetDiagnostic(diagnostic, node->id,
                      error.empty() ? "Could not load animation clip: " + clipPath : error);
        return false;
    }
    if (!RetargetClipOnto(context, sourceData, compiled.animation, &error)) {
        SetDiagnostic(diagnostic, node->id, "Animation rig is incompatible: " + error);
        return false;
    }
    compiled.animationAssetPath = clipPath;
    compiled.hasAnimation = true;
    compiled.looping = !node->properties.contains("looping") ||
                       node->properties.at("looping").AsBool();
    compiled.playRate = node->properties.contains("playRate")
                            ? static_cast<f32>(node->properties.at("playRate").AsFloat())
                            : 1.0f;
    if (!std::isfinite(compiled.playRate) || compiled.playRate < 0.0f || compiled.playRate > 100.0f) {
        SetDiagnostic(diagnostic, node->id, "Sequence Player play rate must be between 0 and 100");
        return false;
    }
    compiled.sequenceEvaluator = node->type == "SequenceEvaluator";
    if (compiled.sequenceEvaluator) {
        compiled.evaluatorTime = node->properties.contains("explicitTime")
            ? static_cast<f32>(node->properties.at("explicitTime").AsFloat()) : 0.0f;
        if (!std::isfinite(compiled.evaluatorTime) || compiled.evaluatorTime < 0.0f) {
            SetDiagnostic(diagnostic, node->id, "Sequence Evaluator time must be finite and non-negative");
            return false;
        }
        if (const auto timeSource = graph.Source({node->id, 0})) {
            const auto* parameter = graph.Find(timeSource->node);
            if (!parameter || parameter->type != "FloatParameter" || timeSource->pin != 0 ||
                !parameter->properties.contains("name") || parameter->properties.at("name").AsString().empty()) {
                SetDiagnostic(diagnostic, node->id, "Sequence Evaluator time must connect to a Float Parameter");
                return false;
            }
            compiled.evaluatorTimeParameter = parameter->properties.at("name").AsString();
        }
    }
    return true;
}


}  // namespace Luma
