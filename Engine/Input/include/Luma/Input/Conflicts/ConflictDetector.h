#pragma once

#include <string>
#include <vector>

#include "Luma/Input/Asset/InputActionAsset.h"
#include "Luma/Input/Core/Guid.h"

// Binding conflict detection (spec §32). Two bindings conflict when they resolve
// to the same control within the same active context and binding group. Bindings
// in different exclusive Action Maps are NOT a conflict (spec §32 example:
// Accelerate/W vs Move Forward/W in different maps). Shared controls are not
// automatically forbidden — detection reports candidates and the caller chooses
// a resolution (spec §32 configurable resolution).

namespace Luma::Input {

struct BindingConflict {
    Guid mapId;
    std::string mapName;
    std::string controlPath;
    Guid actionA, bindingA;
    std::string actionAName;
    Guid actionB, bindingB;
    std::string actionBName;
    std::string group;  // binding group both share ("" = ungrouped)
};

enum class ConflictResolution : u8 {
    AllowShared = 0,  // keep both (valid intentional sharing)
    Warn,
    Replace,
    Swap,
    Cancel,
    Count
};

// Detects conflicts within each map of the asset. Bindings only conflict when
// they belong to different actions, resolve to the same (valid) control path,
// and share a binding group (or both are ungrouped). CompositePart bindings are
// considered by their control path; a part under a modifier composite is
// excluded because the modifier changes its activation condition (spec §32
// "modifier requirements").
std::vector<BindingConflict> DetectConflicts(const InputActionAsset& asset);

// Conflicts within a single map only.
std::vector<BindingConflict> DetectConflictsInMap(const InputActionAsset& asset,
                                                  const ActionMap& map);

}  // namespace Luma::Input
