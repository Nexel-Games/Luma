#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "Luma/Core/Types.h"
#include "Luma/LumeX/Assets/LumeXAssets.h"
#include "Luma/Slate/Types.h"

namespace Luma {

// The module catalog is the editor's authoring language. Each module is a named
// binding onto real emitter fields; Compile folds them into the runtime config.
struct ModuleParamDef {
    std::string key;
    std::string label;
    f32 min = 0.0f;
    f32 max = 1.0f;
    f32 def = 0.0f;
    bool integer = false;
};

struct ModuleDef {
    std::string id;
    std::string label;
    std::string category;
    std::vector<ModuleParamDef> params;
};

const std::vector<ModuleDef>& ModuleCatalog();
const ModuleDef* FindModuleDef(std::string_view id);

f32 ModuleValue(const LumeX::LumeXModuleBinding& module, std::string_view key, f32 fallback = 0.0f);
void SetModuleValue(LumeX::LumeXModuleBinding& module, std::string_view key, f32 value);

// Display helpers shared by the panels.
std::string FormatFloat(f32 value, int decimals = 2);
std::string FormatTime(f32 seconds);
std::string Vec3Text(const Math::Vec3& v);
std::string Vec4Text(const Math::Vec4& v);

Slate::Color ToSlateColor(const Math::Vec4& c);
Math::Vec4 FromSlateColor(const Slate::Color& c);

const char* EmitterShapeName(LumeX::EmitterShape shape);
const char* RendererKindName(LumeX::RendererKind kind);
const char* SimulationTargetName(LumeX::SimulationTarget target);
const char* SimulationSpaceName(LumeX::SimulationSpace space);

}  // namespace Luma
