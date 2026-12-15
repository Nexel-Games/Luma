#include "Luma/Audio/AudioBus.h"

#include <algorithm>
#include <unordered_set>

namespace Luma::Audio {

const char* AttenuationModelName(AttenuationModel m) noexcept {
    switch (m) {
        case AttenuationModel::None: return "None";
        case AttenuationModel::Inverse: return "Inverse";
        case AttenuationModel::Linear: return "Linear";
        case AttenuationModel::Exponential: return "Exponential";
    }
    return "Inverse";
}

namespace {
bool IsMaster(std::string_view name) {
    return name.empty() || name == kMasterBusName;
}
}  // namespace

const AudioBusDef* AudioBusGraph::Find(std::string_view name) const {
    for (const AudioBusDef& b : m_buses)
        if (b.name == name) return &b;
    return nullptr;
}

AudioBusDef* AudioBusGraph::Find(std::string_view name) {
    for (AudioBusDef& b : m_buses)
        if (b.name == name) return &b;
    return nullptr;
}

std::string AudioBusGraph::Add(AudioBusDef bus) {
    // Make the name unique and never equal to the reserved Master name.
    std::string base = bus.name.empty() ? std::string("Bus") : bus.name;
    if (IsMaster(base)) base = "Bus";
    std::string name = base;
    int suffix = 1;
    while (Find(name) != nullptr) name = base + " " + std::to_string(++suffix);
    bus.name = name;
    if (!IsMaster(bus.parent) && Find(bus.parent) == nullptr) bus.parent.clear();
    // A fresh bus can never be an ancestor of anything, so no cycle is possible.
    m_buses.push_back(std::move(bus));
    return name;
}

bool AudioBusGraph::Remove(std::string_view name) {
    auto it = std::find_if(m_buses.begin(), m_buses.end(),
                           [&](const AudioBusDef& b) { return b.name == name; });
    if (it == m_buses.end()) return false;
    const std::string removed = it->name;
    m_buses.erase(it);
    // Reparent orphaned children to Master so nothing dangles.
    for (AudioBusDef& b : m_buses)
        if (b.parent == removed) b.parent.clear();
    return true;
}

bool AudioBusGraph::Rename(std::string_view from, std::string_view to) {
    if (IsMaster(to)) return false;
    AudioBusDef* bus = Find(from);
    if (bus == nullptr) return false;
    if (from == to) return true;
    if (Find(to) != nullptr) return false;  // name already taken
    const std::string oldName = bus->name;
    const std::string newName(to);
    bus->name = newName;
    for (AudioBusDef& b : m_buses)
        if (b.parent == oldName) b.parent = newName;
    return true;
}

bool AudioBusGraph::IsDescendantOf(std::string_view name, std::string_view ancestor) const {
    // Walk parents from `name`; stop at Master or a cycle guard.
    std::unordered_set<std::string> seen;
    std::string cur(name);
    while (!IsMaster(cur)) {
        if (cur == ancestor) return true;
        if (!seen.insert(cur).second) break;  // cycle guard
        const AudioBusDef* b = Find(cur);
        if (b == nullptr) break;
        cur = b->parent;
    }
    return false;
}

bool AudioBusGraph::Reparent(std::string_view name, std::string_view newParent) {
    AudioBusDef* bus = Find(name);
    if (bus == nullptr) return false;
    if (name == newParent) return false;  // cannot parent to self
    if (!IsMaster(newParent)) {
        if (Find(newParent) == nullptr) return false;             // unknown parent
        if (IsDescendantOf(newParent, name)) return false;        // would cycle
        bus->parent = std::string(newParent);
    } else {
        bus->parent.clear();
    }
    return true;
}

bool AudioBusGraph::AnySolo() const {
    for (const AudioBusDef& b : m_buses)
        if (b.solo) return true;
    return false;
}

bool AudioBusGraph::OnSoloBranch(std::string_view name) const {
    std::unordered_set<std::string> seen;
    std::string cur(name);
    while (!IsMaster(cur)) {
        const AudioBusDef* b = Find(cur);
        if (b == nullptr) break;
        if (b->solo) return true;
        if (!seen.insert(cur).second) break;
        cur = b->parent;
    }
    return false;
}

bool AudioBusGraph::HasSoloedDescendant(std::string_view name) const {
    for (const AudioBusDef& b : m_buses) {
        if (!b.solo) continue;
        if (b.name == name) continue;              // self handled by OnSoloBranch
        if (IsDescendantOf(b.name, name)) return true;  // name is an ancestor of b
    }
    return false;
}

bool AudioBusGraph::SilencedBySolo(std::string_view name, bool masterSolo) const {
    if (!masterSolo && !AnySolo()) return false;   // no solo active
    if (IsMaster(name)) return false;              // master always passes audio
    if (OnSoloBranch(name)) return false;          // this branch is soloed
    if (HasSoloedDescendant(name)) return false;   // keep the path to a soloed child open
    return true;                                    // otherwise: silenced by solo
}

f32 AudioBusGraph::EffectiveGain(std::string_view name, f32 masterGainDb, bool masterMute,
                                 bool masterSolo) const {
    if (IsMaster(name)) {
        if (masterMute) return 0.0f;
        return DbToLinear(ClampFaderDb(masterGainDb));
    }
    const AudioBusDef* self = Find(name);
    if (self == nullptr) return 0.0f;

    const bool anySolo = masterSolo || AnySolo();
    if (anySolo && !masterSolo && !OnSoloBranch(name)) return 0.0f;

    f32 gain = 1.0f;
    std::unordered_set<std::string> seen;
    std::string cur(name);
    while (!IsMaster(cur)) {
        const AudioBusDef* b = Find(cur);
        if (b == nullptr) break;
        if (b->mute) return 0.0f;
        gain *= DbToLinear(ClampFaderDb(b->gainDb));
        if (!seen.insert(cur).second) break;  // cycle guard
        cur = b->parent;
    }
    if (masterMute) return 0.0f;
    gain *= DbToLinear(ClampFaderDb(masterGainDb));
    return gain;
}

usize AudioBusGraph::Sanitize() {
    usize repairs = 0;
    std::unordered_set<std::string> names;
    for (auto it = m_buses.begin(); it != m_buses.end();) {
        if (it->name.empty() || IsMaster(it->name) || !names.insert(it->name).second) {
            // Empty, reserved, or duplicate name: rename to a unique one.
            std::string base = it->name.empty() || IsMaster(it->name) ? "Bus" : it->name;
            std::string unique = base;
            int suffix = 1;
            while (!names.insert(unique).second) unique = base + " " + std::to_string(++suffix);
            it->name = unique;
            ++repairs;
        }
        ++it;
    }
    for (AudioBusDef& b : m_buses) {
        b.gainDb = ClampFaderDb(b.gainDb);
        if (b.pan < -1.0f || b.pan > 1.0f) {
            b.pan = std::clamp(b.pan, -1.0f, 1.0f);
            ++repairs;
        }
        if (!IsMaster(b.parent) && Find(b.parent) == nullptr) {
            b.parent.clear();
            ++repairs;
        }
    }
    // Break cycles: any bus that is its own ancestor is reparented to Master.
    for (AudioBusDef& b : m_buses) {
        if (!IsMaster(b.parent) && IsDescendantOf(b.parent, b.name)) {
            b.parent.clear();
            ++repairs;
        }
    }
    return repairs;
}

AudioBusGraph AudioBusGraph::Default() {
    AudioBusGraph g;
    for (const char* name : {"Music", "SFX", "Voice", "Ambience", "UI"}) {
        AudioBusDef b;
        b.name = name;
        g.m_buses.push_back(std::move(b));
    }
    return g;
}

}  // namespace Luma::Audio
