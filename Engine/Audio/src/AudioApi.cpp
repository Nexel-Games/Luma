#include "Luma/Audio/AudioApi.h"

#include <algorithm>
#include <cctype>

#include "Luma/Audio/Spatial.h"

namespace Luma::Audio::Api {

namespace {

std::string ToLower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

// Resolves an attenuation model name (case-insensitive). Returns false on an
// unknown name so the agent/user gets a clear error instead of a silent default.
bool ParseAttenuationModel(const std::string& name, AudioAttenuationModel& out) {
    const std::string n = ToLower(name);
    if (n == "none") { out = AudioAttenuationModel::None; return true; }
    if (n == "inverse") { out = AudioAttenuationModel::Inverse; return true; }
    if (n == "linear") { out = AudioAttenuationModel::Linear; return true; }
    if (n == "exponential" || n == "exp") { out = AudioAttenuationModel::Exponential; return true; }
    return false;
}

// Fetches the AudioSource on `entity`, or null with a filled-in reason.
AudioSourceComponent* Source(Scene& scene, Entity entity, Result& err) {
    if (!scene.IsValid(entity)) {
        err = Result::Fail("Entity is not valid");
        return nullptr;
    }
    auto* src = scene.Registry().try_get<AudioSourceComponent>(entity);
    if (!src) {
        err = Result::Fail("Entity has no AudioSource component");
        return nullptr;
    }
    return src;
}

f32 Clamp(f32 v, f32 lo, f32 hi) { return v < lo ? lo : (v > hi ? hi : v); }

}  // namespace

// ---- AudioSource authoring -----------------------------------------------------

Result AddAudioSource(Scene& scene, Entity entity) {
    if (!scene.IsValid(entity)) return Result::Fail("Entity is not valid");
    if (scene.Registry().all_of<AudioSourceComponent>(entity))
        return Result::Ok();  // idempotent
    scene.Registry().emplace<AudioSourceComponent>(entity);
    return Result::Ok();
}

Result RemoveAudioSource(Scene& scene, Entity entity) {
    if (!scene.IsValid(entity)) return Result::Fail("Entity is not valid");
    scene.Registry().remove<AudioSourceComponent>(entity);
    return Result::Ok();
}

bool HasAudioSource(const Scene& scene, Entity entity) {
    return scene.IsValid(entity) && scene.Registry().all_of<AudioSourceComponent>(entity);
}

Result SetSound(Scene& scene, Entity entity, const std::string& soundVirtualPath) {
    Result err;
    if (auto* s = Source(scene, entity, err)) { s->sound = soundVirtualPath; return Result::Ok(); }
    return err;
}

Result SetBus(Scene& scene, Entity entity, const std::string& busName) {
    Result err;
    if (auto* s = Source(scene, entity, err)) {
        s->bus = busName.empty() ? std::string(kMasterBusName) : busName;
        return Result::Ok();
    }
    return err;
}

Result SetVolume(Scene& scene, Entity entity, f32 volume) {
    Result err;
    if (auto* s = Source(scene, entity, err)) { s->volume = Clamp(volume, 0.0f, 2.0f); return Result::Ok(); }
    return err;
}

Result SetPitch(Scene& scene, Entity entity, f32 pitch) {
    Result err;
    if (auto* s = Source(scene, entity, err)) { s->pitch = Clamp(pitch, 0.1f, 4.0f); return Result::Ok(); }
    return err;
}

Result SetLoop(Scene& scene, Entity entity, bool loop) {
    Result err;
    if (auto* s = Source(scene, entity, err)) { s->loop = loop; return Result::Ok(); }
    return err;
}

Result SetPlayOnWake(Scene& scene, Entity entity, bool playOnWake) {
    Result err;
    if (auto* s = Source(scene, entity, err)) { s->playOnWake = playOnWake; return Result::Ok(); }
    return err;
}

Result SetStreaming(Scene& scene, Entity entity, bool stream) {
    Result err;
    if (auto* s = Source(scene, entity, err)) { s->stream = stream; return Result::Ok(); }
    return err;
}

Result SetPriority(Scene& scene, Entity entity, i32 priority) {
    Result err;
    if (auto* s = Source(scene, entity, err)) { s->priority = priority; return Result::Ok(); }
    return err;
}

Result SetSpatial(Scene& scene, Entity entity, bool is3D) {
    Result err;
    if (auto* s = Source(scene, entity, err)) {
        s->spatialization = is3D ? AudioSpatialization::Is3D : AudioSpatialization::Is2D;
        return Result::Ok();
    }
    return err;
}

Result SetPan(Scene& scene, Entity entity, f32 pan) {
    Result err;
    if (auto* s = Source(scene, entity, err)) { s->pan = Clamp(pan, -1.0f, 1.0f); return Result::Ok(); }
    return err;
}

Result SetAttenuation(Scene& scene, Entity entity, const std::string& model, f32 minDistance,
                      f32 maxDistance, f32 rolloff) {
    Result err;
    auto* s = Source(scene, entity, err);
    if (!s) return err;
    AudioAttenuationModel m{};
    if (!ParseAttenuationModel(model, m))
        return Result::Fail("Unknown attenuation model '" + model +
                            "' (expected None, Inverse, Linear, or Exponential)");
    s->attenuationModel = m;
    s->minDistance = std::max(0.0f, minDistance);
    s->maxDistance = std::max(s->minDistance, maxDistance);
    s->attenuationRolloff = std::max(0.0f, rolloff);
    return Result::Ok();
}

Result SetDoppler(Scene& scene, Entity entity, f32 dopplerFactor) {
    Result err;
    if (auto* s = Source(scene, entity, err)) {
        s->dopplerFactor = std::max(0.0f, dopplerFactor);
        return Result::Ok();
    }
    return err;
}

// ---- AudioListener authoring ---------------------------------------------------

Result SetAudioListener(Scene& scene, Entity entity, bool active) {
    if (!scene.IsValid(entity)) return Result::Fail("Entity is not valid");
    if (active) {
        // Exactly one active listener: clear the flag on every other one.
        for (Entity e : scene.Registry().view<AudioListenerComponent>()) {
            if (e != entity) scene.Registry().get<AudioListenerComponent>(e).active = false;
        }
    }
    auto& lc = scene.Registry().get_or_emplace<AudioListenerComponent>(entity);
    lc.active = active;
    return Result::Ok();
}

Result RemoveAudioListener(Scene& scene, Entity entity) {
    if (!scene.IsValid(entity)) return Result::Fail("Entity is not valid");
    scene.Registry().remove<AudioListenerComponent>(entity);
    return Result::Ok();
}

Entity ActiveListener(const Scene& scene) {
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

// ---- Mixer authoring -----------------------------------------------------------

Result AddBus(AudioMixerAsset& mixer, const std::string& name, std::string* outName) {
    AudioBusDef def;
    def.name = name.empty() ? "Bus" : name;
    if (def.name == kMasterBusName) def.name = "Bus";  // Master is implicit, never a stored bus
    def.parent = std::string(kMasterBusName);
    // AudioBusGraph::Add makes the name unique against the existing set and
    // returns the final name.
    std::string finalName = mixer.graph.Add(std::move(def));
    if (outName) *outName = finalName;
    return Result::Ok();
}

Result RemoveBus(AudioMixerAsset& mixer, const std::string& name) {
    if (name == kMasterBusName) return Result::Fail("The Master bus cannot be removed");
    if (!mixer.graph.Find(name)) return Result::Fail("No bus named '" + name + "'");
    mixer.graph.Remove(name);
    return Result::Ok();
}

Result RenameBus(AudioMixerAsset& mixer, const std::string& from, const std::string& to) {
    if (from == kMasterBusName) return Result::Fail("The Master bus cannot be renamed");
    if (to.empty()) return Result::Fail("New bus name is empty");
    if (to == kMasterBusName) return Result::Fail("'Master' is reserved");
    if (!mixer.graph.Find(from)) return Result::Fail("No bus named '" + from + "'");
    if (mixer.graph.Find(to)) return Result::Fail("A bus named '" + to + "' already exists");
    mixer.graph.Rename(from, to);
    return Result::Ok();
}

Result RouteBus(AudioMixerAsset& mixer, const std::string& bus, const std::string& parent) {
    if (bus == kMasterBusName) return Result::Fail("The Master bus has no parent");
    if (!mixer.graph.Find(bus)) return Result::Fail("No bus named '" + bus + "'");
    std::string p = parent.empty() ? std::string(kMasterBusName) : parent;
    if (p != kMasterBusName && !mixer.graph.Find(p))
        return Result::Fail("No parent bus named '" + p + "'");
    if (!mixer.graph.Reparent(bus, p))
        return Result::Fail("Cannot route '" + bus + "' under '" + p + "' (would create a cycle)");
    return Result::Ok();
}

Result SetBusGainDb(AudioMixerAsset& mixer, const std::string& bus, f32 gainDb) {
    if (bus == kMasterBusName) { mixer.masterGainDb = ClampFaderDb(gainDb); return Result::Ok(); }
    auto* b = mixer.graph.Find(bus);
    if (!b) return Result::Fail("No bus named '" + bus + "'");
    b->gainDb = ClampFaderDb(gainDb);
    return Result::Ok();
}

Result SetBusMute(AudioMixerAsset& mixer, const std::string& bus, bool mute) {
    if (bus == kMasterBusName) { mixer.masterMute = mute; return Result::Ok(); }
    auto* b = mixer.graph.Find(bus);
    if (!b) return Result::Fail("No bus named '" + bus + "'");
    b->mute = mute;
    return Result::Ok();
}

Result SetBusSolo(AudioMixerAsset& mixer, const std::string& bus, bool solo) {
    if (bus == kMasterBusName) { mixer.masterSolo = solo; return Result::Ok(); }
    auto* b = mixer.graph.Find(bus);
    if (!b) return Result::Fail("No bus named '" + bus + "'");
    b->solo = solo;
    return Result::Ok();
}

Result SetBusPan(AudioMixerAsset& mixer, const std::string& bus, f32 pan) {
    if (bus == kMasterBusName) return Result::Fail("The Master bus does not pan");
    auto* b = mixer.graph.Find(bus);
    if (!b) return Result::Fail("No bus named '" + bus + "'");
    b->pan = Clamp(pan, -1.0f, 1.0f);
    return Result::Ok();
}

Result SetMasterGainDb(AudioMixerAsset& mixer, f32 gainDb) {
    mixer.masterGainDb = ClampFaderDb(gainDb);
    return Result::Ok();
}

std::vector<std::string> ListBuses(const AudioMixerAsset& mixer) {
    std::vector<std::string> names;
    names.emplace_back(kMasterBusName);
    for (const auto& b : mixer.graph.Buses()) names.push_back(b.name);
    return names;
}

// ---- Mixer effect chains -------------------------------------------------------

namespace {

// The effect chain for a bus name ("" / "Master" = the master chain). Returns
// null for an unknown bus.
std::vector<AudioEffectDef>* ChainFor(AudioMixerAsset& mixer, const std::string& bus) {
    if (bus.empty() || bus == kMasterBusName) return &mixer.masterEffects;
    if (AudioBusDef* b = mixer.graph.Find(bus)) return &b->effects;
    return nullptr;
}
const std::vector<AudioEffectDef>* ChainFor(const AudioMixerAsset& mixer, const std::string& bus) {
    if (bus.empty() || bus == kMasterBusName) return &mixer.masterEffects;
    if (const AudioBusDef* b = mixer.graph.Find(bus)) return &b->effects;
    return nullptr;
}

}  // namespace

std::vector<std::string> ListEffectTypes() {
    std::vector<std::string> keys;
    for (u8 i = 0; i < static_cast<u8>(AudioEffectType::Count); ++i)
        keys.emplace_back(AudioEffectTypeKey(static_cast<AudioEffectType>(i)));
    return keys;
}

std::string EffectTypeLabel(const std::string& typeKey) {
    AudioEffectType t;
    if (!AudioEffectTypeFromKey(typeKey, t)) return {};
    return AudioEffectTypeName(t);
}

usize EffectCount(const AudioMixerAsset& mixer, const std::string& bus) {
    const std::vector<AudioEffectDef>* chain = ChainFor(mixer, bus);
    return chain ? chain->size() : 0;
}

Result AddEffect(AudioMixerAsset& mixer, const std::string& bus, const std::string& typeKey,
                 usize* outIndex) {
    std::vector<AudioEffectDef>* chain = ChainFor(mixer, bus);
    if (chain == nullptr) return Result::Fail("Unknown bus '" + bus + "'");
    AudioEffectType type;
    if (!AudioEffectTypeFromKey(typeKey, type))
        return Result::Fail("Unknown effect type '" + typeKey + "'");
    chain->push_back(MakeEffect(type));
    if (outIndex) *outIndex = chain->size() - 1;
    return Result::Ok();
}

Result RemoveEffect(AudioMixerAsset& mixer, const std::string& bus, usize index) {
    std::vector<AudioEffectDef>* chain = ChainFor(mixer, bus);
    if (chain == nullptr) return Result::Fail("Unknown bus '" + bus + "'");
    if (index >= chain->size()) return Result::Fail("Effect index out of range");
    chain->erase(chain->begin() + static_cast<std::ptrdiff_t>(index));
    return Result::Ok();
}

Result MoveEffect(AudioMixerAsset& mixer, const std::string& bus, usize from, usize to) {
    std::vector<AudioEffectDef>* chain = ChainFor(mixer, bus);
    if (chain == nullptr) return Result::Fail("Unknown bus '" + bus + "'");
    if (from >= chain->size() || to >= chain->size())
        return Result::Fail("Effect index out of range");
    if (from == to) return Result::Ok();
    AudioEffectDef moved = std::move((*chain)[from]);
    chain->erase(chain->begin() + static_cast<std::ptrdiff_t>(from));
    chain->insert(chain->begin() + static_cast<std::ptrdiff_t>(to), std::move(moved));
    return Result::Ok();
}

Result SetEffectBypass(AudioMixerAsset& mixer, const std::string& bus, usize index, bool bypass) {
    std::vector<AudioEffectDef>* chain = ChainFor(mixer, bus);
    if (chain == nullptr) return Result::Fail("Unknown bus '" + bus + "'");
    if (index >= chain->size()) return Result::Fail("Effect index out of range");
    (*chain)[index].bypass = bypass;
    return Result::Ok();
}

Result SetEffectMix(AudioMixerAsset& mixer, const std::string& bus, usize index, f32 mix) {
    std::vector<AudioEffectDef>* chain = ChainFor(mixer, bus);
    if (chain == nullptr) return Result::Fail("Unknown bus '" + bus + "'");
    if (index >= chain->size()) return Result::Fail("Effect index out of range");
    (*chain)[index].mix = std::clamp(mix, 0.0f, 1.0f);
    SanitizeEffect((*chain)[index]);  // forces mix=1 for types without wet/dry
    return Result::Ok();
}

Result RenameEffect(AudioMixerAsset& mixer, const std::string& bus, usize index,
                    const std::string& name) {
    std::vector<AudioEffectDef>* chain = ChainFor(mixer, bus);
    if (chain == nullptr) return Result::Fail("Unknown bus '" + bus + "'");
    if (index >= chain->size()) return Result::Fail("Effect index out of range");
    (*chain)[index].name = name.empty() ? AudioEffectTypeName((*chain)[index].type) : name;
    return Result::Ok();
}

Result SetEffectParam(AudioMixerAsset& mixer, const std::string& bus, usize index,
                      const std::string& paramKey, f32 value) {
    std::vector<AudioEffectDef>* chain = ChainFor(mixer, bus);
    if (chain == nullptr) return Result::Fail("Unknown bus '" + bus + "'");
    if (index >= chain->size()) return Result::Fail("Effect index out of range");
    AudioEffectDef& fx = (*chain)[index];
    usize paramIdx;
    if (!AudioEffectParamIndex(fx.type, paramKey, paramIdx))
        return Result::Fail("Effect '" + std::string(AudioEffectTypeName(fx.type)) +
                            "' has no parameter '" + paramKey + "'");
    if (paramIdx >= fx.params.size()) fx.params.resize(paramIdx + 1, 0.0f);
    fx.params[paramIdx] = value;
    SanitizeEffect(fx);  // clamps to the parameter's range
    return Result::Ok();
}

f32 GetEffectParam(const AudioMixerAsset& mixer, const std::string& bus, usize index,
                   const std::string& paramKey) {
    const std::vector<AudioEffectDef>* chain = ChainFor(mixer, bus);
    if (chain == nullptr || index >= chain->size()) return 0.0f;
    const AudioEffectDef& fx = (*chain)[index];
    usize paramIdx;
    if (!AudioEffectParamIndex(fx.type, paramKey, paramIdx)) return 0.0f;
    return fx.Param(paramIdx);
}

std::string EffectTypeAt(const AudioMixerAsset& mixer, const std::string& bus, usize index) {
    const std::vector<AudioEffectDef>* chain = ChainFor(mixer, bus);
    if (chain == nullptr || index >= chain->size()) return {};
    return AudioEffectTypeKey((*chain)[index].type);
}

// ---- Mixer asset files ---------------------------------------------------------

Result CreateMixerFile(const std::filesystem::path& file) {
    std::error_code ec;
    if (std::filesystem::exists(file, ec))
        return Result::Fail("A file already exists at '" + file.string() + "'");
    AudioMixerAsset mixer = AudioMixerAsset::Default();
    if (!SaveMixerToFile(mixer, file))
        return Result::Fail("Could not write mixer file '" + file.string() + "'");
    return Result::Ok();
}

// ---- Runtime control -----------------------------------------------------------

VoiceHandle PlayCue(AudioEngine& engine, const std::filesystem::path& file, const std::string& bus,
                    f32 volume, bool is3D, Math::Vec3 position) {
    PlayDesc desc;
    desc.file = file;
    desc.bus = bus.empty() ? std::string(kMasterBusName) : bus;
    desc.volume = volume;
    desc.spatial = is3D ? SpatializationMode::Is3D : SpatializationMode::Is2D;
    desc.position = position;
    return engine.Play(desc);
}

Result StopVoice(AudioEngine& engine, VoiceHandle voice, f32 fadeSeconds) {
    engine.Stop(voice, fadeSeconds);
    return Result::Ok();
}

}  // namespace Luma::Audio::Api
