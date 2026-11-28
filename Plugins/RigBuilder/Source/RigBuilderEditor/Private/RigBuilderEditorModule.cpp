// Copyright (c) 2026 Brickstar Games. All rights reserved.
//
// Rig Builder editor plugin — the opt-in gate for the authoring UI. When this
// plugin is enabled it adds a "Rig Builder" entry to the Window menu that opens
// the full-screen Rig Builder *window* (owned by the editor core, like the
// Material Editor / Code Editor). The rig-migration/retarget pipeline is always-
// on engine core (Engine/Rig); this plugin only gates the authoring window.

#include "Luma/Editor/MenuRegistry.h"
#include "Luma/Plugins/Module.h"

#include <string>

using namespace Luma;
using namespace Luma::Plugins;

namespace {

class RigBuilderEditorModule final : public IModuleInterface {
public:
    void StartupModule(ModuleContext& ctx) override {
        PluginEditorServices* editor = ctx.Editor();
        if (!editor || !editor->menus) {
            ctx.Fail("RigBuilderEditor needs the editor menu registry");
            return;
        }

        const std::string owner = ctx.Plugin() ? ctx.Plugin()->name : "RigBuilder";

        Editor::MenuEntryDesc entry;
        entry.id = "Window.RigBuilder";
        entry.menu = "Window";
        entry.section = "Plugins";
        entry.label = "Rig Builder";
        entry.icon = "RigBuilder";  // registered by the editor (Luma_Icons/RigBuilder)
        entry.tooltip = "Open the Rig Builder window (author and edit character rigs).";
        entry.owner = owner;
        entry.order = 60;
        entry.execute = [open = editor->openWindow] {
            if (open) open("rigbuilder");
        };

        std::string error;
        auto token = editor->menus->RegisterEntry(std::move(entry), &error);
        if (!token) {
            ctx.Fail(error.empty() ? "failed to register Rig Builder menu entry" : error);
            return;
        }
        ctx.Track(std::move(token));
    }
};

}  // namespace

LUMA_IMPLEMENT_MODULE(RigBuilderEditorModule, "RigBuilderEditor")
