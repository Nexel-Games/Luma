#pragma once

#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "Luma/LumeX/Assets/LumeXAssets.h"

// LumeX user-parameter bindings — the Niagara "User." parameter workflow.
//
//   System asset            userParameters (defaults) + userParameterInfo (UI)
//        |                  parameterBindings: User.X -> emitter property
//        v
//   Component / gameplay    per-instance overrides (Details panel, SetParameter)
//        v
//   Runtime                 ResolveLumeXEmitters() re-derives each emitter's
//                           effective config whenever a bound value changes,
//                           live, without restarting the simulation.
//
// Templates author their emitters at the parameters' default values, so with
// all parameters at default the resolved config equals the authored one.

namespace Luma::LumeX {

enum class LumeXBindableKind : u8 { Scalar, Vector, Color };

struct LumeXBindableProperty {
    std::string_view name;         // binding key, e.g. "volumetric.emission"
    std::string_view displayName;  // e.g. "Volumetric Emission"
    std::string_view category;     // e.g. "Volumetric"
    LumeXBindableKind kind = LumeXBindableKind::Scalar;
};

// Every emitter property a user parameter can be linked to.
const std::vector<LumeXBindableProperty>& LumeXBindableProperties();
bool IsLumeXBindableProperty(std::string_view name);

// Returns the asset's emitters with every binding applied, reading each bound
// parameter from `values` first and the asset's userParameters default second.
// Bindings to unknown properties or missing parameters are ignored.
std::vector<LumeXEmitterAsset> ResolveLumeXEmitters(
    const LumeXSystemAsset& asset, const std::unordered_map<std::string, ParameterValue>& values);

// True when any binding reads `parameter`.
bool LumeXParameterIsBound(const LumeXSystemAsset& asset, std::string_view parameter);

const LumeXUserParameterInfo* FindLumeXUserParameterInfo(const LumeXSystemAsset& asset,
                                                         std::string_view name);

bool LumeXParameterValuesEqual(const ParameterValue& a, const ParameterValue& b);

// Round-trip a ParameterValue through the asset file's {"type","value"} form.
SerialValue LumeXParameterValueToSerial(const ParameterValue& value);
ParameterValue LumeXParameterValueFromSerial(const SerialValue& value);

}  // namespace Luma::LumeX
