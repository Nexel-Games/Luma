// Copyright (c) 2026 Brickstar Games. All rights reserved.
//
// Rig Builder editor plugin — the dockable authoring window. This is the opt-in
// UI half of the Luma Rig Builder; the rig-migration/retarget pipeline lives in
// the always-on engine core (Engine/Rig). This shell proves the window docks and
// that the panel can reach the vendored LRB cores through Luma::Rig; the full
// authoring panels (skeleton, bone mapping, skin weights) land next.

#include "Luma/Editor/MenuRegistry.h"
#include "Luma/Editor/PanelRegistry.h"
#include "Luma/Plugins/Module.h"
#include "Luma/Rig/RigCore.h"
#include "Luma/Slate/Context.h"

#include <string>

using namespace Luma;
using namespace Luma::Plugins;
using Slate::Rect;

namespace {

class RigBuilderEditorModule final : public IModuleInterface {
public:
    void StartupModule(ModuleContext& ctx) override {
        PluginEditorServices* editor = ctx.Editor();
        if (!editor || !editor->panels || !editor->menus) {
            ctx.Fail("RigBuilderEditor needs editor registries (menus, panels)");
            return;
        }

        const std::string owner = ctx.Plugin() ? ctx.Plugin()->name : "RigBuilder";

        Editor::PanelDesc panel;
        panel.id = "rigbuilder";
        panel.title = "Rig Builder";
        panel.tooltip = "Build and edit character rigs (Luma Rig Builder).";
        panel.owner = owner;
        panel.dockNextTo = "inspector";
        panel.dockDir = Slate::DockDir::Center;
        panel.openByDefault = false;
        panel.showInWindowMenu = true;
        panel.draw = [this](Slate::Context& ui, const Rect& area,
                            Editor::Panels::PanelContext& pc) { Draw(ui, area, pc); };

        std::string error;
        auto panelToken = editor->panels->Register(std::move(panel), &error);
        if (!panelToken) {
            ctx.Fail(error.empty() ? "failed to register Rig Builder panel" : error);
            return;
        }
        ctx.Track(std::move(panelToken));

        Editor::MenuEntryDesc entry;
        entry.id = "Window.RigBuilder";
        entry.menu = "Window";
        entry.section = "Plugins";
        entry.label = "Rig Builder";
        entry.tooltip = "Open the Rig Builder window.";
        entry.owner = owner;
        entry.order = 60;
        entry.execute = [open = editor->openPanel] {
            if (open) open("rigbuilder");
        };
        auto menuToken = editor->menus->RegisterEntry(std::move(entry), &error);
        if (!menuToken) {
            ctx.Fail(error.empty() ? "failed to register Rig Builder menu" : error);
            return;
        }
        ctx.Track(std::move(menuToken));
    }

private:
    void Draw(Slate::Context& ui, const Rect& area, Editor::Panels::PanelContext&) {
        Slate::Theme& t = ui.theme();
        const f32 x = area.x + 10.0f;
        const f32 w = area.w - 20.0f;
        f32 y = area.y + 6.0f;

        ui.Heading({x, y, w, 24.0f}, "Rig Builder", t.accent);
        y += 34.0f;
        ui.LabelIn({x, y, w, 20.0f}, "Luma Rig Builder is now part of the engine.", t.text);
        y += 24.0f;
        ui.LabelIn({x, y, w, 20.0f},
                   "Skeleton, bone mapping, control rig, IK/FK, constraints and",
                   t.textDim);
        y += 20.0f;
        ui.LabelIn({x, y, w, 20.0f}, "skinning tools come online here next.", t.textDim);
        y += 30.0f;

        // Live proof this editor panel reaches the vendored LRB cores via Luma::Rig.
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

    bool m_selfTested = false;
    int m_selfTestSlots = 0;
};

}  // namespace

LUMA_IMPLEMENT_MODULE(RigBuilderEditorModule, "RigBuilderEditor")
