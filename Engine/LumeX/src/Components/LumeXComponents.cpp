#include "Luma/LumeX/Components/LumeXReflection.h"

namespace Luma::LumeX {

namespace {
ComponentDesc MakeLumeXDesc(std::string id, std::string display, std::string tooltip) {
    ComponentDesc d;
    d.id = std::move(id);
    d.displayName = std::move(display);
    d.category = "LumeX VFX";
    d.tooltip = std::move(tooltip);
    d.icon = "Sphere";
    d.owner = "Engine.LumeX";
    return d;
}
}  // namespace

RegistrationSet RegisterLumeXComponents(ComponentRegistry& registry) {
    RegistrationSet set;
    set.Add(registry.Register<LumeXComponent>(
        MakeLumeXDesc("LumeX", "LumeX System", "Executes a complete LumeX visual effect system.")));
    set.Add(registry.Register<LumeXEmitterComponent>(
        MakeLumeXDesc("LumeXEmitter", "LumeX Emitter", "Executes a standalone LumeX particle emitter.")));
    set.Add(registry.Register<LumeXForceComponent>(
        MakeLumeXDesc("LumeXForce", "LumeX Force Field", "Applies external particle forces.")));
    set.Add(registry.Register<LumeXKillVolumeComponent>(
        MakeLumeXDesc("LumeXKillVolume", "LumeX Kill Volume", "Removes particles entering the volume.")));
    set.Add(registry.Register<LumeXCollisionComponent>(
        MakeLumeXDesc("LumeXCollision", "LumeX Collision", "Supplies particle collision parameters.")));
    set.Add(registry.Register<LumeXTrailComponent>(
        MakeLumeXDesc("LumeXTrail", "LumeX Trail", "Generates ribbon trails from moving objects.")));
    set.Add(registry.Register<LumeXBeamComponent>(
        MakeLumeXDesc("LumeXBeam", "LumeX Beam", "Connects configurable beam endpoints.")));
    set.Add(registry.Register<LumeXWeatherComponent>(
        MakeLumeXDesc("LumeXWeather", "LumeX Weather", "Controls localized precipitation and atmospheric particles.")));
    return set;
}

}  // namespace Luma::LumeX
