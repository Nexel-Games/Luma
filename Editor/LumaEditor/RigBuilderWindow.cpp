// Copyright (c) 2026 Brickstar Games. All rights reserved.
#include "RigBuilderWindow.h"

#include <string>

#include "Luma/Rig/RigCore.h"

namespace Luma {

void RigBuilderWindow::Draw(Slate::Context& ui, const Slate::Rect& area) {
    Slate::Theme& t = ui.theme();
    const f32 x = area.x + 16.0f;
    const f32 w = area.w - 32.0f;
    f32 y = area.y + 16.0f;

    ui.Heading({x, y, w, 28.0f}, "Rig Builder", t.accent);
    y += 40.0f;
    ui.LabelIn({x, y, w, 22.0f}, "Luma Rig Builder is now part of the engine.", t.text);
    y += 26.0f;
    ui.LabelIn({x, y, w, 20.0f},
               "This is the authoring window. Skeleton, bone mapping, control rig,",
               t.textDim);
    y += 20.0f;
    ui.LabelIn({x, y, w, 20.0f},
               "IK/FK, constraints, skinning and the rig viewport come online here.",
               t.textDim);
    y += 32.0f;

    // Live proof this window reaches the vendored LRB cores via Luma::Rig.
    if (!m_selfTested) {
        const Rig::BoneMapResult r = Rig::AutoMapHumanoidSmoke(
            {{"Hips", -1}, {"Spine", 0}, {"Neck", 1}, {"Head", 2},
             {"LeftArm", 1}, {"RightArm", 1}, {"LeftUpLeg", 0}, {"RightUpLeg", 0}});
        m_selfTestSlots = r.mappedCount;
        m_selfTested = true;
    }
    ui.LabelIn({x, y, w, 20.0f},
               "LRB core self-test: humanoid auto-map filled " +
                   std::to_string(m_selfTestSlots) + " slots.",
               t.textDim);
}

}  // namespace Luma
