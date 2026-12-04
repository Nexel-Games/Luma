#pragma once

#include <string>
#include <vector>

#include "Luma/Core/Types.h"

// Authoring descriptor for an interaction or a processor attached to an action
// or binding (spec §18, §19, §37). A feature is a registered type name plus a
// flat parameter set. The runtime stage (Milestone C) instantiates behavior
// from the type name via the interaction/processor registries, so the asset
// layer stays free of behavior and new feature types need no serializer change
// (spec §18/§19: register custom types without modifying core code).

namespace Luma::Input {

struct FeatureParam {
    std::string name;
    // A single typed scalar; features only need numbers, flags and short enum
    // strings (durations, thresholds, scale, swizzle order, press behavior).
    enum class Kind : u8 { Number, Bool, String } kind = Kind::Number;
    f64 number = 0.0;
    bool flag = false;
    std::string text;

    static FeatureParam Num(std::string n, f64 v) {
        return {std::move(n), Kind::Number, v, false, {}};
    }
    static FeatureParam Flag(std::string n, bool v) {
        return {std::move(n), Kind::Bool, 0.0, v, {}};
    }
    static FeatureParam Str(std::string n, std::string v) {
        return {std::move(n), Kind::String, 0.0, false, std::move(v)};
    }
};

struct InputFeature {
    std::string type;  // registered name, e.g. "Hold", "StickDeadzone"
    std::vector<FeatureParam> params;

    const FeatureParam* Find(std::string_view name) const;
    f64 GetNumber(std::string_view name, f64 def = 0.0) const;
    bool GetFlag(std::string_view name, bool def = false) const;
    std::string GetString(std::string_view name, std::string def = {}) const;

    void SetNumber(std::string name, f64 v);
    void SetFlag(std::string name, bool v);
    void SetString(std::string name, std::string v);
};

}  // namespace Luma::Input
