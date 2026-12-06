#include "AnimationNodeRegistration.h"

namespace Luma {
void RegisterAnimationOutputNodes(AnimationNodeRegistry& registry) {
    registry.Register(MakeAnimationNode(
        "MaterialOutput", "Output Pose", "Animation|Output",
        "Sends the final local pose to the animated mesh", {},
        {{"Pose", AnimationGraphPinType::LocalPose}}, {}));
}
}  // namespace Luma
