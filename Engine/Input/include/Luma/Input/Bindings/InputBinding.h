#pragma once

#include <string>
#include <vector>

#include "Luma/Input/Controls/ControlPath.h"
#include "Luma/Input/Core/Guid.h"
#include "Luma/Input/Bindings/InputFeature.h"

// A binding connects an action to a physical control (spec §16, §17). Bindings
// are stored flat on an action: a Composite binding is immediately followed by
// its CompositePart bindings (parentId points back), matching the editor
// hierarchy (spec §36) and Unity's model. Every binding has a stable Guid so
// overrides and runtime references survive relabelling (spec §16).

namespace Luma::Input {

enum class BindingKind : u8 {
    Direct = 0,     // one control -> the action value
    Composite,      // a named composite (its parts follow)
    CompositePart,  // one control feeding a named slot of its parent composite
    Count
};

const char* ToString(BindingKind kind) noexcept;
BindingKind BindingKindFromString(std::string_view s) noexcept;

struct InputBinding {
    Guid id;
    std::string name;                 // label, e.g. "WASD", "Gamepad South"
    BindingKind kind = BindingKind::Direct;

    // Serialized control path for Direct / CompositePart bindings. Stored as the
    // raw string so an invalid path round-trips without data loss (spec §10);
    // Path() parses it on demand.
    std::string pathString;

    std::string compositeType;  // Composite only: "1DAxis","2DVector","3DVector","OneModifier","TwoModifiers"
    std::vector<FeatureParam> compositeParams;  // Composite only: options (e.g. "mode")
    std::string partName;       // CompositePart only: "up","down","left","right","positive","negative","modifier","button"
    Guid parentId;              // CompositePart only: owning composite binding

    std::string groups;         // control-scheme group tokens (';'-separated)
    bool enabled = true;

    std::vector<InputFeature> interactions;
    std::vector<InputFeature> processors;

    ControlPath Path() const { return ControlPath::Parse(pathString); }
    bool HasValidPath() const { return Path().IsValid(); }
};

}  // namespace Luma::Input
