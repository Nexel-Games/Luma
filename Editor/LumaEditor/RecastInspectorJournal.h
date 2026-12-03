#pragma once

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

#include "Luma/Serialization/SerialValue.h"

namespace Luma::Editor {

// Session handles are for display/coalescing only; future variant replay uses
// the optional persistent ID. Capture owns its data and survives Stop.
struct RecastInspectorEdit {
    u32 actor;
    std::string persistentActorId;
    std::string component;
    std::string property;
    SerialValue before;
    SerialValue after;
};

class RecastInspectorJournal {
public:
    void Clear() { m_edits.clear(); }
    void ForgetActor(std::string_view id) {
        std::erase_if(m_edits, [&](const auto& edit) { return edit.persistentActorId == id; });
    }
    const std::vector<RecastInspectorEdit>& Edits() const { return m_edits; }

    // Call around a synchronous, authored Inspector edit only. Component
    // addition/removal and non-object payloads are intentionally out of scope.
    void Record(u32 actor, const SerialValue& before, const SerialValue& after,
                std::string_view persistentActorId = {}) {
        for (const auto& [component, prior] : before.Members()) {
            const auto* next = after.Find(component);
            if (!prior.IsObject() || !next || !next->IsObject()) continue;
            for (const auto& [property, oldValue] : prior.Members()) {
                const auto* newValue = next->Find(property);
                if (!newValue || Equal(oldValue, *newValue)) continue;
                const auto existing = std::find_if(m_edits.begin(), m_edits.end(),
                    [&](const auto& edit) {
                        return edit.actor == actor && edit.component == component &&
                               edit.property == property;
                    });
                if (existing == m_edits.end()) {
                    m_edits.push_back({actor, std::string(persistentActorId), component, property, oldValue, *newValue});
                } else if (Equal(existing->before, *newValue)) {
                    m_edits.erase(existing);
                } else {
                    existing->after = *newValue;
                }
            }
        }
    }

private:
    static bool Equal(const SerialValue& lhs, const SerialValue& rhs) {
        if (lhs.Type() != rhs.Type()) return false;
        if (lhs.IsNull()) return true;
        if (lhs.IsBool()) return lhs.AsBool() == rhs.AsBool();
        if (lhs.IsInt()) return lhs.AsInt() == rhs.AsInt();
        if (lhs.IsFloat()) return lhs.AsFloat() == rhs.AsFloat();
        if (lhs.IsString()) return lhs.AsString() == rhs.AsString();
        if (lhs.Size() != rhs.Size()) return false;
        if (lhs.IsArray()) {
            for (usize i = 0; i < lhs.Size(); ++i)
                if (!Equal(lhs.At(i), rhs.At(i))) return false;
        } else {
            for (const auto& [key, value] : lhs.Members()) {
                const auto* other = rhs.Find(key);
                if (!other || !Equal(value, *other)) return false;
            }
        }
        return true;
    }

    std::vector<RecastInspectorEdit> m_edits;
};

}  // namespace Luma::Editor
