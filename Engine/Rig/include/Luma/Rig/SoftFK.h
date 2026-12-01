#pragma once

#include <algorithm>
#include <cmath>
#include <span>

#include "Luma/Math/Math.h"
#include "Luma/Math/Quat.h"
#include "Luma/Math/Transform.h"  // DecomposeTRS

// Soft FK: spreads a bone's rotation down its parent chain with a decaying
// share, so a single control bends the whole region (turning the head flows
// into the neck and upper spine) instead of pivoting stiffly at one joint.
//
// The chain is linear and ordered driven-joint first: chainWorld[i+1] is the
// parent of chainWorld[i]. Every share is a rotation about one world axis, so
// they commute and sum exactly to the full rotation at the driven joint. The
// delta is canonicalized to the shortest arc (w >= 0) so turning left and right
// are symmetric and never snap the long way around.

namespace Luma::Rig {

// Writes each chain bone's new WORLD transform into `outWorld` (same length as
// `chainWorld`). `desiredWorld` is the target transform of the driven joint
// (chainWorld[0]). `topParentWorld` is the world transform of the chain's top
// bone's parent, used only by callers to convert back to local; it is not read
// here. `strength` in [0,1]: 0 rotates only the driven joint (rigid FK).
inline void SoftFKDistribute(std::span<const Math::Mat4> chainWorld,
                             const Math::Mat4& desiredWorld, float strength,
                             std::span<Math::Mat4> outWorld) {
    const int count = static_cast<int>(chainWorld.size());
    if (count <= 0 || static_cast<int>(outWorld.size()) != count) return;
    for (int i = 0; i < count; ++i) outWorld[i] = chainWorld[i];

    Math::Vec3 op, os, dp, ds;
    Math::Quat qOld, qNew;
    if (!Math::DecomposeTRS(chainWorld[0], op, qOld, os) ||
        !Math::DecomposeTRS(desiredWorld, dp, qNew, ds)) {
        outWorld[0] = desiredWorld;
        return;
    }
    const Math::Quat qInv{-qOld.x, -qOld.y, -qOld.z, qOld.w};
    Math::Quat qDelta = Math::Normalize(qNew * qInv);
    // Shortest arc: q and -q are the same rotation but extract different
    // axis/angle. Keeping w >= 0 gives an angle <= 180 deg with a consistent
    // axis; without it one turn direction yields w < 0 -> angle > 180 and a
    // flipped axis, and the chain snaps the long way.
    if (qDelta.w < 0.0f) qDelta = Math::Quat{-qDelta.x, -qDelta.y, -qDelta.z, -qDelta.w};
    const float cw = std::clamp(qDelta.w, -1.0f, 1.0f);
    const float angle = 2.0f * std::acos(cw);
    const float sinHalf = std::sqrt(std::max(1.0f - cw * cw, 0.0f));
    if (angle < 1e-4f || sinHalf < 1e-5f) {  // negligible rotation
        outWorld[0] = desiredWorld;
        return;
    }
    const Math::Vec3 axis{qDelta.x / sinHalf, qDelta.y / sinHalf, qDelta.z / sinHalf};

    const float s = std::clamp(strength, 0.0f, 1.0f);
    // Cumulative rotation fraction at each chain index: 1 at the driven joint,
    // decaying toward the top ancestor by `strength`.
    auto gFrac = [&](int idx) -> float {
        if (idx <= 0) return 1.0f;
        if (idx >= count) return 0.0f;
        return s * (1.0f - static_cast<float>(idx) / static_cast<float>(count));
    };
    // Apply top-down: rotate each bone (and the chain descendants below it)
    // about its own pivot by its share.
    for (int ci = count - 1; ci >= 0; --ci) {
        const float a = angle * (gFrac(ci) - gFrac(ci + 1));
        if (std::abs(a) < 1e-6f) continue;
        const Math::Vec3 pivot{outWorld[ci].m[12], outWorld[ci].m[13], outWorld[ci].m[14]};
        const Math::Mat4 rot = Math::Translate(pivot) *
                               Math::Quat::FromAxisAngle(axis, a).ToMat4() *
                               Math::Translate(pivot * -1.0f);
        for (int cj = ci; cj >= 0; --cj) outWorld[cj] = rot * outWorld[cj];
    }
}

}  // namespace Luma::Rig
