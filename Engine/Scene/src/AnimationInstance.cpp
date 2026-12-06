#include "Luma/Scene/AnimationGraph.h"
#include "AnimationGraphInternal.h"

#include <algorithm>
#include <cmath>

#include "Luma/Math/Transform.h"

namespace Luma {
namespace {
const CompiledAnimationState* FindState(const CompiledAnimationGraph& graph, MaterialGraph::NodeId node) {
    const auto found = std::find_if(graph.states.begin(), graph.states.end(), [node](const auto& state) { return state.node == node; });
    return found == graph.states.end() ? nullptr : &*found;
}
const CompiledAnimationTransition* FindTransition(const CompiledAnimationGraph& graph, MaterialGraph::NodeId node) {
    const auto found = std::find_if(graph.transitions.begin(), graph.transitions.end(), [node](const auto& transition) { return transition.node == node; });
    return found == graph.transitions.end() ? nullptr : &*found;
}

f32 EvaluateFloatRule(const CompiledAnimationTransitionRule& rule,
                      const AnimationInstance& instance) {
    switch (rule.operation) {
    case AnimationTransitionRuleOp::FloatConstant: return rule.floatValue;
    case AnimationTransitionRuleOp::FloatParameter:
        return instance.GetFloatParameter(rule.parameter, rule.floatValue);
    case AnimationTransitionRuleOp::StateElapsedTime:
        return static_cast<f32>(instance.StateElapsedTime());
    case AnimationTransitionRuleOp::TimeRemaining:
        return static_cast<f32>(instance.TimeRemaining());
    case AnimationTransitionRuleOp::TimeRemainingRatio:
        return static_cast<f32>(instance.RemainingTimeRatio());
    default: return 0.0f;
    }
}

bool EvaluateBooleanRule(const CompiledAnimationTransitionRule& rule,
                         const AnimationInstance& instance) {
    switch (rule.operation) {
    case AnimationTransitionRuleOp::BooleanConstant: return rule.booleanValue;
    case AnimationTransitionRuleOp::BooleanParameter:
        return instance.GetBooleanParameter(rule.parameter, rule.booleanValue);
    case AnimationTransitionRuleOp::AnimationFinished:
        return instance.IsAnimationFinished();
    case AnimationTransitionRuleOp::BooleanNot:
        return rule.left && !EvaluateBooleanRule(*rule.left, instance);
    case AnimationTransitionRuleOp::BooleanAnd:
        return rule.left && rule.right && EvaluateBooleanRule(*rule.left, instance) &&
               EvaluateBooleanRule(*rule.right, instance);
    case AnimationTransitionRuleOp::BooleanOr:
        return rule.left && rule.right && (EvaluateBooleanRule(*rule.left, instance) ||
                                           EvaluateBooleanRule(*rule.right, instance));
    case AnimationTransitionRuleOp::FloatGreater:
        return rule.left && rule.right &&
               EvaluateFloatRule(*rule.left, instance) > EvaluateFloatRule(*rule.right, instance);
    case AnimationTransitionRuleOp::FloatGreaterEqual:
        return rule.left && rule.right &&
               EvaluateFloatRule(*rule.left, instance) >= EvaluateFloatRule(*rule.right, instance);
    case AnimationTransitionRuleOp::FloatLess:
        return rule.left && rule.right &&
               EvaluateFloatRule(*rule.left, instance) < EvaluateFloatRule(*rule.right, instance);
    case AnimationTransitionRuleOp::FloatLessEqual:
        return rule.left && rule.right &&
               EvaluateFloatRule(*rule.left, instance) <= EvaluateFloatRule(*rule.right, instance);
    case AnimationTransitionRuleOp::FloatEqual:
        return rule.left && rule.right &&
               std::abs(EvaluateFloatRule(*rule.left, instance) -
                        EvaluateFloatRule(*rule.right, instance)) <= 1e-4f;
    case AnimationTransitionRuleOp::FloatConstant:
    case AnimationTransitionRuleOp::FloatParameter:
    case AnimationTransitionRuleOp::StateElapsedTime:
    case AnimationTransitionRuleOp::TimeRemaining:
    case AnimationTransitionRuleOp::TimeRemainingRatio:
        return false;
    }
    return false;
}

bool EvaluateTransitionRule(const CompiledAnimationTransition& transition,
                            const AnimationInstance& instance) {
    if (transition.rule) return EvaluateBooleanRule(*transition.rule, instance);
    if (transition.ruleConstant) return transition.conditionValue;
    return !transition.conditionParameter.empty() &&
           instance.GetBooleanParameter(transition.conditionParameter, false) == transition.conditionValue;
}
}  // namespace
using namespace AnimationGraphDetail;
bool AnimationInstance::Initialize(CompiledAnimationGraph graph, std::string* error) {
    if (error) error->clear();
    if (graph.version != 1) {
        if (error) *error = "Unsupported compiled animation graph version";
        return false;
    }
    if (graph.hasAnimation && !graph.animation.IsValid(error)) return false;
    if (graph.blendsPoses &&
        ((graph.blendFrom.hasAnimation && !graph.blendFrom.animation.IsValid(error)) ||
         (graph.blendTo.hasAnimation && !graph.blendTo.animation.IsValid(error)) ||
         !std::isfinite(graph.blendAlpha) || graph.blendAlpha < 0.0f || graph.blendAlpha > 1.0f ||
         !std::isfinite(graph.blendDuration) || graph.blendDuration < 0.0f || graph.blendDuration > 60.0f)) {
        if (error && error->empty()) *error = "Compiled pose blend is invalid";
        return false;
    }
    if (graph.blendSpaceDimensions != 0) {
        if ((graph.blendSpaceDimensions != 1 && graph.blendSpaceDimensions != 2) ||
            graph.blendSpaceSamples.size() < (graph.blendSpaceDimensions == 1 ? 2u : 3u) ||
            !std::isfinite(graph.blendSpacePlayRate) || graph.blendSpacePlayRate < 0.0f ||
            !std::isfinite(graph.blendParameterDefaultX) || !std::isfinite(graph.blendParameterDefaultY)) {
            if (error) *error = "Compiled Blend Space settings are invalid";
            return false;
        }
        for (const auto& sample : graph.blendSpaceSamples)
            if (!sample.animation.IsValid(error) || !std::isfinite(sample.x) || !std::isfinite(sample.y))
                return false;
        if (graph.blendSpaceDimensions == 2 && graph.blendSpaceTriangles.empty()) {
            if (error) *error = "Compiled 2D Blend Space has no valid triangulation";
            return false;
        }
    }
    if (graph.sequenceEvaluator && (!std::isfinite(graph.evaluatorTime) || graph.evaluatorTime < 0.0f)) {
        if (error) *error = "Compiled Sequence Evaluator time is invalid";
        return false;
    }
    for (const CompiledAnimationState& state : graph.states) {
        if (state.name.empty() || (!state.poseGraph && !state.animation.IsValid(error))) return false;
        if (graph.stateMachine && (!state.poseGraph || state.poseGraph->stateMachine || !state.poseGraph->states.empty())) {
            if (error) *error = "State machine states require a compiled pose graph without nested state machines";
            return false;
        }
    }
    if (!graph.states.empty() && FindState(graph, graph.initialState) == nullptr) {
        if (error) *error = "Compiled state machine has no valid initial state";
        return false;
    }
    for (const CompiledAnimationTransition& transition : graph.transitions) {
        if (FindState(graph, transition.fromState) == nullptr ||
            FindState(graph, transition.toState) == nullptr ||
            !std::isfinite(transition.blendDuration) || transition.blendDuration < 0.0f ||
            !std::isfinite(transition.automaticTimeRemaining) || transition.automaticTimeRemaining < 0.0f) {
            if (error) *error = "Compiled animation transition is invalid";
            return false;
        }
    }
    m_graph = std::move(graph);
    m_statePoseInstances.clear();
    for (const auto& state : m_graph.states) {
        if (!state.poseGraph) continue;
        auto instance = std::make_unique<AnimationInstance>();
        if (!instance->Initialize(*state.poseGraph, error)) return false;
        m_statePoseInstances.emplace(state.node, std::move(instance));
    }
    m_playbackTime = 0.0;
    m_stateElapsedTime = 0.0;
    m_transitionElapsedTime = 0.0;
    m_sourcePlaybackTime = 0.0;
    m_targetPlaybackTime = 0.0;
    m_blendFromTime = 0.0;
    m_blendToTime = 0.0;
    m_blendSpacePhase = 0.0;
    m_booleanBlendWeight = m_graph.blendByBoolean && m_graph.blendBooleanDefault ? 1.0f : 0.0f;
    m_activeState = m_graph.initialState;
    m_transitionTarget = 0;
    m_activeTransitionNode = 0;
    m_transitionWeight = 0.0f;
    m_transitionActive = false;
    for (auto& [_, pose] : m_statePoseInstances) pose->Reset();
    m_booleanParameters.clear();
    m_floatParameters.clear();
    if (const CompiledAnimationState* initial = FindState(m_graph, m_activeState)) {
        m_currentStateName = initial->name;
        m_currentAnimationAssetPath = initial->animationAssetPath;
        m_animationLength = initial->animation.durationSeconds;
    } else {
        m_currentStateName.clear();
        m_currentAnimationAssetPath = m_graph.animationAssetPath;
        m_animationLength = m_graph.hasAnimation ? m_graph.animation.durationSeconds : 0.0;
    }
    m_initialized = true;
    return true;
}

void AnimationInstance::Reset() {
    m_playbackTime = 0.0;
    m_stateElapsedTime = 0.0;
    m_transitionElapsedTime = 0.0;
    m_sourcePlaybackTime = 0.0;
    m_targetPlaybackTime = 0.0;
    m_blendFromTime = 0.0;
    m_blendToTime = 0.0;
    m_blendSpacePhase = 0.0;
    m_booleanBlendWeight = m_graph.blendByBoolean && m_graph.blendBooleanDefault ? 1.0f : 0.0f;
    m_activeState = m_graph.initialState;
    m_transitionTarget = 0;
    m_activeTransitionNode = 0;
    m_transitionWeight = 0.0f;
    m_transitionActive = false;
    for (auto& [_, pose] : m_statePoseInstances) pose->Reset();
    if (const CompiledAnimationState* initial = FindState(m_graph, m_activeState)) {
        m_currentStateName = initial->name;
        m_currentAnimationAssetPath = initial->animationAssetPath;
        m_animationLength = initial->animation.durationSeconds;
    } else {
        m_currentStateName.clear();
        m_currentAnimationAssetPath = m_graph.animationAssetPath;
        m_animationLength = m_graph.hasAnimation ? m_graph.animation.durationSeconds : 0.0;
    }
}

bool AnimationInstance::Evaluate(const LumaSkeletonData& skeleton, f64 deltaSeconds,
                                 std::vector<Math::Mat4>& localPose, std::string* error) {
    if (error) error->clear();
    if (!m_initialized) {
        if (error) *error = "Animation instance has not been initialized";
        return false;
    }
    if (!std::isfinite(deltaSeconds) || deltaSeconds < 0.0) {
        if (error) *error = "Animation update delta must be finite and non-negative";
        return false;
    }
    if (m_graph.blendSpaceDimensions != 0) {
        const f32 x = GetFloatParameter(m_graph.blendParameterX, m_graph.blendParameterDefaultX);
        const f32 y = m_graph.blendSpaceDimensions == 2
                          ? GetFloatParameter(m_graph.blendParameterY, m_graph.blendParameterDefaultY)
                          : 0.0f;
        std::vector<f32> weights;
        if (!ComputeBlendSpaceWeights(m_graph.blendSpaceSamples, m_graph.blendSpaceDimensions,
                                      x, y, weights, error, &m_graph.blendSpaceTriangles)) return false;
        f64 cycleDuration = 0.0;
        usize dominant = 0;
        for (usize i = 0; i < weights.size(); ++i) {
            cycleDuration += static_cast<f64>(weights[i]) *
                             m_graph.blendSpaceSamples[i].animation.durationSeconds;
            if (weights[i] > weights[dominant]) dominant = i;
        }
        if (cycleDuration > 1e-8)
            m_blendSpacePhase += deltaSeconds * static_cast<f64>(m_graph.blendSpacePlayRate) / cycleDuration;
        if (m_graph.blendSpaceLooping) m_blendSpacePhase -= std::floor(m_blendSpacePhase);
        else m_blendSpacePhase = std::clamp(m_blendSpacePhase, 0.0, 1.0);
        std::vector<std::vector<Math::Mat4>> poses(m_graph.blendSpaceSamples.size());
        for (usize i = 0; i < m_graph.blendSpaceSamples.size(); ++i) {
            if (weights[i] <= 0.0f) continue;
            const auto& sample = m_graph.blendSpaceSamples[i];
            const f64 sampleTime = m_blendSpacePhase * sample.animation.durationSeconds;
            if (!EvaluateSkeletalLocalPose(skeleton, &sample.animation, sampleTime,
                                           m_graph.blendSpaceLooping, poses[i], error)) return false;
        }
        if (!BlendWeightedPoses(poses, weights, localPose, error)) return false;
        const auto& relevant = m_graph.blendSpaceSamples[dominant];
        m_currentAnimationAssetPath = relevant.animationAssetPath;
        m_animationLength = relevant.animation.durationSeconds;
        m_playbackTime = m_blendSpacePhase * m_animationLength;
        return true;
    }
    if (m_graph.blendsPoses) {
        if (m_graph.blendFrom.hasAnimation && !m_graph.blendFrom.sequenceEvaluator)
            m_blendFromTime += deltaSeconds * static_cast<f64>(m_graph.blendFrom.playRate);
        if (m_graph.blendTo.hasAnimation && !m_graph.blendTo.sequenceEvaluator)
            m_blendToTime += deltaSeconds * static_cast<f64>(m_graph.blendTo.playRate);
        if (m_graph.blendByBoolean) {
            const f32 target = GetBooleanParameter(m_graph.blendBooleanParameter,
                                                    m_graph.blendBooleanDefault) ? 1.0f : 0.0f;
            if (m_graph.blendDuration <= 0.0f) m_booleanBlendWeight = target;
            else {
                const f32 step = static_cast<f32>(deltaSeconds / m_graph.blendDuration);
                m_booleanBlendWeight = std::clamp(m_booleanBlendWeight +
                    (target > m_booleanBlendWeight ? step : -step), 0.0f, 1.0f);
            }
        }
        std::vector<Math::Mat4> fromPose, toPose;
        const auto& from = m_graph.blendFrom;
        const auto& to = m_graph.blendTo;
        const f64 fromTime = from.sequenceEvaluator
            ? static_cast<f64>(GetFloatParameter(from.evaluatorTimeParameter, from.evaluatorTime)) : m_blendFromTime;
        const f64 toTime = to.sequenceEvaluator
            ? static_cast<f64>(GetFloatParameter(to.evaluatorTimeParameter, to.evaluatorTime)) : m_blendToTime;
        const f32 alpha = m_graph.blendByBoolean ? m_booleanBlendWeight : m_graph.blendAlpha;
        if (!EvaluateSkeletalLocalPose(skeleton, from.hasAnimation ? &from.animation : nullptr,
                                       fromTime, from.looping, fromPose, error) ||
            !EvaluateSkeletalLocalPose(skeleton, to.hasAnimation ? &to.animation : nullptr,
                                       toTime, to.looping, toPose, error) ||
            !BlendLocalPoses(fromPose, toPose, alpha, localPose, error))
            return false;
        const bool favorTo = alpha >= 0.5f;
        const auto& relevant = favorTo ? to : from;
        m_currentAnimationAssetPath = relevant.animationAssetPath;
        m_playbackTime = favorTo ? toTime : fromTime;
        m_animationLength = relevant.hasAnimation ? relevant.animation.durationSeconds : 0.0;
        return true;
    }
    if (m_graph.stateMachine) {
        auto poseFor = [&](MaterialGraph::NodeId stateId, f64 dt, std::vector<Math::Mat4>& pose) {
            auto found = m_statePoseInstances.find(stateId);
            if (found == m_statePoseInstances.end() || !found->second) {
                if (error) *error = "State machine pose instance is missing";
                return false;
            }
            auto& child = *found->second;
            child.m_booleanParameters = m_booleanParameters;
            child.m_floatParameters = m_floatParameters;
            return child.Evaluate(skeleton, dt, pose, error);
        };
        const CompiledAnimationState* active = FindState(m_graph, m_activeState);
        if (!active) {
            if (error) *error = "State machine has no active state";
            return false;
        }
        std::vector<Math::Mat4> sourcePose;
        if (!m_transitionActive) {
            if (!poseFor(active->node, deltaSeconds, sourcePose)) return false;
            m_stateElapsedTime += deltaSeconds;
            auto sourceRuntime = m_statePoseInstances.find(active->node);
            m_playbackTime = sourceRuntime->second->PlaybackTime();
            m_animationLength = sourceRuntime->second->AnimationLength();
            m_currentStateName = active->name;
            m_currentAnimationAssetPath = sourceRuntime->second->CurrentAnimationAssetPath();
            for (const auto& transition : m_graph.transitions) {
                if (!transition.enabled || transition.fromState != active->node) continue;
                const bool parameterCondition = EvaluateTransitionRule(transition, *this);
                const f64 remaining = sourceRuntime->second->TimeRemaining();
                const bool automaticCondition = transition.automatic &&
                    (active->poseGraph->looping == false || transition.automaticTimeRemaining > 0.0) &&
                    remaining <= transition.automaticTimeRemaining;
                if (!parameterCondition && !automaticCondition) continue;
                const CompiledAnimationState* target = FindState(m_graph, transition.toState);
                auto targetRuntime = m_statePoseInstances.find(transition.toState);
                if (!target || targetRuntime == m_statePoseInstances.end()) {
                    if (error) *error = "Transition target state pose is missing";
                    return false;
                }
                if (target->alwaysResetOnEntry || target->node == active->node) targetRuntime->second->Reset();
                m_activeTransitionNode = transition.node;
                m_transitionTarget = target->node;
                m_transitionElapsedTime = 0.0;
                if (transition.blendDuration <= 0.0f) {
                    m_activeState = target->node;
                    m_stateElapsedTime = 0.0;
                    m_playbackTime = 0.0;
                    m_transitionWeight = 0.0f;
                    m_activeTransitionNode = 0;
                    m_transitionTarget = 0;
                    m_currentStateName = target->name;
                    m_currentAnimationAssetPath = targetRuntime->second->CurrentAnimationAssetPath();
                    m_animationLength = targetRuntime->second->AnimationLength();
                    return poseFor(target->node, 0.0, localPose);
                }
                m_transitionActive = true;
                break;
            }
            if (!m_transitionActive) { localPose = std::move(sourcePose); return true; }
        } else {
            if (!poseFor(active->node, deltaSeconds, sourcePose)) return false;
        }
        const auto* transition = FindTransition(m_graph, m_activeTransitionNode);
        const auto* target = FindState(m_graph, m_transitionTarget);
        if (!transition || !target || !poseFor(target->node, deltaSeconds, localPose)) {
            if (error && error->empty()) *error = "Active state machine transition is invalid";
            return false;
        }
        m_transitionElapsedTime += deltaSeconds;
        const f32 t = transition->blendDuration <= 0.0f ? 1.0f :
            std::clamp(static_cast<f32>(m_transitionElapsedTime / transition->blendDuration), 0.0f, 1.0f);
        f32 alpha = t;
        switch (transition->blendCurve) {
        case AnimationBlendCurve::Linear: break;
        case AnimationBlendCurve::EaseIn: alpha = t * t; break;
        case AnimationBlendCurve::EaseOut: alpha = 1.0f - (1.0f - t) * (1.0f - t); break;
        case AnimationBlendCurve::EaseInOut: alpha = t * t * (3.0f - 2.0f * t); break;
        case AnimationBlendCurve::Cubic: alpha = t * t * (3.0f - 2.0f * t); break;
        }
        if (!BlendLocalPoses(sourcePose, localPose, alpha, localPose, error)) return false;
        m_transitionWeight = alpha;
        m_currentStateName = target->name;
        auto targetRuntime = m_statePoseInstances.find(target->node);
        m_playbackTime = targetRuntime->second->PlaybackTime();
        m_animationLength = targetRuntime->second->AnimationLength();
        m_currentAnimationAssetPath = targetRuntime->second->CurrentAnimationAssetPath();
        if (t >= 1.0f) {
            m_activeState = target->node;
            m_stateElapsedTime = targetRuntime->second->PlaybackTime();
            m_transitionActive = false;
            m_activeTransitionNode = 0;
            m_transitionTarget = 0;
            m_transitionElapsedTime = 0.0;
            m_transitionWeight = 0.0f;
        }
        return true;
    }
    if (!m_graph.states.empty()) {
        const CompiledAnimationState* active = FindState(m_graph, m_activeState);
        if (active == nullptr) {
            if (error) *error = "Active animation state is missing from the compiled graph";
            return false;
        }
        if (!m_transitionActive) {
            for (const CompiledAnimationTransition& transition : m_graph.transitions) {
                if (transition.fromState != m_activeState) continue;
                const CompiledAnimationState* target = FindState(m_graph, transition.toState);
                if (target == nullptr) continue;
                const bool parameterCondition = EvaluateTransitionRule(transition, *this);
                const f64 remaining = std::max(0.0, active->animation.durationSeconds - m_playbackTime);
                const bool automaticCondition = transition.automatic &&
                    (!active->looping || transition.automaticTimeRemaining > 0.0) &&
                    remaining <= transition.automaticTimeRemaining;
                if (!parameterCondition && !automaticCondition) continue;
                m_transitionActive = true;
                m_activeTransitionNode = transition.node;
                m_transitionTarget = transition.toState;
                m_transitionElapsedTime = 0.0;
                m_sourcePlaybackTime = m_playbackTime;
                m_targetPlaybackTime = 0.0;
                break;
            }
        }

        if (m_transitionActive) {
            const CompiledAnimationTransition* transition = FindTransition(m_graph, m_activeTransitionNode);
            const CompiledAnimationState* target = FindState(m_graph, m_transitionTarget);
            if (transition == nullptr || target == nullptr) {
                if (error) *error = "Active animation transition is missing from the compiled graph";
                return false;
            }
            m_sourcePlaybackTime += deltaSeconds * static_cast<f64>(active->playRate);
            m_targetPlaybackTime += deltaSeconds * static_cast<f64>(target->playRate);
            m_transitionElapsedTime += deltaSeconds;
            const f64 rawAlpha = transition->blendDuration <= 0.0f ||
                                         m_transitionElapsedTime + 1e-6 >= transition->blendDuration
                                     ? 1.0
                                     : std::clamp(m_transitionElapsedTime / transition->blendDuration, 0.0, 1.0);
            const f32 alpha = static_cast<f32>(rawAlpha * rawAlpha * (3.0 - 2.0 * rawAlpha));
            std::vector<Math::Mat4> sourcePose, targetPose;
            if (!EvaluateSkeletalLocalPose(skeleton, &active->animation, m_sourcePlaybackTime,
                                           active->looping, sourcePose, error) ||
                !EvaluateSkeletalLocalPose(skeleton, &target->animation, m_targetPlaybackTime,
                                           target->looping, targetPose, error) ||
                !BlendLocalPoses(sourcePose, targetPose, alpha, localPose, error))
                return false;
            m_transitionWeight = alpha;
            m_currentAnimationAssetPath = alpha > 0.0f ? target->animationAssetPath
                                                       : active->animationAssetPath;
            m_playbackTime = m_targetPlaybackTime;
            m_animationLength = target->animation.durationSeconds;
            if (rawAlpha >= 1.0) {
                m_activeState = target->node;
                m_stateElapsedTime = m_targetPlaybackTime;
                m_transitionActive = false;
                m_activeTransitionNode = 0;
                m_transitionTarget = 0;
                m_transitionElapsedTime = 0.0;
                m_transitionWeight = 0.0f;
                active = target;
                m_currentStateName = target->name;
                m_currentAnimationAssetPath = target->animationAssetPath;
                m_animationLength = target->animation.durationSeconds;
            }
            return true;
        }

        m_playbackTime += deltaSeconds * static_cast<f64>(active->playRate);
        m_stateElapsedTime += deltaSeconds;
        m_currentStateName = active->name;
        m_currentAnimationAssetPath = active->animationAssetPath;
        m_animationLength = active->animation.durationSeconds;
        return EvaluateSkeletalLocalPose(skeleton, &active->animation, m_playbackTime,
                                         active->looping, localPose, error);
    }
    if (m_graph.hasAnimation) {
    if (m_graph.sequenceEvaluator)
        m_playbackTime = static_cast<f64>(GetFloatParameter(m_graph.evaluatorTimeParameter, m_graph.evaluatorTime));
    else
        m_playbackTime += deltaSeconds * static_cast<f64>(m_graph.playRate);
        if (!std::isfinite(m_playbackTime)) {
            if (error) *error = "Animation playback time overflowed";
            return false;
        }
    }
    return EvaluateSkeletalLocalPose(skeleton, m_graph.hasAnimation ? &m_graph.animation : nullptr,
                                     m_playbackTime, m_graph.looping, localPose, error);
}

bool AnimationInstance::IsInState(std::string_view name) const noexcept {
    const CompiledAnimationState* state = FindState(m_graph, m_activeState);
    return state != nullptr && state->name == name;
}

f32 AnimationInstance::StateWeight(std::string_view name) const noexcept {
    if (const CompiledAnimationState* active = FindState(m_graph, m_activeState);
        active && active->name == name) {
        return m_transitionActive ? 1.0f - m_transitionWeight : 1.0f;
    }
    if (m_transitionActive) {
        if (const CompiledAnimationState* target = FindState(m_graph, m_transitionTarget);
            target && target->name == name) return m_transitionWeight;
    }
    return 0.0f;
}

f64 AnimationInstance::TimeRemaining() const noexcept {
    return std::max(0.0, m_animationLength - m_playbackTime);
}

f64 AnimationInstance::RemainingTimeRatio() const noexcept {
    return m_animationLength > 0.0 ? std::clamp(TimeRemaining() / m_animationLength, 0.0, 1.0) : 0.0;
}

bool AnimationInstance::IsAnimationFinished() const noexcept {
    if (m_graph.blendSpaceDimensions != 0)
        return !m_graph.blendSpaceLooping && m_blendSpacePhase >= 1.0;
    if (m_graph.stateMachine) {
        const auto runtime = m_statePoseInstances.find(m_activeState);
        return runtime != m_statePoseInstances.end() && runtime->second &&
               runtime->second->IsAnimationFinished();
    }
    if (!m_graph.states.empty()) {
        const CompiledAnimationState* state = FindState(m_graph, m_activeState);
        return state != nullptr && !state->looping && m_playbackTime >= state->animation.durationSeconds;
    }
    return m_graph.hasAnimation && !m_graph.looping && m_playbackTime >= m_graph.animation.durationSeconds;
}

void AnimationInstance::SetBooleanParameter(std::string name, bool value) {
    if (!name.empty()) m_booleanParameters[std::move(name)] = value;
}

void AnimationInstance::SetFloatParameter(std::string name, f32 value) {
    if (!name.empty() && std::isfinite(value)) m_floatParameters[std::move(name)] = value;
}

f32 AnimationInstance::GetFloatParameter(std::string_view name, f32 fallback) const {
    if (!std::isfinite(fallback)) fallback = 0.0f;
    const auto found = m_floatParameters.find(std::string(name));
    return found == m_floatParameters.end() ? fallback : found->second;
}

bool AnimationInstance::GetBooleanParameter(std::string_view name, bool fallback) const {
    const auto found = m_booleanParameters.find(std::string(name));
    return found == m_booleanParameters.end() ? fallback : found->second;
}


}  // namespace Luma
