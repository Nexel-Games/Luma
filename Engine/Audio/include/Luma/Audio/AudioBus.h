#pragma once

#include <string>
#include <vector>

#include "Luma/Audio/AudioEffect.h"
#include "Luma/Audio/AudioTypes.h"
#include "Luma/Core/Types.h"

// The mixer bus graph: a tree of named buses (submixes) that sources route into,
// each routing up to a parent bus and ultimately into the implicit Master. This
// is the pure data model shared by the Audio Mixer asset (serialized), the mixer
// editor, and the runtime engine (which materializes one sound group per bus).
//
// No backend dependency: evaluating effective gains and validating the graph is
// plain data, so it is unit-testable without an audio device.

namespace Luma::Audio {

// The reserved name of the implicit root bus. Every bus with an empty or unknown
// parent routes here; the Master routes to the device endpoint.
inline constexpr const char* kMasterBusName = "Master";

struct AudioBusDef {
    std::string name;             // unique within the graph; routing key
    std::string parent;          // parent bus name ("" / kMasterBusName -> Master)
    f32 gainDb = 0.0f;           // fader value in decibels (0 = unity)
    f32 pan = 0.0f;              // -1 left .. 0 centre .. +1 right
    bool mute = false;           // silenced regardless of gain
    bool solo = false;           // when any bus is soloed, only soloed branches sound
    std::string color = "";      // optional editor strip colour "#rrggbb" (cosmetic)

    // The ordered insert effect chain this bus processes its summed output
    // through (index 0 first). Applied post-fader by the runtime engine.
    std::vector<AudioEffectDef> effects;
};

class AudioBusGraph {
public:
    AudioBusGraph() = default;

    const std::vector<AudioBusDef>& Buses() const { return m_buses; }
    std::vector<AudioBusDef>& Buses() { return m_buses; }
    usize Size() const { return m_buses.size(); }
    bool Empty() const { return m_buses.empty(); }

    // Case-sensitive lookup by name (nullptr if absent). Master is implicit and
    // not stored here, so Find(kMasterBusName) returns nullptr.
    const AudioBusDef* Find(std::string_view name) const;
    AudioBusDef* Find(std::string_view name);

    // Adds a bus with a name made unique against the existing set; returns the
    // final name. `parent` that does not resolve is reset to Master.
    std::string Add(AudioBusDef bus);
    bool Remove(std::string_view name);   // children are reparented to Master
    bool Rename(std::string_view from, std::string_view to);  // routing follows
    // Change a bus's parent. Refuses (returns false) a change that would create a
    // cycle or name the bus itself.
    bool Reparent(std::string_view name, std::string_view newParent);

    // True when at least one bus (or Master, if `masterSolo`) is soloed.
    bool AnySolo() const;

    // Whether `name` is on a soloed branch: the bus itself or one of its
    // ancestors is soloed. Governs whether the bus's OWN sources are audible
    // while any solo is active.
    bool OnSoloBranch(std::string_view name) const;

    // Whether `name` has a soloed bus somewhere below it in the routing tree.
    // Such a bus must keep passing audio through (its throughput feeds a soloed
    // child) even though its own sources are muted by solo.
    bool HasSoloedDescendant(std::string_view name) const;

    // Whether `name`'s sound group must be silenced while solo is active: solo
    // is on and the bus is neither on a solo branch nor an ancestor of a soloed
    // bus. Used by the engine to drive group volumes under solo.
    bool SilencedBySolo(std::string_view name, bool masterSolo = false) const;

    // Effective linear gain of `name` toward the device: the product of its own
    // fader gain and every ancestor's, folding in mute and the global solo rule.
    // `masterGainDb`/`masterMute`/`masterSolo` describe the implicit Master.
    // Returns 0 for an unknown bus.
    f32 EffectiveGain(std::string_view name, f32 masterGainDb = 0.0f, bool masterMute = false,
                      bool masterSolo = false) const;

    // Repairs the graph in place: deduplicates names, resolves dangling parents
    // to Master, and breaks any cycle by reparenting the offending bus to Master.
    // Returns the number of repairs made.
    usize Sanitize();

    // The default console every new project/mixer starts with (Music, SFX, Voice,
    // Ambience, UI), all routed to Master at unity.
    static AudioBusGraph Default();

private:
    // Whether following parents from `name` reaches `ancestor` (both stored buses).
    bool IsDescendantOf(std::string_view name, std::string_view ancestor) const;

    std::vector<AudioBusDef> m_buses;
};

}  // namespace Luma::Audio
