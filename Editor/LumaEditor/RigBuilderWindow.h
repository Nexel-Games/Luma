// Copyright (c) 2026 Brickstar Games. All rights reserved.
#pragma once

#include <functional>

#include "Luma/RHI/Renderer.h"  // TextureHandle
#include "Luma/Slate/Context.h"

namespace Luma {

// The Rig Builder asset-editor window — a full-screen editor window (like the
// Material Editor / Code Editor) opened from the RigBuilder plugin. It hosts an
// embedded Vulkan character viewport; the authoring panels (skeleton outliner,
// bone mapping, skin-weight editor) dock around it in later W2 increments.
class RigBuilderWindow {
public:
    // Renders the character / test geometry at (yaw, pitch) into a width x height
    // texture and returns it for display. Bound by the editor host to the shared
    // MaterialPreview renderer; returns 0 when no renderer is available.
    std::function<TextureHandle(f32 yaw, f32 pitch, u32 width, u32 height)> renderViewport;

    void Draw(Slate::Context& ui, const Slate::Rect& area);

private:
    f32 m_yaw = 0.6f;
    f32 m_pitch = 0.2f;
    bool m_orbiting = false;
};

}  // namespace Luma
