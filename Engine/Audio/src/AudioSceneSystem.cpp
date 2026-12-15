#include "Luma/Audio/AudioSceneSystem.h"

#include <cmath>

#include "Luma/Core/Log.h"
#include "Luma/Scene/Components.h"

namespace Luma::Audio {
namespace {

SpatializationMode MapSpatialization(AudioSpatialization s) {
    return s == AudioSpatialization::Is3D ? SpatializationMode::Is3D : SpatializationMode::Is2D;
}

AttenuationModel MapAttenuation(AudioAttenuationModel m) {
    switch (m) {
        case AudioAttenuationModel::None: return AttenuationModel::None;
        case AudioAttenuationModel::Inverse: return AttenuationModel::Inverse;
        case AudioAttenuationModel::Linear: return AttenuationModel::Linear;
        case AudioAttenuationModel::Exponential: return AttenuationModel::Exponential;
    }
    return AttenuationModel::Inverse;
}

Math::Vec3 Normalized(const Math::Vec3& v) {
    const f32 len = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
    if (len <= 1.0e-6f) return Math::Vec3{0.0f, 0.0f, 0.0f};
    return Math::Vec3{v.x / len, v.y / len, v.z / len};
}

}  // namespace

AudioSceneSystem::AudioSceneSystem(AudioSceneSystemServices services)
    : m_services(std::move(services)) {}

void AudioSceneSystem::OnPlayBegin(Scene& scene) {
    m_voices.clear();
    m_hasLastListener = false;
    AudioEngine* engine = m_services.engine;
    if (engine == nullptr || !engine->Available()) return;

    // Apply the project's startup mixer so buses/routing are live before any
    // source plays. An unresolved/failed mixer leaves the engine's current one.
    if (!m_services.startupMixer.empty() && m_services.resolveMixer) {
        if (auto file = m_services.resolveMixer(m_services.startupMixer)) {
            AudioMixerAsset mixer;
            std::string error;
            if (LoadMixerFromFile(mixer, *file, &error)) {
                engine->ApplyMixer(mixer);
            } else {
                LUMA_LOG_WARN("Audio", "could not load startup mixer '{}': {}", file->string(), error);
            }
        }
    }

    engine->StopAll();

    // Start every Play-On-Wake source.
    for (Entity e : scene.Registry().view<AudioSourceComponent>()) {
        const AudioSourceComponent& src = scene.Registry().get<AudioSourceComponent>(e);
        if (src.playOnWake) StartSource(scene, e);
    }

    UpdateListener(scene, 0.0);
}

void AudioSceneSystem::StartSource(Scene& scene, Entity entity) {
    AudioEngine* engine = m_services.engine;
    if (engine == nullptr) return;
    const AudioSourceComponent& src = scene.Registry().get<AudioSourceComponent>(entity);
    if (src.sound.empty() || !m_services.resolveSound) return;
    auto file = m_services.resolveSound(src.sound);
    if (!file) {
        LUMA_LOG_WARN("Audio", "AudioSource references a sound that could not be resolved: '{}'",
                      src.sound);
        return;
    }

    Math::Vec3 position{};
    if (scene.Registry().all_of<TransformComponent>(entity))
        position = scene.Registry().get<TransformComponent>(entity).position;

    PlayDesc desc;
    desc.file = *file;
    desc.bus = src.bus;
    desc.volume = src.volume;
    desc.pitch = src.pitch;
    desc.loop = src.loop;
    desc.stream = src.stream;
    desc.fadeInSeconds = src.fadeInSeconds;
    desc.priority = src.priority;
    desc.spatial = MapSpatialization(src.spatialization);
    desc.position = position;
    desc.pan = src.pan;
    desc.attenuation.model = MapAttenuation(src.attenuationModel);
    desc.attenuation.minDistance = src.minDistance;
    desc.attenuation.maxDistance = src.maxDistance;
    desc.attenuation.rolloffFactor = src.attenuationRolloff;
    desc.dopplerFactor = src.dopplerFactor;
    desc.ownerTag = static_cast<u64>(entt::to_integral(entity));

    const VoiceHandle voice = engine->Play(desc);
    if (voice != 0) {
        SourceVoice sv;
        sv.voice = voice;
        sv.lastPosition = position;
        sv.hasLast = true;
        m_voices[entt::to_integral(entity)] = sv;
    }
}

Entity AudioSceneSystem::ResolveListener(Scene& scene) const {
    // The first active AudioListener, otherwise the primary camera, otherwise any
    // camera. This gives every scene a sensible default listener on the camera.
    for (Entity e : scene.Registry().view<AudioListenerComponent, TransformComponent>()) {
        if (scene.Registry().get<AudioListenerComponent>(e).active) return e;
    }
    Entity fallback = kNullEntity;
    for (Entity e : scene.Registry().view<CameraComponent, TransformComponent>()) {
        if (scene.Registry().get<CameraComponent>(e).primary) return e;
        if (fallback == kNullEntity) fallback = e;
    }
    return fallback;
}

void AudioSceneSystem::UpdateListener(Scene& scene, f64 seconds) {
    AudioEngine* engine = m_services.engine;
    if (engine == nullptr) return;
    const Entity listener = ResolveListener(scene);
    if (listener == kNullEntity || !scene.Registry().all_of<TransformComponent>(listener)) return;

    const TransformComponent& tf = scene.Registry().get<TransformComponent>(listener);
    const Math::Mat4 world = tf.Matrix();

    ListenerState state;
    state.position = tf.position;
    state.forward = Normalized(Math::Vec3{-world.m[8], -world.m[9], -world.m[10]});
    state.up = Normalized(Math::Vec3{world.m[4], world.m[5], world.m[6]});
    if (state.forward.x == 0.0f && state.forward.y == 0.0f && state.forward.z == 0.0f)
        state.forward = Math::Vec3{0.0f, 0.0f, -1.0f};
    if (state.up.x == 0.0f && state.up.y == 0.0f && state.up.z == 0.0f)
        state.up = Math::Vec3{0.0f, 1.0f, 0.0f};

    if (m_hasLastListener && seconds > 1.0e-5) {
        const f32 inv = static_cast<f32>(1.0 / seconds);
        state.velocity = (tf.position - m_lastListenerPos) * inv;
    }
    m_lastListenerPos = tf.position;
    m_hasLastListener = true;

    engine->SetListener(state);
}

void AudioSceneSystem::Update(Scene& scene, f64 seconds) {
    AudioEngine* engine = m_services.engine;
    if (engine == nullptr || !engine->Available()) return;

    const f32 invDt = seconds > 1.0e-5 ? static_cast<f32>(1.0 / seconds) : 0.0f;

    for (auto it = m_voices.begin(); it != m_voices.end();) {
        const Entity entity = static_cast<Entity>(it->first);
        SourceVoice& sv = it->second;
        if (!scene.IsValid(entity) || !scene.Registry().all_of<AudioSourceComponent>(entity) ||
            !engine->IsPlaying(sv.voice)) {
            engine->Stop(sv.voice);
            it = m_voices.erase(it);
            continue;
        }
        const AudioSourceComponent& src = scene.Registry().get<AudioSourceComponent>(entity);
        // Push live Inspector edits to the running voice.
        engine->SetVoiceVolume(sv.voice, src.volume);
        engine->SetVoicePitch(sv.voice, src.pitch);
        engine->SetVoiceLooping(sv.voice, src.loop);
        if (src.spatialization == AudioSpatialization::Is3D &&
            scene.Registry().all_of<TransformComponent>(entity)) {
            const Math::Vec3 pos = scene.Registry().get<TransformComponent>(entity).position;
            engine->SetVoicePosition(sv.voice, pos);
            if (sv.hasLast && invDt > 0.0f)
                engine->SetVoiceVelocity(sv.voice, (pos - sv.lastPosition) * invDt);
            sv.lastPosition = pos;
            sv.hasLast = true;
        }
        ++it;
    }

    UpdateListener(scene, seconds);
    engine->Update();
}

void AudioSceneSystem::OnPlayEnd(Scene&) {
    if (m_services.engine != nullptr) m_services.engine->StopAll();
    m_voices.clear();
    m_hasLastListener = false;
}

RegistrationToken RegisterAudioSceneSystem(SceneSystemRegistry& registry,
                                           AudioSceneSystemServices services, i32 order) {
    return registry.Register(std::make_unique<AudioSceneSystem>(std::move(services)), order);
}

}  // namespace Luma::Audio
