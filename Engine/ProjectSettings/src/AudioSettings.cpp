#include "Luma/Settings/AudioSettings.h"

#include <algorithm>
#include <array>

#include "Luma/Settings/SerialHelpers.h"

namespace Luma::Settings {

using namespace detail;

namespace {
constexpr std::array<i32, 3> kSampleRates = {44100, 48000, 96000};
const char* const kDefaultBuses[] = {"Music", "SFX", "Voice", "Ambience", "UI"};
}  // namespace

AudioSettings::AudioSettings() {
    for (const char* name : kDefaultBuses) buses.push_back(AudioBus{name, 1.0f, false});
}

i32 NearestSampleRate(i32 hz) {
    i32 best = kSampleRates[0];
    for (i32 r : kSampleRates) {
        if (std::abs(r - hz) < std::abs(best - hz)) best = r;
    }
    return best;
}

void Sanitize(AudioSettings& s) {
    s.masterVolume = ClampFinite(s.masterVolume, 0.0f, 1.0f, 1.0f);
    s.sampleRate = NearestSampleRate(s.sampleRate);
    s.maxAudibleVoices = std::clamp(s.maxAudibleVoices, 1, 512);
    s.dopplerFactor = ClampFinite(s.dopplerFactor, 0.0f, 10.0f, 1.0f);
    for (AudioBus& b : s.buses) b.volume = ClampFinite(b.volume, 0.0f, 1.0f, 1.0f);
}

SerialValue SaveAudio(const AudioSettings& s) {
    SerialValue out = SerialValue::MakeObject();
    out["masterVolume"] = static_cast<f64>(s.masterVolume);
    out["muteAll"] = s.muteAll;
    out["sampleRate"] = static_cast<i64>(s.sampleRate);
    out["maxAudibleVoices"] = static_cast<i64>(s.maxAudibleVoices);
    out["dopplerFactor"] = static_cast<f64>(s.dopplerFactor);
    SerialValue buses = SerialValue::MakeArray();
    for (const AudioBus& b : s.buses) {
        SerialValue bus = SerialValue::MakeObject();
        bus["name"] = b.name;
        bus["volume"] = static_cast<f64>(b.volume);
        bus["mute"] = b.mute;
        buses.PushBack(std::move(bus));
    }
    out["buses"] = std::move(buses);
    return out;
}

AudioSettings LoadAudio(const SerialValue& section) {
    AudioSettings s;
    s.masterVolume = ReadFloat(section, "masterVolume", s.masterVolume);
    s.muteAll = ReadBool(section, "muteAll", s.muteAll);
    s.sampleRate = ReadInt(section, "sampleRate", s.sampleRate, 1, 384000);
    s.maxAudibleVoices = ReadInt(section, "maxAudibleVoices", s.maxAudibleVoices, 1, 512);
    s.dopplerFactor = ReadFloat(section, "dopplerFactor", s.dopplerFactor);
    if (const SerialValue* arr = section.IsObject() ? section.Find("buses") : nullptr;
        arr && arr->IsArray()) {
        s.buses.clear();
        for (const SerialValue& b : arr->Elements()) {
            AudioBus bus;
            bus.name = ReadString(b, "name", "");
            if (bus.name.empty()) continue;  // a bus without a name is meaningless
            bus.volume = ReadFloat(b, "volume", 1.0f);
            bus.mute = ReadBool(b, "mute", false);
            s.buses.push_back(std::move(bus));
        }
    }
    Sanitize(s);
    return s;
}

}  // namespace Luma::Settings
