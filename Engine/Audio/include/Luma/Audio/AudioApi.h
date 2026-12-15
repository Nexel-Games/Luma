#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "Luma/Audio/AudioEngine.h"
#include "Luma/Audio/AudioMixer.h"
#include "Luma/Scene/Components.h"
#include "Luma/Scene/Scene.h"

// AudioApi: the single, UI-independent command surface for every audio
// operation. The editor UI, the scene system, and (in a later milestone) the
// Python/MCP agent binding all drive audio through these calls instead of
// reaching into UI code — so a coding agent can set up audio end to end: add an
// AudioSource to an actor, assign a sound and bus, tune volume/attenuation, make
// an actor the listener, and author a mixer (add/route/retune buses).
//
// Every function is a plain call over explicit arguments (a Scene&, an
// AudioMixerAsset&, or an AudioEngine&) returning a small result, which keeps it
// trivial to bind to a scripting layer and to unit-test without a device.
//
// Each call documents its parameters so the binding generator (and the agent)
// has a stable, self-describing contract.

namespace Luma::Audio::Api {

// A uniform result for commands that can fail with a reason (bindings surface
// `message` to the agent/user).
struct Result {
    bool ok = false;
    std::string message;
    static Result Ok() { return {true, {}}; }
    static Result Fail(std::string m) { return {false, std::move(m)}; }
};

// ---- AudioSource authoring (operate on a Scene) --------------------------------

// Adds an AudioSource to `entity` if it does not have one. No-op if present.
Result AddAudioSource(Scene& scene, Entity entity);
// Removes the AudioSource from `entity` if present.
Result RemoveAudioSource(Scene& scene, Entity entity);
bool HasAudioSource(const Scene& scene, Entity entity);

// Assigns the Sound asset (virtual path, e.g. "/Game/Audio/S_Shot"); "" clears.
Result SetSound(Scene& scene, Entity entity, const std::string& soundVirtualPath);
// Routes the source to a mixer bus by name ("SFX", "Music", "Master", ...).
Result SetBus(Scene& scene, Entity entity, const std::string& busName);
// Linear volume multiplier (clamped 0..2) and pitch (clamped 0.1..4).
Result SetVolume(Scene& scene, Entity entity, f32 volume);
Result SetPitch(Scene& scene, Entity entity, f32 pitch);
Result SetLoop(Scene& scene, Entity entity, bool loop);
Result SetPlayOnWake(Scene& scene, Entity entity, bool playOnWake);
Result SetStreaming(Scene& scene, Entity entity, bool stream);
Result SetPriority(Scene& scene, Entity entity, i32 priority);
// Spatialization: true = 3D (positional), false = 2D (non-positional).
Result SetSpatial(Scene& scene, Entity entity, bool is3D);
Result SetPan(Scene& scene, Entity entity, f32 pan);
// Distance attenuation. `model` is one of "None", "Inverse", "Linear",
// "Exponential" (case-insensitive); an unknown name fails.
Result SetAttenuation(Scene& scene, Entity entity, const std::string& model, f32 minDistance,
                      f32 maxDistance, f32 rolloff);
Result SetDoppler(Scene& scene, Entity entity, f32 dopplerFactor);

// ---- AudioListener authoring (operate on a Scene) ------------------------------

// Makes `entity` the audio listener (adds the component; clears `active` on any
// other listener so exactly one is active).
Result SetAudioListener(Scene& scene, Entity entity, bool active = true);
Result RemoveAudioListener(Scene& scene, Entity entity);
// The entity currently acting as the listener (an active AudioListener, else the
// primary camera, else any camera). kNullEntity when the scene has neither.
Entity ActiveListener(const Scene& scene);

// ---- Mixer authoring (operate on an AudioMixerAsset) ---------------------------

// Adds a bus (name made unique); returns the final name in `outName`.
Result AddBus(AudioMixerAsset& mixer, const std::string& name, std::string* outName = nullptr);
Result RemoveBus(AudioMixerAsset& mixer, const std::string& name);
Result RenameBus(AudioMixerAsset& mixer, const std::string& from, const std::string& to);
// Routes `bus` under `parent` ("" / "Master" = the root). Refuses cycles.
Result RouteBus(AudioMixerAsset& mixer, const std::string& bus, const std::string& parent);
Result SetBusGainDb(AudioMixerAsset& mixer, const std::string& bus, f32 gainDb);
Result SetBusMute(AudioMixerAsset& mixer, const std::string& bus, bool mute);
Result SetBusSolo(AudioMixerAsset& mixer, const std::string& bus, bool solo);
Result SetBusPan(AudioMixerAsset& mixer, const std::string& bus, f32 pan);
Result SetMasterGainDb(AudioMixerAsset& mixer, f32 gainDb);
// Names of every bus in the mixer, plus "Master" first.
std::vector<std::string> ListBuses(const AudioMixerAsset& mixer);

// ---- Mixer asset files ---------------------------------------------------------

// Creates a new mixer file with the default console if it does not already
// exist. Fails if `file` already exists (so an agent never clobbers one).
Result CreateMixerFile(const std::filesystem::path& file);

// ---- Runtime control (operate on an AudioEngine) -------------------------------

// Plays a sound file immediately (a fire-and-forget cue). Returns the voice id
// (0 = could not play). `bus` empty routes to Master; `is3D` with `position`
// spatializes it.
VoiceHandle PlayCue(AudioEngine& engine, const std::filesystem::path& file,
                    const std::string& bus = {}, f32 volume = 1.0f, bool is3D = false,
                    Math::Vec3 position = {});
Result StopVoice(AudioEngine& engine, VoiceHandle voice, f32 fadeSeconds = 0.0f);

}  // namespace Luma::Audio::Api
