#pragma once

#include <filesystem>
#include <memory>
#include <string>
#include <string_view>

#include "Luma/Audio/AudioMixer.h"
#include "Luma/Audio/AudioTypes.h"
#include "Luma/Core/Types.h"
#include "Luma/Math/Math.h"

// The runtime audio engine: the real mixer the game plays through. It wraps a
// miniaudio engine (device + node-graph mixer) and adds the pieces an AAA audio
// system needs: a routable bus graph (one sound group per mixer bus, metered),
// a voice pool bounded by a configurable polyphony cap with priority-based voice
// stealing, 3D spatialization (attenuation models, doppler, listener) and 2D
// playback, streaming for long sounds, and per-bus/master peak metering for the
// mixer editor.
//
// If no audio device can be opened (headless/CI, no sound hardware) Init returns
// false and every call becomes a safe no-op — exactly like the editor's one-shot
// preview, so gameplay never crashes for want of a device.
//
// All public calls are made from one thread (the game/editor thread). The audio
// callback thread only reads the lock-free meter atomics and the sound
// parameters miniaudio documents as thread-safe.

namespace Luma::Audio {

using VoiceHandle = u64;  // 0 = invalid / failed

struct AudioEngineConfig {
    u32 sampleRate = 48000;  // 0 = device default
    u32 channels = 2;        // output channels (0 = device default)
    u32 maxVoices = 32;      // polyphony cap: simultaneous audible sources
};

// One request to play a sound. Built by the scene system from an AudioSource, or
// by the agent/command API for a fire-and-forget cue.
struct PlayDesc {
    std::filesystem::path file;  // sound file on disk (decoded, or streamed)
    std::string bus;             // routing bus name ("" / "Master" -> master)
    f32 volume = 1.0f;           // linear source gain (pre-bus)
    f32 pitch = 1.0f;            // playback rate / pitch multiplier
    bool loop = false;
    bool stream = false;         // stream from disk (music/ambience) vs. decode
    bool startPaused = false;
    f32 fadeInSeconds = 0.0f;

    SpatializationMode spatial = SpatializationMode::Is2D;
    Math::Vec3 position{0.0f, 0.0f, 0.0f};  // world position (3D)
    Math::Vec3 velocity{0.0f, 0.0f, 0.0f};  // world velocity for doppler (3D)
    Attenuation attenuation{};               // distance roll-off (3D)
    f32 dopplerFactor = 1.0f;
    f32 pan = 0.0f;              // -1..+1 stereo pan (2D)

    i32 priority = 0;            // higher survives voice stealing
    u64 ownerTag = 0;            // opaque caller tag (e.g. the scene entity id)
};

struct ListenerState {
    Math::Vec3 position{0.0f, 0.0f, 0.0f};
    Math::Vec3 forward{0.0f, 0.0f, -1.0f};
    Math::Vec3 up{0.0f, 1.0f, 0.0f};
    Math::Vec3 velocity{0.0f, 0.0f, 0.0f};
};

class AudioEngine {
public:
    AudioEngine();
    ~AudioEngine();
    AudioEngine(const AudioEngine&) = delete;
    AudioEngine& operator=(const AudioEngine&) = delete;

    bool Init(const AudioEngineConfig& config, std::string* error = nullptr);
    void Shutdown();
    bool Available() const;
    u32 SampleRate() const;
    u32 Channels() const;

    // --- Bus graph / mixer --------------------------------------------------
    // Rebuilds the sound groups from `mixer` (routing, gains, mute/solo). Live
    // voices routed to a surviving bus keep playing; voices on a removed bus are
    // reassigned to the master. Safe to call while playing.
    void ApplyMixer(const AudioMixerAsset& mixer);
    const AudioMixerAsset& Mixer() const;

    void SetMasterVolume(f32 linear);
    f32 MasterVolume() const;
    // Per-bus live tweaks (the mixer editor drives these). Unknown bus = no-op.
    void SetBusVolume(std::string_view bus, f32 linear);
    void SetBusGainDb(std::string_view bus, f32 db);
    void SetBusMute(std::string_view bus, bool mute);
    void SetBusSolo(std::string_view bus, bool solo);
    void SetBusPan(std::string_view bus, f32 pan);
    bool HasBus(std::string_view bus) const;

    // --- Listener -----------------------------------------------------------
    void SetListener(const ListenerState& state);
    const ListenerState& Listener() const;

    // --- Playback -----------------------------------------------------------
    VoiceHandle Play(const PlayDesc& desc);
    void Stop(VoiceHandle voice, f32 fadeSeconds = 0.0f);
    void StopAll();
    void StopByOwner(u64 ownerTag, f32 fadeSeconds = 0.0f);
    bool IsPlaying(VoiceHandle voice) const;

    void SetVoiceVolume(VoiceHandle voice, f32 linear);
    void SetVoicePitch(VoiceHandle voice, f32 pitch);
    void SetVoiceLooping(VoiceHandle voice, bool loop);
    void SetVoicePaused(VoiceHandle voice, bool paused);
    void SetVoicePosition(VoiceHandle voice, const Math::Vec3& position);
    void SetVoiceVelocity(VoiceHandle voice, const Math::Vec3& velocity);
    void SetVoiceBus(VoiceHandle voice, std::string_view bus);

    usize ActiveVoiceCount() const;
    u32 MaxVoices() const;

    // Per-frame bookkeeping on the game thread: reaps finished one-shot voices
    // and decays the meter hold. Call once per frame.
    void Update();

    // --- Metering (mixer editor) --------------------------------------------
    // Peak linear amplitude [0..1+] observed on a bus/master since it was last
    // sampled, with a short decay so the UI reads a smooth level. Thread-safe.
    f32 BusPeak(std::string_view bus) const;
    f32 MasterPeak() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

}  // namespace Luma::Audio
