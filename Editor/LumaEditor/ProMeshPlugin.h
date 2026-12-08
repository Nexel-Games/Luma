// Copyright (c) 2026 Brickstar Games. All rights reserved.
#pragma once

#include <functional>
#include <string_view>

#include "Luma/Plugins/Plugin.h"

// ProMesh - Luma's native polygon modelling tools - ships as a compiled-in
// plugin that projects enable in Edit > Plugins (off by default). While the
// plugin is off its ProMeshComponent is not registered: scenes keep any ProMesh
// data unchanged (unresolved, owner "ProMesh") and the modelling workspace is
// not offered. When enabled the plugin registers the component and adds the
// "ProMesh Modelling" entry to the Tools menu.
namespace Luma::Editor {

inline constexpr std::string_view kProMeshPluginId = "ProMesh";

// Editor-only registrations (the Tools-menu entry), run after the runtime part
// when the host has editor services. Register anything through `ctx.Track` so it
// is released when the plugin shuts down.
using ProMeshEditorExtension = std::function<void(Plugins::PluginContext& ctx)>;

// Adds the "ProMesh" factory to CompiledPluginTable::Global(). Call once before
// PluginManager::Discover. Returns false when it is already registered.
bool RegisterProMeshPlugin(ProMeshEditorExtension editorExtension = {});

}  // namespace Luma::Editor
