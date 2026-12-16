#pragma once

#include <filesystem>
#include <string>

#include "Luma/Audio/AudioBus.h"
#include "Luma/Core/Types.h"
#include "Luma/Serialization/SerialValue.h"

// The Audio Mixer asset (.lmix): an authored console of mixer buses plus the
// master strip. Created from the Content Browser, edited in the Audio Mixer
// window, and applied to the runtime audio engine when play begins (the project
// selects one mixer as its startup mixer in Audio settings). Pure data +
// JSON serialization; no backend dependency.

namespace Luma::Audio {

inline constexpr std::string_view kMixerExtension = ".lmix";

struct AudioMixerAsset {
    // The implicit Master strip (the device endpoint). Always present; not part
    // of the bus graph, which only holds routable child buses.
    f32 masterGainDb = 0.0f;
    bool masterMute = false;
    bool masterSolo = false;

    // The master strip's own insert effect chain (e.g. a bus compressor + limiter
    // across the whole mix), processed after every bus feeds into the master.
    std::vector<AudioEffectDef> masterEffects;

    AudioBusGraph graph;  // the routable buses (submixes)

    // The effective linear gain of `busName` toward the device, folding in this
    // mixer's master strip and the solo rule. Master name returns the master gain.
    f32 EffectiveGain(std::string_view busName) const {
        return graph.EffectiveGain(busName, masterGainDb, masterMute, masterSolo);
    }

    // Repairs the asset in place (graph sanitize + master clamp). Returns repairs.
    usize Sanitize();

    // A new project mixer: the default console (Music/SFX/Voice/Ambience/UI).
    static AudioMixerAsset Default();
};

// JSON (SerialValue) round-trip.
SerialValue SaveMixer(const AudioMixerAsset& mixer);
AudioMixerAsset LoadMixer(const SerialValue& value);

// File round-trip (pretty JSON). Both return false and set `error` on failure.
bool SaveMixerToFile(const AudioMixerAsset& mixer, const std::filesystem::path& file,
                     std::string* error = nullptr);
bool LoadMixerFromFile(AudioMixerAsset& mixer, const std::filesystem::path& file,
                       std::string* error = nullptr);

}  // namespace Luma::Audio
