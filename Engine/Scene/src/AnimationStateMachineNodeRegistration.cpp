#include "AnimationNodeRegistration.h"

namespace Luma {
void RegisterAnimationStateMachineNodes(AnimationNodeRegistry& registry) {
    registry.Register(MakeAnimationNode(
        "StateMachine", "State Machine", "Animation|State Machines",
        "Evaluates a persistent state machine graph", {"machine", "locomotion", "states"}, {},
        {{"Pose", AnimationGraphPinType::LocalPose}},
        {AnimationNodeProperty("name", AnimationGraphPropertyType::String,
                               MaterialGraph::PropertyValue("StateMachine"), true),
         AnimationNodeProperty("graphId", AnimationGraphPropertyType::Integer,
                               MaterialGraph::PropertyValue(i64{0}), true)}));
    registry.Register(MakeAnimationNode(
        "AnimationState", "Animation State", "Animation|State Machines",
        "Plays a clip while this state is active", {"state", "clip"}, {},
        {{"State", AnimationGraphPinType::State}},
        {AnimationNodeProperty("name", AnimationGraphPropertyType::String,
                               MaterialGraph::PropertyValue("State"), true),
         AnimationNodeProperty("clip", AnimationGraphPropertyType::String,
                               MaterialGraph::PropertyValue(""), true),
         AnimationNodeProperty("looping", AnimationGraphPropertyType::Boolean,
                               MaterialGraph::PropertyValue(true)),
         AnimationNodeProperty("playRate", AnimationGraphPropertyType::Float,
                               MaterialGraph::PropertyValue(1.0f))}));
    registry.Register(MakeAnimationNode(
        "Transition", "State Transition", "Animation|State Machines",
        "Changes the active state when its rule is true", {"transition", "blend"},
        {{"From State", AnimationGraphPinType::State},
         {"To State", AnimationGraphPinType::State},
         {"Condition", AnimationGraphPinType::Boolean}},
        {{"Transition", AnimationGraphPinType::StateTransition}},
        {AnimationNodeProperty("duration", AnimationGraphPropertyType::Float,
                               MaterialGraph::PropertyValue(0.2f)),
         AnimationNodeProperty("priority", AnimationGraphPropertyType::Integer,
                               MaterialGraph::PropertyValue(i64{0})),
         AnimationNodeProperty("enabled", AnimationGraphPropertyType::Boolean,
                               MaterialGraph::PropertyValue(true)),
         AnimationNodeProperty("blendCurve", AnimationGraphPropertyType::String,
                               MaterialGraph::PropertyValue("Cubic")),
         AnimationNodeProperty("automatic", AnimationGraphPropertyType::Boolean,
                               MaterialGraph::PropertyValue(false)),
         AnimationNodeProperty("conditionParameter", AnimationGraphPropertyType::String,
                               MaterialGraph::PropertyValue("")),
         AnimationNodeProperty("conditionValue", AnimationGraphPropertyType::Boolean,
                               MaterialGraph::PropertyValue(true))}));
    registry.Register(MakeAnimationNode(
        "StateElapsedTime", "Current State Elapsed Time", "Animation|Transition Rules|State",
        "Seconds elapsed since the current state became active", {"state", "elapsed", "time"}, {},
        {{"Seconds", AnimationGraphPinType::Float}}));
    registry.Register(MakeAnimationNode(
        "TimeRemaining", "Current Animation Time Remaining", "Animation|Transition Rules|State",
        "Seconds remaining in the current state's relevant animation", {"remaining", "time", "animation"}, {},
        {{"Seconds", AnimationGraphPinType::Float}}));
    registry.Register(MakeAnimationNode(
        "TimeRemainingRatio", "Current Animation Time Remaining Ratio", "Animation|Transition Rules|State",
        "Normalized time remaining in the current state's relevant animation", {"remaining", "ratio", "normalized"}, {},
        {{"Ratio", AnimationGraphPinType::Float}}));
    registry.Register(MakeAnimationNode(
        "AnimationFinished", "Current Animation Is Finished", "Animation|Transition Rules|State",
        "True when the current state's non-looping relevant animation has finished", {"finished", "animation", "end"}, {},
        {{"Result", AnimationGraphPinType::Boolean}}));
}
}  // namespace Luma
