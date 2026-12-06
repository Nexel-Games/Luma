// Copyright (c) 2026 Brickstar Games. All rights reserved.
#pragma once

#include <string>
#include <utility>
#include <vector>

// Minimal engine-facing facade over the vendored LRB cores. No glm / LumaRig
// types appear here — this header proves the engine can drive LRB's rigging
// logic entirely in plain types.

namespace Luma::Rig {

struct BoneMapResult {
    int mappedCount = 0;  // humanoid semantic slots the auto-mapper filled
    bool ok = false;      // the skeleton built and the mapper ran
};

// Builds an LRB WorkingSkeleton from (bone name, parent index; -1 = root), in
// order, then runs LRB's humanoid auto-bone-mapper over it. A smoke proof that
// the vendored cores execute when linked into the engine.
BoneMapResult AutoMapHumanoidSmoke(
    const std::vector<std::pair<std::string, int>>& jointsAndParents);

}  // namespace Luma::Rig
