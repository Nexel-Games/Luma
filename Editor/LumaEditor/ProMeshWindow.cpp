// Copyright (c) 2026 Brickstar Games. All rights reserved.
#include "ProMeshWindow.h"

namespace Luma {

ProMeshWindow::ProMeshWindow() = default;

void ProMeshWindow::BuildLayout() {
    using Slate::DockDir;
    m_dock = std::make_unique<Slate::DockSpace>();

    m_dock->AddPanel(
        "viewport", "Viewport",
        [this](Slate::Context& ui, const Slate::Rect& r) {
            if (drawViewport) drawViewport(ui, r);
        },
        iconViewport);
    m_dock->AddPanel(
        "tools", "ProMesh",
        [this](Slate::Context& ui, const Slate::Rect& r) {
            if (drawTools) drawTools(ui, r);
        },
        iconTools);
    m_dock->AddPanel(
        "outliner", "World Outliner",
        [this](Slate::Context& ui, const Slate::Rect& r) {
            if (drawOutliner) drawOutliner(ui, r);
        },
        iconOutliner);
    m_dock->AddPanel(
        "inspector", "Inspector",
        [this](Slate::Context& ui, const Slate::Rect& r) {
            if (drawInspector) drawInspector(ui, r);
        },
        iconInspector);

    // Modelling-app layout: tool rail left, viewport centre, Outliner over
    // Inspector on the right.
    m_dock->DockRoot("viewport");
    m_dock->DockWith("tools", "viewport", DockDir::Left, 0.24f);
    m_dock->DockWith("outliner", "viewport", DockDir::Right, 0.22f);
    m_dock->DockWith("inspector", "outliner", DockDir::Down, 0.55f);
}

void ProMeshWindow::Draw(Slate::Context& ui, const Slate::Rect& area) {
    if (!m_dock || m_resetLayout) {
        BuildLayout();
        m_resetLayout = false;
    }
    if (beginFrame) beginFrame();
    m_dock->Draw(ui, area);
}

}  // namespace Luma
