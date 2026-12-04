#include "Luma/Lumenite/Components/LumeniteReflection.h"

namespace Luma::Lumenite {

namespace {
ComponentDesc MakeLumeniteDesc(std::string id, std::string display, std::string tooltip) {
    ComponentDesc d;
    d.id = std::move(id);
    d.displayName = std::move(display);
    d.category = "Lumenite GI";
    d.tooltip = std::move(tooltip);
    d.icon = "Light";
    d.owner = "Engine.Lumenite";
    return d;
}
}  // namespace

RegistrationSet RegisterLumeniteComponents(ComponentRegistry& registry) {
    RegistrationSet set;
    set.Add(registry.Register<LumeniteVolumeComponent>(
        MakeLumeniteDesc("LumeniteVolume", "Lumenite Volume",
                         "Defines a bounded or infinite global illumination volume.")));
    set.Add(registry.Register<LumeniteProbeVolumeComponent>(
        MakeLumeniteDesc("LumeniteProbeVolume", "Lumenite Probe Volume",
                         "3D irradiance probe grid for dynamic multi-bounce global illumination.")));
    set.Add(registry.Register<LumeniteSettingsComponent>(
        MakeLumeniteDesc("LumeniteSettings", "Lumenite Settings",
                         "Global illumination quality, filtering, budget, and debug configuration.")));
    set.Add(registry.Register<LumeniteSceneCaptureComponent>(
        MakeLumeniteDesc("LumeniteSceneCapture", "Lumenite Scene Capture",
                         "Captures local scene radiance and emissive surfaces for Lumenite GI.")));
    set.Add(registry.Register<LumeniteExclusionVolumeComponent>(
        MakeLumeniteDesc("LumeniteExclusionVolume", "Lumenite Exclusion Volume",
                         "Excludes an interior volume from Lumenite probe placement and indirect diffuse GI.")));
    return set;
}

}  // namespace Luma::Lumenite
