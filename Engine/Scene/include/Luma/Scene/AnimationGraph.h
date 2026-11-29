#pragma once

#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "Luma/Asset/LumaAnimation.h"
#include "Luma/Asset/LumaSkeletalMesh.h"
#include "Luma/MaterialGraph/Graph.h"
#include "Luma/Scene/AnimationSystem.h"
#include "Luma/Scene/AnimationBlueprintDocument.h"

namespace Luma {

enum class AnimationGraphPinType : u8 {
    Boolean,
    Integer,
    Float,
    Vector3,
    Rotation,
    Transform,
    LocalPose,
    ComponentPose,
    AnimationAsset,
    BoneReference,
    AnimationCurve,
    AnimationMask,
    AnimationEvent,
    RootMotion,
    State,
    StateTransition,
};

struct AnimationGraphPinDefinition {
    std::string name;
    AnimationGraphPinType type = AnimationGraphPinType::Float;
};

enum class AnimationGraphPropertyType : u8 { Boolean, Integer, Float, String };

struct AnimationNodePropertyDefinition {
    std::string name;
    AnimationGraphPropertyType type = AnimationGraphPropertyType::Float;
    MaterialGraph::PropertyValue defaultValue;
    bool required = false;
};

struct AnimationNodeDefinition {
    std::string type;
    std::string displayName;
    std::string category;
    std::string description;
    std::vector<std::string> keywords;
    std::vector<AnimationGraphPinDefinition> inputs;
    std::vector<AnimationGraphPinDefinition> outputs;
    u32 serializationVersion = 1;
    bool threadSafe = true;
    std::vector<AnimationNodePropertyDefinition> properties;
    std::string iconReference;
    bool runtimeImplemented = false;
};

// A small registry shared by the editor and runtime compiler. Definitions are
// immutable after registration and contain no editor-only dependencies.
class AnimationNodeRegistry {
public:
    bool Register(AnimationNodeDefinition definition, std::string* error = nullptr);
    const AnimationNodeDefinition* Find(std::string_view type) const noexcept;
    const std::vector<AnimationNodeDefinition>& Definitions() const noexcept { return m_definitions; }

private:
    std::vector<AnimationNodeDefinition> m_definitions;
};

AnimationNodeRegistry& BuiltinAnimationNodeRegistry();

struct AnimationClipSourceData {
    LumaAnimationClipData clip;
    LumaSkeletonData sourceSkeleton;
    // On-disk package path of the source skeleton (for its Luma-rig ".lrig"
    // sidecar). Optional; set by loaders that support rig-based retargeting.
    std::string sourceSkeletonPath;
};

struct AnimationGraphCompileContext {
    const LumaSkeletonData* targetSkeleton = nullptr;
    std::function<bool(std::string_view, AnimationClipSourceData&, std::string*)> loadAnimation;
    // Optional. Retargets a clip onto `targetSkeleton` through the Luma control
    // rig (its shared semantic slots), so a differently-named source skeleton
    // (e.g. a Mixamo rig) still animates the target. Tried only after name-based
    // retargeting fails. Returns true on success.
    std::function<bool(const AnimationClipSourceData&, LumaAnimationClipData&, std::string*)>
        retargetThroughRig;
};

struct AnimationGraphDiagnostic {
    MaterialGraph::NodeId node = 0;
    std::string message;
};

struct CompiledAnimationState {
    MaterialGraph::NodeId node = 0;
    std::string name;
    std::string animationAssetPath;
    LumaAnimationClipData animation;
    bool looping = true;
    f32 playRate = 1.0f;
    bool alwaysResetOnEntry = true;
    std::shared_ptr<struct CompiledAnimationGraph> poseGraph;
};

enum class AnimationBlendCurve : u8 { Linear, EaseIn, EaseOut, EaseInOut, Cubic };

enum class AnimationTransitionRuleOp : u8 {
    BooleanConstant,
    BooleanParameter,
    FloatConstant,
    FloatParameter,
    StateElapsedTime,
    TimeRemaining,
    TimeRemainingRatio,
    AnimationFinished,
    BooleanNot,
    BooleanAnd,
    BooleanOr,
    FloatGreater,
    FloatGreaterEqual,
    FloatLess,
    FloatLessEqual,
    FloatEqual,
};

struct CompiledAnimationTransitionRule {
    AnimationTransitionRuleOp operation = AnimationTransitionRuleOp::BooleanConstant;
    std::string parameter;
    bool booleanValue = false;
    f32 floatValue = 0.0f;
    std::shared_ptr<CompiledAnimationTransitionRule> left;
    std::shared_ptr<CompiledAnimationTransitionRule> right;
};

struct CompiledAnimationTransition {
    MaterialGraph::NodeId node = 0;
    MaterialGraph::NodeId fromState = 0;
    MaterialGraph::NodeId toState = 0;
    std::string conditionParameter;
    bool conditionValue = true;
    bool ruleConstant = false;
    std::shared_ptr<CompiledAnimationTransitionRule> rule;
    bool automatic = false;
    f32 automaticTimeRemaining = 0.0f;
    f32 blendDuration = 0.2f;
    i32 priority = 0;
    AnimationBlendCurve blendCurve = AnimationBlendCurve::Cubic;
    bool enabled = true;
};

struct CompiledAnimationPoseSource {
    MaterialGraph::NodeId node = 0;
    std::string animationAssetPath;
    LumaAnimationClipData animation;
    bool hasAnimation = false;
    bool looping = true;
    f32 playRate = 1.0f;
    bool sequenceEvaluator = false;
    std::string evaluatorTimeParameter;
    f32 evaluatorTime = 0.0f;
};

struct CompiledBlendSpaceSample {
    std::string animationAssetPath;
    LumaAnimationClipData animation;
    f32 x = 0.0f;
    f32 y = 0.0f;
};

struct CompiledBlendTriangle { usize a = 0; usize b = 0; usize c = 0; };

struct CompiledAnimationGraph {
    u32 version = 1;
    MaterialGraph::NodeId outputSource = 0;
    std::string animationAssetPath;
    LumaAnimationClipData animation;
    bool hasAnimation = false;
    bool looping = true;
    f32 playRate = 1.0f;
    MaterialGraph::NodeId initialState = 0;
    std::vector<CompiledAnimationState> states;
    std::vector<CompiledAnimationTransition> transitions;
    bool blendsPoses = false;
    CompiledAnimationPoseSource blendFrom;
    CompiledAnimationPoseSource blendTo;
    f32 blendAlpha = 0.5f;
    bool blendByBoolean = false;
    std::string blendBooleanParameter;
    bool blendBooleanDefault = false;
    f32 blendDuration = 0.2f;
    u8 blendSpaceDimensions = 0;
    std::vector<CompiledBlendSpaceSample> blendSpaceSamples;
    std::vector<CompiledBlendTriangle> blendSpaceTriangles;
    std::string blendParameterX;
    std::string blendParameterY;
    f32 blendParameterDefaultX = 0.0f;
    f32 blendParameterDefaultY = 0.0f;
    f32 blendSpacePlayRate = 1.0f;
    bool blendSpaceLooping = true;
    bool sequenceEvaluator = false;
    std::string evaluatorTimeParameter;
    f32 evaluatorTime = 0.0f;
    bool stateMachine = false;
};

bool CompileAnimationGraph(const MaterialGraph::Graph& graph,
                           const AnimationGraphCompileContext& context,
                           CompiledAnimationGraph& compiled,
                           AnimationGraphDiagnostic* diagnostic = nullptr);
bool CompileAnimationBlueprintDocument(const AnimationBlueprintDocument& document,
                                       const AnimationGraphCompileContext& context,
                                       CompiledAnimationGraph& compiled,
                                       AnimationGraphDiagnostic* diagnostic = nullptr);

// Per-character state for a compiled LABG. It is independent of editor nodes
// and can be owned by an animated entity or a preview instance.
class AnimationInstance {
public:
    bool Initialize(CompiledAnimationGraph graph, std::string* error = nullptr);
    void Reset();
    bool Evaluate(const LumaSkeletonData& skeleton, f64 deltaSeconds,
                  std::vector<Math::Mat4>& localPose, std::string* error = nullptr);
    f64 PlaybackTime() const noexcept { return m_playbackTime; }
    const std::string& CurrentStateName() const noexcept { return m_currentStateName; }
    const std::string& CurrentAnimationAssetPath() const noexcept { return m_currentAnimationAssetPath; }
    bool IsInState(std::string_view name) const noexcept;
    f32 StateWeight(std::string_view name) const noexcept;
    f64 StateElapsedTime() const noexcept { return m_stateElapsedTime; }
    f64 AnimationLength() const noexcept { return m_animationLength; }
    f64 TimeRemaining() const noexcept;
    f64 RemainingTimeRatio() const noexcept;
    bool IsAnimationFinished() const noexcept;
    bool IsTransitionActive() const noexcept { return m_transitionActive; }
    f32 TransitionWeight() const noexcept { return m_transitionWeight; }
    f64 TransitionElapsedTime() const noexcept { return m_transitionElapsedTime; }
    void SetBooleanParameter(std::string name, bool value);
    bool GetBooleanParameter(std::string_view name, bool fallback = false) const;
    void SetFloatParameter(std::string name, f32 value);
    f32 GetFloatParameter(std::string_view name, f32 fallback = 0.0f) const;

private:
    CompiledAnimationGraph m_graph;
    std::unordered_map<MaterialGraph::NodeId, std::unique_ptr<AnimationInstance>> m_statePoseInstances;
    f64 m_playbackTime = 0.0;
    f64 m_stateElapsedTime = 0.0;
    f64 m_animationLength = 0.0;
    f64 m_transitionElapsedTime = 0.0;
    f64 m_sourcePlaybackTime = 0.0;
    f64 m_targetPlaybackTime = 0.0;
    f64 m_blendFromTime = 0.0;
    f64 m_blendToTime = 0.0;
    f64 m_blendSpacePhase = 0.0;
    f32 m_booleanBlendWeight = 0.0f;
    MaterialGraph::NodeId m_activeState = 0;
    MaterialGraph::NodeId m_transitionTarget = 0;
    MaterialGraph::NodeId m_activeTransitionNode = 0;
    std::string m_currentStateName;
    std::string m_currentAnimationAssetPath;
    std::unordered_map<std::string, bool> m_booleanParameters;
    std::unordered_map<std::string, f32> m_floatParameters;
    f32 m_transitionWeight = 0.0f;
    bool m_transitionActive = false;
    bool m_initialized = false;
};

}  // namespace Luma
