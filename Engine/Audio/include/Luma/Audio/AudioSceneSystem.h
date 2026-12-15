#pragma once

#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>

#include "Luma/Audio/AudioEngine.h"
#include "Luma/Core/Registration.h"
#include "Luma/Scene/Scene.h"
#include "Luma/Scene/SceneSystems.h"

// The Audio scene system: the bridge that makes AudioSource / AudioListener
// components sound during play, in the editor (PIE) and in the standalone
// runtime alike. It owns no device — the host provides a long-lived AudioEngine
// — it only manages the voices for the current play session.
//
// On play begin it applies the project's startup mixer, starts a voice for every
// AudioSource marked Play On Wake, and resolves the listener. Each frame it
// follows source and listener transforms (position + velocity for doppler) and
// pushes live Inspector edits (volume/pitch/loop) to the running voices. On play
// end it stops every voice it started.

namespace Luma::Audio {

struct AudioSceneSystemServices {
    // The process-wide audio engine (device + mixer). Not owned; must outlive the
    // play session. When null (or the engine has no device) the system is inert.
    AudioEngine* engine = nullptr;

    // Resolves a Sound asset virtual path ("/Game/.../S_Shot") to a file on disk.
    std::function<std::optional<std::filesystem::path>(std::string_view)> resolveSound;
    // Resolves an Audio Mixer asset virtual path to a file on disk (optional).
    std::function<std::optional<std::filesystem::path>(std::string_view)> resolveMixer;

    // The project's startup mixer (virtual path). Applied on play begin; empty
    // uses the engine's current mixer (the default console).
    std::string startupMixer;
};

class AudioSceneSystem final : public ISceneSystem {
public:
    explicit AudioSceneSystem(AudioSceneSystemServices services);

    std::string_view Id() const override { return "Engine.Audio"; }
    void OnPlayBegin(Scene& scene) override;
    void Update(Scene& scene, f64 seconds) override;
    void OnPlayEnd(Scene& scene) override;

private:
    // One live source voice and the state needed to follow its transform.
    struct SourceVoice {
        VoiceHandle voice = 0;
        Math::Vec3 lastPosition{};
        bool hasLast = false;
    };

    void StartSource(Scene& scene, Entity entity);
    void UpdateListener(Scene& scene, f64 seconds);
    Entity ResolveListener(Scene& scene) const;

    AudioSceneSystemServices m_services;
    std::unordered_map<u32, SourceVoice> m_voices;  // keyed by entt integral id
    Math::Vec3 m_lastListenerPos{};
    bool m_hasLastListener = false;
};

// Registers the Audio scene system (order runs after gameplay has moved actors,
// so positions are current). Returns the registration token.
RegistrationToken RegisterAudioSceneSystem(SceneSystemRegistry& registry,
                                           AudioSceneSystemServices services, i32 order = 90);

}  // namespace Luma::Audio
