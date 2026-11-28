// Copyright (c) 2026 Brickstar Games. All rights reserved.
#include "RigBuilderWindow.h"

#include <algorithm>

namespace Luma {

void RigBuilderWindow::Draw(Slate::Context& ui, const Slate::Rect& area) {
    Slate::Theme& t = ui.theme();
    const f32 pad = 10.0f;

    // Header strip.
    ui.Heading({area.x + pad, area.y + 6.0f, area.w - 2.0f * pad, 22.0f}, "Rig Builder",
               t.accent);

    // Character viewport fills the rest of the window.
    Slate::Rect vp{area.x + pad, area.y + 38.0f, area.w - 2.0f * pad,
                   area.h - 38.0f - pad};
    if (vp.w < 16.0f || vp.h < 16.0f) return;

    // Drag-to-orbit (left mouse inside the viewport).
    if (ui.mousePressed(0) && vp.Contains(ui.mouse())) m_orbiting = true;
    if (!ui.isMouseDown(0)) m_orbiting = false;
    if (m_orbiting) {
        m_yaw -= ui.mouseDelta().x * 0.01f;
        m_pitch = std::clamp(m_pitch + ui.mouseDelta().y * 0.01f, -1.45f, 1.45f);
    }

    TextureHandle tex = 0;
    if (renderViewport) {
        tex = renderViewport(m_yaw, m_pitch, static_cast<u32>(vp.w), static_cast<u32>(vp.h));
    }

    if (tex) {
        ui.Image(tex, vp);
    } else {
        ui.PanelRoundedBordered(vp, Slate::Color::RGBA(0, 0, 0, 0), t.outline, 4.0f);
        ui.LabelIn({vp.x + pad, vp.y + pad, vp.w - 2.0f * pad, 20.0f},
                   "Viewport unavailable (open a project to enable rendering).", t.textDim);
    }

    ui.Tooltip(Slate::Context::ID("rigbuilder.viewport"), vp,
               "Character Viewport\nDrag to orbit. (Test geometry; character + skeleton next.)");
}

}  // namespace Luma
