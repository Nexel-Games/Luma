// Copyright (c) 2026 Brickstar Games. All rights reserved.
#pragma once

#include "Luma/Slate/Context.h"

namespace Luma {

// The Rig Builder asset-editor window — a full-screen editor window (like the
// Material Editor / Code Editor) opened from the RigBuilder plugin. Its
// authoring panels (skeleton outliner, bone mapping, skin-weight editor) and
// the Vulkan rig viewport are built out in W2; this is the window shell.
class RigBuilderWindow {
public:
    void Draw(Slate::Context& ui, const Slate::Rect& area);

private:
    bool m_selfTested = false;
    int m_selfTestSlots = 0;
};

}  // namespace Luma
