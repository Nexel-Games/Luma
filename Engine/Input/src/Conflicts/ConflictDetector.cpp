#include "Luma/Input/Conflicts/ConflictDetector.h"

namespace Luma::Input {

namespace {

bool GroupsOverlap(const std::string& a, const std::string& b) {
    // Empty groups match anything (ungrouped bindings apply to all schemes).
    if (a.empty() || b.empty()) return true;
    return a == b;
}

// Whether a binding resolves to a single control whose sharing is meaningful.
// Composites themselves have no path; their parts do. A part belonging to a
// modifier composite is excluded (its activation requires the modifier).
bool IsResolvableControl(const InputAction& action, const InputBinding& b) {
    if (b.kind == BindingKind::Direct) return b.HasValidPath();
    if (b.kind == BindingKind::CompositePart) {
        if (!b.HasValidPath()) return false;
        const InputBinding* parent = action.FindBinding(b.parentId);
        if (parent && (parent->compositeType == "OneModifier" ||
                       parent->compositeType == "TwoModifiers")) {
            // Only the "binding" slot is freely actuated; modifier slots gate it.
            return b.partName == "binding";
        }
        return true;
    }
    return false;
}

struct Entry {
    const InputAction* action;
    const InputBinding* binding;
    std::string path;
};

}  // namespace

std::vector<BindingConflict> DetectConflictsInMap(const InputActionAsset&,
                                                  const ActionMap& map) {
    std::vector<BindingConflict> conflicts;
    std::vector<Entry> entries;
    for (const InputAction& action : map.actions)
        for (const InputBinding& b : action.bindings)
            if (IsResolvableControl(action, b))
                entries.push_back({&action, &b, b.Path().ToString()});

    for (usize i = 0; i < entries.size(); ++i) {
        for (usize j = i + 1; j < entries.size(); ++j) {
            const Entry& a = entries[i];
            const Entry& b = entries[j];
            if (a.action->id == b.action->id) continue;      // same action: not a conflict
            if (a.path != b.path) continue;                  // different control
            if (!GroupsOverlap(a.binding->groups, b.binding->groups)) continue;

            BindingConflict c;
            c.mapId = map.id;
            c.mapName = map.name;
            c.controlPath = a.path;
            c.actionA = a.action->id;
            c.actionAName = a.action->name;
            c.bindingA = a.binding->id;
            c.actionB = b.action->id;
            c.actionBName = b.action->name;
            c.bindingB = b.binding->id;
            c.group = a.binding->groups.empty() ? b.binding->groups : a.binding->groups;
            conflicts.push_back(std::move(c));
        }
    }
    return conflicts;
}

std::vector<BindingConflict> DetectConflicts(const InputActionAsset& asset) {
    std::vector<BindingConflict> all;
    for (const ActionMap& m : asset.maps) {
        auto part = DetectConflictsInMap(asset, m);
        all.insert(all.end(), part.begin(), part.end());
    }
    return all;
}

}  // namespace Luma::Input
