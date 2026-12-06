#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "Luma/Core/Types.h"
#include "Luma/Serialization/SerialValue.h"

// Per-project audio settings (Config/Audio.json, section "Project.Audio"): the
// master output plus a set of named mixer buses (Music, SFX, ...), and output
// device parameters. A mixer/voice system reads these when it starts; until one
// exists they are persisted with the project and edited in Project Settings.

namespace Luma::Settings {

inline constexpr std::string_view kAudioConfigFile = "Audio.json";
inline constexpr std::string_view kAudioPageId = "Project.Audio";

struct AudioBus {
    std::string name;
    f32 volume = 1.0f;  // linear gain [0, 1]
    bool mute = false;
};

struct AudioSettings {
    f32 masterVolume = 1.0f;  // linear gain [0, 1]
    bool muteAll = false;
    std::vector<AudioBus> buses;  // default set created by DefaultAudioSettings()
    i32 sampleRate = 48000;       // 44100, 48000 or 96000
    i32 maxAudibleVoices = 32;    // simultaneously mixed sources
    f32 dopplerFactor = 1.0f;     // 3D doppler scale [0, 10]

    AudioSettings();  // installs the default bus set
};

// A valid output sample rate nearest to `hz`.
i32 NearestSampleRate(i32 hz);

void Sanitize(AudioSettings& s);
SerialValue SaveAudio(const AudioSettings& s);
AudioSettings LoadAudio(const SerialValue& section);  // Null/missing -> defaults

}  // namespace Luma::Settings
