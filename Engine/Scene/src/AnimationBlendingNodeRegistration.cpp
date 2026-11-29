#include "AnimationNodeRegistration.h"

namespace Luma {
void RegisterAnimationBlendingNodes(AnimationNodeRegistry& registry) {
    registry.Register(MakeAnimationNode(
        "BlendPoses", "Blend Poses", "Animation|Blending",
        "Interpolates two local-space poses", {"cross fade", "alpha", "mix"},
        {{"Pose A", AnimationGraphPinType::LocalPose},
         {"Pose B", AnimationGraphPinType::LocalPose},
         {"Alpha", AnimationGraphPinType::Float}},
        {{"Pose", AnimationGraphPinType::LocalPose}},
        {AnimationNodeProperty("alpha", AnimationGraphPropertyType::Float,
                               MaterialGraph::PropertyValue(0.5f))}));
    registry.Register(MakeAnimationNode(
        "BlendListByBool", "Blend List by Bool", "Animation|Blending",
        "Smoothly blends between False and True pose inputs from a Boolean parameter", {"bool", "branch", "blend"},
        {{"False Pose", AnimationGraphPinType::LocalPose},
         {"True Pose", AnimationGraphPinType::LocalPose},
         {"Active Value", AnimationGraphPinType::Boolean}},
        {{"Pose", AnimationGraphPinType::LocalPose}},
        {AnimationNodeProperty("parameter", AnimationGraphPropertyType::String,
                               MaterialGraph::PropertyValue("")),
         AnimationNodeProperty("defaultValue", AnimationGraphPropertyType::Boolean,
                               MaterialGraph::PropertyValue(false)),
         AnimationNodeProperty("blendTime", AnimationGraphPropertyType::Float,
                               MaterialGraph::PropertyValue(0.2f))}));
    registry.Register(MakeAnimationNode(
        "BlendSpace1D", "Blend Space 1D", "Animation|Blending",
        "Blends animation samples along one runtime float parameter", {"locomotion", "speed"},
        {{"X", AnimationGraphPinType::Float}}, {{"Pose", AnimationGraphPinType::LocalPose}},
        {AnimationNodeProperty("parameterX", AnimationGraphPropertyType::String,
                               MaterialGraph::PropertyValue("Speed"), true),
         AnimationNodeProperty("defaultX", AnimationGraphPropertyType::Float,
                               MaterialGraph::PropertyValue(0.0f))}));
    registry.Register(MakeAnimationNode(
        "BlendSpace2D", "Blend Space 2D", "Animation|Blending",
        "Blends animation samples over two runtime float parameters", {"directional", "strafe"},
        {{"X", AnimationGraphPinType::Float}, {"Y", AnimationGraphPinType::Float}},
        {{"Pose", AnimationGraphPinType::LocalPose}},
        {AnimationNodeProperty("parameterX", AnimationGraphPropertyType::String,
                               MaterialGraph::PropertyValue("Forward"), true),
         AnimationNodeProperty("parameterY", AnimationGraphPropertyType::String,
                               MaterialGraph::PropertyValue("Right"), true),
         AnimationNodeProperty("defaultX", AnimationGraphPropertyType::Float,
                               MaterialGraph::PropertyValue(0.0f)),
         AnimationNodeProperty("defaultY", AnimationGraphPropertyType::Float,
                               MaterialGraph::PropertyValue(0.0f))}));
}
}  // namespace Luma
