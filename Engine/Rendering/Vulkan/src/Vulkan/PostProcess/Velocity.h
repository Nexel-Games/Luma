#pragma once

#include "Luma/Core/Types.h"
#include "Luma/Math/Math.h"

namespace Luma {

// Screen-space motion vector for a world point between two frames, computed from
// the un-jittered view-projection matrices. Returns the previous-minus-current
// UV delta (the offset to fetch last frame's color for this pixel). UV is in
// [0,1]. Pure math; the TAA shader mirrors this (reconstructing world position
// from depth for camera-only reprojection). Unit-tested.
Math::Vec2 ScreenVelocity(const Math::Vec4& worldPos,
                          const Math::Mat4& curViewProjNoJitter,
                          const Math::Mat4& prevViewProjNoJitter);

}  // namespace Luma
