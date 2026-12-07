// Copyright (c) 2026 Brickstar Games. All rights reserved.
#pragma once

#include <functional>
#include <memory>

#include "Luma/RHI/Renderer.h"  // TextureHandle
#include "Luma/Slate/Context.h"
#include "Luma/Slate/DockSpace.h"
#include "Luma/Slate/Types.h"

namespace Luma {

// ProMesh workspace window: a full standalone modelling workspace that docks
// into the editor window strip beside Home (like the Rig Builder / Material
// editors). It hosts a Slate::DockSpace laid out like a dedicated 3D modelling
// app — a tool rail on the left, a central viewport, and the World Outliner +
// Inspector on the right.
//
// The window owns no scene state of its own: it draws the editor's existing
// panels through the callbacks below, so its viewport is a true mirror of the
// level editor viewport (same scene, same camera, same projection) and its
// Outliner / Inspector act on the same live scene. Whatever is modelled here
// therefore appears in the regular viewport, because it is the same scene.
class ProMeshWindow {
public:
    ProMeshWindow();

    // Panel bodies, supplied by the EditorScreen. Each draws one existing
    // editor panel into the given rect, using the shared PanelContext:
    //   drawViewport  — the level-editor viewport (the mirror)
    //   drawTools     — the ProMesh modelling tool rail
    //   drawOutliner  — the World Outliner
    //   drawInspector — the Inspector
    std::function<void(Slate::Context&, const Slate::Rect&)> drawViewport;
    std::function<void(Slate::Context&, const Slate::Rect&)> drawTools;
    std::function<void(Slate::Context&, const Slate::Rect&)> drawOutliner;
    std::function<void(Slate::Context&, const Slate::Rect&)> drawInspector;

    // Panel-tab icons (0 = text-only tab).
    TextureHandle iconViewport = 0;
    TextureHandle iconTools = 0;
    TextureHandle iconOutliner = 0;
    TextureHandle iconInspector = 0;

    // Run once per frame before the panels draw (e.g. property-edit framing).
    std::function<void()> beginFrame;

    void Draw(Slate::Context& ui, const Slate::Rect& area);
    // Rebuild the default panel layout on the next Draw.
    void ResetLayout() { m_resetLayout = true; }

private:
    void BuildLayout();

    std::unique_ptr<Slate::DockSpace> m_dock;
    bool m_resetLayout = false;
};

}  // namespace Luma
