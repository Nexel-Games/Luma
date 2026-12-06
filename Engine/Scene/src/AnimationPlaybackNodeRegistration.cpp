#include "AnimationNodeRegistration.h"

namespace Luma {
void RegisterAnimationPlaybackNodes(AnimationNodeRegistry& registry) {
    registry.Register(MakeAnimationNode(
        "ReferencePose", "Reference Pose", "Animation|Playback",
        "Returns the target skeleton's local bind pose", {"rest", "bind"}, {},
        {{"Pose", AnimationGraphPinType::LocalPose}}));
    registry.Register(MakeAnimationNode(
        "SequencePlayer", "Sequence Player", "Animation|Playback",
        "Samples an animation clip on the target skeleton", {"clip", "play"}, {},
        {{"Pose", AnimationGraphPinType::LocalPose}},
        {AnimationNodeProperty("clip", AnimationGraphPropertyType::String,
                               MaterialGraph::PropertyValue(""), true),
         AnimationNodeProperty("looping", AnimationGraphPropertyType::Boolean,
                               MaterialGraph::PropertyValue(true)),
         AnimationNodeProperty("playRate", AnimationGraphPropertyType::Float,
                               MaterialGraph::PropertyValue(1.0f))}));
    registry.Register(MakeAnimationNode(
        "SequenceEvaluator", "Sequence Evaluator", "Animation|Playback",
        "Samples an animation at an explicit time without advancing its own clock", {"evaluate", "time", "scrub"},
        {{"Explicit Time", AnimationGraphPinType::Float}}, { {"Pose", AnimationGraphPinType::LocalPose} },
        {AnimationNodeProperty("clip", AnimationGraphPropertyType::String,
                               MaterialGraph::PropertyValue(""), true),
         AnimationNodeProperty("looping", AnimationGraphPropertyType::Boolean,
                               MaterialGraph::PropertyValue(true)),
         AnimationNodeProperty("explicitTime", AnimationGraphPropertyType::Float,
                               MaterialGraph::PropertyValue(0.0f))}));
}
}  // namespace Luma
