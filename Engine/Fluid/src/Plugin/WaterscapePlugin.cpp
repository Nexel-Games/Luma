#include "Luma/Fluid/Plugin/WaterscapePlugin.h"

#include <memory>
#include <string>
#include <utility>

#include "Luma/Fluid/Actors/FluidActors.h"
#include "Luma/Fluid/Components/FluidReflection.h"
#include "Luma/Fluid/System/FluidSceneSystem.h"
#include "Luma/Plugins/PluginDiscovery.h"
#include "Luma/Scene/EntityTemplates.h"

namespace Luma::Fluid {
namespace {

class WaterscapePlugin final : public Plugins::IPlugin {
public:
    explicit WaterscapePlugin(WaterscapeEditorExtension editor) : m_editor(std::move(editor)) {}

    bool Startup(Plugins::PluginContext& ctx, std::string& error) override {
        if (!ctx.Components()) {
            error = "the host has no component registry";
            return false;
        }
        m_registrations = RegisterFluidComponents(*ctx.Components());
        m_actors = RegisterFluidActorTemplates(EntityTemplates());
        if (ctx.SceneSystems()) m_registrations.Add(RegisterFluidSystem(*ctx.SceneSystems()));
        if (ctx.Editor() && m_editor) m_editor(ctx);
        return true;
    }

    void Shutdown(Plugins::PluginContext&) override {
        m_actors.Reset();
        m_registrations.Reset();
    }

private:
    WaterscapeEditorExtension m_editor;
    RegistrationSet m_registrations;
    RegistrationSet m_actors;
};

}  // namespace

bool RegisterWaterscapePlugin(WaterscapeEditorExtension editorExtension) {
    auto& table = Plugins::CompiledPluginTable::Global();
    if (table.IsCompiledIn(kWaterscapePluginId)) return false;
    return table.Register(std::string(kWaterscapePluginId),
                          [editor = std::move(editorExtension)] {
                              return std::make_unique<WaterscapePlugin>(editor);
                          });
}

}  // namespace Luma::Fluid
