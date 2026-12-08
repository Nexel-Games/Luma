// Copyright (c) 2026 Brickstar Games. All rights reserved.
#include "ProMeshPlugin.h"

#include <memory>
#include <string>
#include <utility>

#include "Luma/Plugins/PluginDiscovery.h"
#include "Luma/Scene/ComponentRegistry.h"

namespace Luma::Editor {
namespace {

class ProMeshPlugin final : public Plugins::IPlugin {
public:
    explicit ProMeshPlugin(ProMeshEditorExtension editor) : m_editor(std::move(editor)) {}

    bool Startup(Plugins::PluginContext& ctx, std::string& error) override {
        if (!ctx.Components()) {
            error = "the host has no component registry";
            return false;
        }
        m_registrations = RegisterProMeshComponents(*ctx.Components());
        if (ctx.Editor() && m_editor) m_editor(ctx);
        return true;
    }

    void Shutdown(Plugins::PluginContext&) override { m_registrations.Reset(); }

private:
    ProMeshEditorExtension m_editor;
    RegistrationSet m_registrations;
};

}  // namespace

bool RegisterProMeshPlugin(ProMeshEditorExtension editorExtension) {
    auto& table = Plugins::CompiledPluginTable::Global();
    if (table.IsCompiledIn(kProMeshPluginId)) return false;
    return table.Register(std::string(kProMeshPluginId),
                          [editor = std::move(editorExtension)] {
                              return std::make_unique<ProMeshPlugin>(editor);
                          });
}

}  // namespace Luma::Editor
