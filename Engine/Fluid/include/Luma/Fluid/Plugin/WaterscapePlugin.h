#pragma once

#include <functional>
#include <string_view>

#include "Luma/Plugins/Plugin.h"

// Waterscape - Luma's advanced water system (fluid ocean, particle fluid
// domains, buoyancy, water interaction) - ships as a compiled-in plugin that
// projects enable in Edit > Plugins (off by default). The always-on default is
// the legacy Water System (Engine/Waterscape module, "Water System" category).
//
// While the plugin is off its components are not registered: scenes keep any
// Waterscape component data unchanged (unresolved, owner "Waterscape") and
// nothing of it simulates or renders.
namespace Luma::Fluid {

inline constexpr std::string_view kWaterscapePluginId = "Waterscape";

// Editor-only registrations (inspector drawers ...), run after the runtime
// part when the host has editor services. Register anything through
// `ctx.Track` so it is released when the plugin shuts down.
using WaterscapeEditorExtension = std::function<void(Plugins::PluginContext& ctx)>;

// Adds the "Waterscape" factory to CompiledPluginTable::Global(). Call once
// before PluginManager::Discover. Returns false when it is already registered.
bool RegisterWaterscapePlugin(WaterscapeEditorExtension editorExtension = {});

}  // namespace Luma::Fluid
