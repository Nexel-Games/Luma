#include "Luma/Audio/AudioEngine.h"

#include "Luma/Audio/Dsp/EffectDsp.h"
#include "Luma/Audio/Spatial.h"
#include "Luma/Core/Log.h"

#if defined(_MSC_VER)
#pragma warning(push, 0)
#endif
#include "miniaudio.h"
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

#include <algorithm>
#include <atomic>
#include <cmath>
#include <unordered_map>
#include <vector>

namespace Luma::Audio {
namespace {

// A passthrough metering node: copies its input to its output unchanged and
// records the peak sample magnitude of each block into an atomic the UI reads.
// Inserted between every bus group and its parent so levels are measured on the
// real post-fader signal. The node base must be the first member.
struct MeterNode {
    ma_node_base base;
    std::atomic<f32>* peak = nullptr;
    u32 channels = 2;
};

void MeterProcess(ma_node* pNode, const float** ppFramesIn, ma_uint32* pFrameCountIn,
                  float** ppFramesOut, ma_uint32* pFrameCountOut) {
    auto* self = reinterpret_cast<MeterNode*>(pNode);
    const ma_uint32 outCap = pFrameCountOut ? *pFrameCountOut : 0;
    const ma_uint32 inAvail = pFrameCountIn ? *pFrameCountIn : outCap;
    const ma_uint32 frames = outCap < inAvail ? outCap : inAvail;
    const float* in = ppFramesIn ? ppFramesIn[0] : nullptr;
    float* out = ppFramesOut ? ppFramesOut[0] : nullptr;
    f32 peak = 0.0f;
    if (in != nullptr && out != nullptr) {
        const ma_uint32 n = frames * self->channels;
        for (ma_uint32 i = 0; i < n; ++i) {
            const float s = in[i];
            out[i] = s;
            const float a = s < 0.0f ? -s : s;
            if (a > peak) peak = a;
        }
    }
    if (self->peak != nullptr && peak > 0.0f) {
        f32 prev = self->peak->load(std::memory_order_relaxed);
        while (peak > prev &&
               !self->peak->compare_exchange_weak(prev, peak, std::memory_order_relaxed)) {
        }
    }
    if (pFrameCountIn != nullptr) *pFrameCountIn = frames;
    if (pFrameCountOut != nullptr) *pFrameCountOut = frames;
}

ma_node_vtable g_meterVTable = {
    MeterProcess,
    nullptr,  // onGetRequiredInputFrameCount (not a resampler)
    1,        // input bus count
    1,        // output bus count
    0,        // flags
};

// A DSP effect node: wraps one Dsp::IEffectProcessor and processes its input
// block in place. Inserted into a bus's chain between the bus group and its
// meter (group -> fx0 -> ... -> fxN -> meter -> parent). The node base must be
// the first member so a ma_node* round-trips to the instance.
//
// Live parameter edits use a lock-free single-producer/single-consumer handoff:
// the game thread publishes a new AudioEffectDef via `pending`; the audio thread
// adopts it at the top of its next block and calls SetParams. No locks are taken
// on the audio thread, and each published def is freed exactly once.
struct EffectNode {
    ma_node_base base;
    Dsp::IEffectProcessor* proc = nullptr;   // owned by `owner`
    std::unique_ptr<Dsp::IEffectProcessor> owner;
    AudioEffectDef def;                       // audio-thread-owned current params
    std::atomic<AudioEffectDef*> pending{nullptr};
    AudioEffectType typeTag = AudioEffectType::ParametricEq;  // immutable after build (game-thread safe)
    u32 channels = 2;
    bool ready = false;

    ~EffectNode() { delete pending.exchange(nullptr, std::memory_order_acq_rel); }
};

void EffectProcess(ma_node* pNode, const float** ppFramesIn, ma_uint32* pFrameCountIn,
                   float** ppFramesOut, ma_uint32* pFrameCountOut) {
    auto* self = reinterpret_cast<EffectNode*>(pNode);
    const ma_uint32 outCap = pFrameCountOut ? *pFrameCountOut : 0;
    const ma_uint32 inAvail = pFrameCountIn ? *pFrameCountIn : outCap;
    const ma_uint32 frames = outCap < inAvail ? outCap : inAvail;
    const float* in = ppFramesIn ? ppFramesIn[0] : nullptr;
    float* out = ppFramesOut ? ppFramesOut[0] : nullptr;
    const u32 ch = self->channels;

    if (out != nullptr) {
        const ma_uint32 n = frames * ch;
        if (in != nullptr) std::copy(in, in + n, out);
        else std::fill(out, out + n, 0.0f);  // silent input: effect tails still ring

        // Adopt any pending parameter change published by the game thread.
        if (AudioEffectDef* p = self->pending.exchange(nullptr, std::memory_order_acquire)) {
            self->def = std::move(*p);
            delete p;
            if (self->proc) self->proc->SetParams(self->def);
        }
        if (self->proc) self->proc->ProcessBlock(self->def, out, frames, ch);
    }
    if (pFrameCountIn != nullptr) *pFrameCountIn = frames;
    if (pFrameCountOut != nullptr) *pFrameCountOut = frames;
}

ma_node_vtable g_effectVTable = {
    EffectProcess,
    nullptr,  // onGetRequiredInputFrameCount
    1,        // input bus count
    1,        // output bus count
    0,        // flags
};

ma_attenuation_model ToMaModel(AttenuationModel m) {
    switch (m) {
        case AttenuationModel::None: return ma_attenuation_model_none;
        case AttenuationModel::Inverse: return ma_attenuation_model_inverse;
        case AttenuationModel::Linear: return ma_attenuation_model_linear;
        case AttenuationModel::Exponential: return ma_attenuation_model_exponential;
    }
    return ma_attenuation_model_inverse;
}

}  // namespace

struct Bus {
    std::string name;
    std::string parent;
    ma_sound_group group{};
    MeterNode meter{};
    std::vector<std::unique_ptr<EffectNode>> effects;  // ordered insert chain
    ma_node* outputNode = nullptr;  // the node a child/parent attaches to (meter, else last fx/group)
    bool groupReady = false;
    bool meterReady = false;
    std::atomic<f32> peak{0.0f};  // written by the audio thread
    f32 displayPeak = 0.0f;       // decayed hold, game thread only
};

struct Voice {
    ma_sound sound{};
    VoiceHandle handle = 0;
    u64 ownerTag = 0;
    std::string bus;
    i32 priority = 0;
    bool spatial = false;
    f32 volume = 1.0f;
    Math::Vec3 position{};
    bool ready = false;
    bool stopping = false;  // a fade-out stop is in progress; reap once silent
    f64 startTime = 0.0;
};

struct AudioEngine::Impl {
    ma_engine engine{};
    bool engineReady = false;
    bool warned = false;
    AudioEngineConfig config;
    AudioMixerAsset mixer;
    ListenerState listener;
    VoiceHandle nextHandle = 1;
    f64 clock = 0.0;

    std::unordered_map<std::string, std::unique_ptr<Bus>> buses;
    std::unique_ptr<Bus> master;
    std::vector<std::unique_ptr<Voice>> voices;

    u32 Channels() const { return engineReady ? ma_engine_get_channels(const_cast<ma_engine*>(&engine)) : config.channels; }

    ma_node* Endpoint() { return ma_engine_get_endpoint(&engine); }

    bool InitMeter(Bus& b) {
        const u32 channels = Channels();
        ma_node_config cfg = ma_node_config_init();
        cfg.vtable = &g_meterVTable;
        const ma_uint32 chans[1] = {channels};
        cfg.pInputChannels = chans;
        cfg.pOutputChannels = chans;
        b.meter.peak = &b.peak;
        b.meter.channels = channels;
        const ma_result r =
            ma_node_init(ma_engine_get_node_graph(&engine), &cfg, nullptr, &b.meter.base);
        b.meterReady = (r == MA_SUCCESS);
        return b.meterReady;
    }

    ma_node* BusInputNode(const std::string& name) {
        // The node a child/source attaches to in order to feed `name`'s mix.
        if (name.empty() || name == kMasterBusName) return master ? &master->group : Endpoint();
        auto it = buses.find(name);
        if (it != buses.end() && it->second->groupReady) return &it->second->group;
        return master ? &master->group : Endpoint();
    }

    // Tears down one bus's nodes. Effects sit between the group and the meter, so
    // free them first, then the meter, then the group. Every ma_node_uninit fully
    // detaches, so this only needs to avoid touching a freed node.
    void DestroyBusNodes(Bus& b) {
        for (auto& e : b.effects) {
            if (e && e->ready) ma_node_uninit(&e->base, nullptr);
        }
        b.effects.clear();
        if (b.meterReady) { ma_node_uninit(&b.meter.base, nullptr); b.meterReady = false; }
        if (b.groupReady) { ma_sound_group_uninit(&b.group); b.groupReady = false; }
        b.outputNode = nullptr;
    }

    void DestroyGraph() {
        // Voices first (they attach to group inputs), then each bus's nodes.
        for (auto& v : voices) {
            if (v->ready) ma_sound_uninit(&v->sound);
        }
        voices.clear();
        for (auto& [name, b] : buses) DestroyBusNodes(*b);
        buses.clear();
        if (master) {
            DestroyBusNodes(*master);
            master.reset();
        }
    }

    // Builds the DSP effect nodes for `chain` into `b.effects` (not yet linked).
    // An effect whose node fails to initialize is dropped so the chain stays
    // valid. Call LinkInternal afterward to wire group -> fx... -> meter.
    void InitEffectChain(Bus& b, const std::vector<AudioEffectDef>& chain) {
        const u32 channels = Channels();
        for (const AudioEffectDef& def : chain) {
            auto e = std::make_unique<EffectNode>();
            e->channels = channels;
            e->def = def;
            e->typeTag = def.type;
            SanitizeEffect(e->def);
            e->owner = Dsp::MakeEffectProcessor(e->def.type);
            e->proc = e->owner.get();
            e->proc->Prepare(SampleRateHz(), channels);
            e->proc->SetParams(e->def);

            ma_node_config cfg = ma_node_config_init();
            cfg.vtable = &g_effectVTable;
            const ma_uint32 chans[1] = {channels};
            cfg.pInputChannels = chans;
            cfg.pOutputChannels = chans;
            if (ma_node_init(ma_engine_get_node_graph(&engine), &cfg, nullptr, &e->base) ==
                MA_SUCCESS) {
                e->ready = true;
                b.effects.push_back(std::move(e));
            }
            // else: drop this effect (keeps the rest of the chain intact).
        }
    }

    // Wires a bus's internal signal path: group -> fx0 -> ... -> fxN -> meter,
    // and records the bus's output node (what a child or parent attaches to).
    void LinkInternal(Bus& b) {
        ma_node* prev = b.groupReady ? static_cast<ma_node*>(&b.group) : nullptr;
        if (prev == nullptr) { b.outputNode = nullptr; return; }
        for (auto& e : b.effects) {
            if (!e->ready) continue;
            ma_node_attach_output_bus(prev, 0, &e->base, 0);
            prev = &e->base;
        }
        if (b.meterReady) {
            ma_node_attach_output_bus(prev, 0, &b.meter.base, 0);
            b.outputNode = &b.meter.base;
        } else {
            b.outputNode = prev;  // no meter: last effect (or group) is the output
        }
    }

    u32 SampleRateHz() const {
        return engineReady ? ma_engine_get_sample_rate(const_cast<ma_engine*>(&engine))
                           : (config.sampleRate ? config.sampleRate : 48000);
    }

    void BuildGraph() {
        if (!engineReady) return;
        DestroyGraph();

        // Master: group -> [effects] -> meter -> endpoint.
        master = std::make_unique<Bus>();
        master->name = kMasterBusName;
        if (ma_sound_group_init(&engine, 0, nullptr, &master->group) == MA_SUCCESS) {
            master->groupReady = true;
            InitMeter(*master);
            InitEffectChain(*master, mixer.masterEffects);
            LinkInternal(*master);  // group -> fx... -> meter
            if (master->meterReady)
                ma_node_attach_output_bus(&master->meter.base, 0, Endpoint(), 0);
            else if (master->outputNode)
                ma_node_attach_output_bus(master->outputNode, 0, Endpoint(), 0);
        }

        // Child buses: create every group + effects + meter first (internal path
        // wired), then route each bus's output node into its resolved parent.
        for (const AudioBusDef& def : mixer.graph.Buses()) {
            auto b = std::make_unique<Bus>();
            b->name = def.name;
            b->parent = def.parent;
            if (ma_sound_group_init(&engine, 0, nullptr, &b->group) == MA_SUCCESS) {
                b->groupReady = true;
                InitMeter(*b);
                InitEffectChain(*b, def.effects);
                LinkInternal(*b);  // group -> fx... -> meter
            }
            buses.emplace(def.name, std::move(b));
        }
        for (const AudioBusDef& def : mixer.graph.Buses()) {
            auto it = buses.find(def.name);
            if (it == buses.end() || !it->second->groupReady) continue;
            Bus& b = *it->second;
            ma_node* dest = BusInputNode(def.parent);
            ma_node* src = b.outputNode ? b.outputNode : static_cast<ma_node*>(&b.group);
            ma_node_attach_output_bus(src, 0, dest, 0);
        }
        ApplyBusParams();
    }

    // Pushes the mixer's fader/mute/solo/pan values onto the live groups. Group
    // volume is the bus's OWN linear gain; the node graph multiplies parent gains
    // along the routing chain automatically.
    void ApplyBusParams() {
        if (master && master->groupReady) {
            const f32 g = master->groupReady ? DbToLinear(ClampFaderDb(mixer.masterGainDb)) : 1.0f;
            ma_sound_group_set_volume(&master->group, mixer.masterMute ? 0.0f : g);
        }
        for (const AudioBusDef& def : mixer.graph.Buses()) {
            auto it = buses.find(def.name);
            if (it == buses.end() || !it->second->groupReady) continue;
            f32 g = def.mute ? 0.0f : DbToLinear(ClampFaderDb(def.gainDb));
            if (mixer.graph.SilencedBySolo(def.name, mixer.masterSolo)) g = 0.0f;
            ma_sound_group_set_volume(&it->second->group, g);
            ma_sound_group_set_pan(&it->second->group, std::clamp(def.pan, -1.0f, 1.0f));
        }
    }

    // Whether the live graph can absorb `inc` without a rebuild: the routing
    // topology (bus set, names, parents) and every effect chain's types/length
    // are unchanged, so only continuous values (faders, pan, mute/solo, effect
    // parameters, bypass, mix) differ. Reads only immutable, game-thread-stable
    // fields (typeTag, parent, vector sizes), never the audio-thread-owned def.
    bool CanUpdateInPlace(const AudioMixerAsset& inc) const {
        if (!master || !master->groupReady) return false;
        if (inc.masterEffects.size() != master->effects.size()) return false;
        for (usize i = 0; i < master->effects.size(); ++i)
            if (inc.masterEffects[i].type != master->effects[i]->typeTag) return false;

        if (inc.graph.Buses().size() != buses.size()) return false;
        for (const AudioBusDef& def : inc.graph.Buses()) {
            auto it = buses.find(def.name);
            if (it == buses.end() || !it->second->groupReady) return false;
            const Bus& b = *it->second;
            if (b.parent != def.parent) return false;  // a route change needs relinking
            if (def.effects.size() != b.effects.size()) return false;
            for (usize i = 0; i < b.effects.size(); ++i)
                if (def.effects[i].type != b.effects[i]->typeTag) return false;
        }
        return true;
    }

    // Publishes each effect's current parameters to its live node (lock-free).
    void PushLiveEffects(const AudioMixerAsset& inc) {
        auto push = [](Bus& b, const std::vector<AudioEffectDef>& chain) {
            for (usize i = 0; i < b.effects.size() && i < chain.size(); ++i) {
                auto* nd = new AudioEffectDef(chain[i]);
                SanitizeEffect(*nd);
                delete b.effects[i]->pending.exchange(nd, std::memory_order_release);
            }
        };
        if (master) push(*master, inc.masterEffects);
        for (const AudioBusDef& def : inc.graph.Buses()) {
            auto it = buses.find(def.name);
            if (it != buses.end()) push(*it->second, def.effects);
        }
    }

    Voice* FindVoice(VoiceHandle h) {
        if (h == 0) return nullptr;
        for (auto& v : voices)
            if (v->handle == h) return v.get();
        return nullptr;
    }

    // An audibility estimate for voice stealing: louder / nearer = more audible.
    f32 Audibility(const Voice& v) const {
        if (!v.spatial) return v.volume;
        const Math::Vec3 d = v.position - listener.position;
        const f32 dist = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
        Attenuation a;  // default inverse model for the estimate
        return v.volume * AttenuationGain(a, dist);
    }

    // Reaps voices that are finished: a non-looping one-shot that reached its
    // end, or a voice whose fade-out stop has gone silent. Paused and
    // start-paused voices (not playing, not at end, not stopping) are kept.
    void Reap() {
        for (auto it = voices.begin(); it != voices.end();) {
            Voice& v = **it;
            if (!v.ready) {
                ++it;
                continue;
            }
            const bool looping = ma_sound_is_looping(&v.sound) == MA_TRUE;
            const bool ended = ma_sound_at_end(&v.sound) == MA_TRUE;
            const bool playing = ma_sound_is_playing(&v.sound) == MA_TRUE;
            const bool finished = (!looping && ended) || (v.stopping && !playing);
            if (finished) {
                ma_sound_uninit(&v.sound);
                it = voices.erase(it);
            } else {
                ++it;
            }
        }
    }

    usize ActiveCount() const {
        usize n = 0;
        for (const auto& v : voices)
            if (v->ready) ++n;
        return n;
    }
};

AudioEngine::AudioEngine() : m_impl(std::make_unique<Impl>()) {}
AudioEngine::~AudioEngine() { Shutdown(); }

bool AudioEngine::Init(const AudioEngineConfig& config, std::string* error) {
    if (m_impl->engineReady) {
        if (error) *error = {};
        return true;
    }
    m_impl->config = config;
    if (m_impl->config.maxVoices == 0) m_impl->config.maxVoices = 32;

    ma_engine_config cfg = ma_engine_config_init();
    if (config.sampleRate != 0) cfg.sampleRate = config.sampleRate;
    if (config.channels != 0) cfg.channels = config.channels;

    const ma_result r = ma_engine_init(&cfg, &m_impl->engine);
    if (r != MA_SUCCESS) {
        const std::string message =
            "Audio is unavailable: no output device could be opened (" +
            std::string(ma_result_description(r)) + ")";
        if (error) *error = message;
        if (!m_impl->warned) {
            LUMA_USER_WARN("Audio", "{}", message);
            m_impl->warned = true;
        }
        return false;
    }
    m_impl->engineReady = true;
    if (m_impl->mixer.graph.Empty()) m_impl->mixer = AudioMixerAsset::Default();
    m_impl->BuildGraph();
    LUMA_LOG_INFO("Audio", "engine ready: {} Hz, {} ch, {} voices max",
                  ma_engine_get_sample_rate(&m_impl->engine),
                  ma_engine_get_channels(&m_impl->engine), m_impl->config.maxVoices);
    if (error) *error = {};
    return true;
}

void AudioEngine::Shutdown() {
    if (m_impl == nullptr) return;
    if (m_impl->engineReady) {
        m_impl->DestroyGraph();
        ma_engine_uninit(&m_impl->engine);
        m_impl->engineReady = false;
    }
}

bool AudioEngine::Available() const { return m_impl->engineReady; }
u32 AudioEngine::SampleRate() const {
    return m_impl->engineReady ? ma_engine_get_sample_rate(&m_impl->engine) : m_impl->config.sampleRate;
}
u32 AudioEngine::Channels() const { return m_impl->Channels(); }

void AudioEngine::ApplyMixer(const AudioMixerAsset& mixer) {
    AudioMixerAsset incoming = mixer;
    incoming.Sanitize();
    if (!m_impl->engineReady) {
        m_impl->mixer = std::move(incoming);
        return;
    }
    // When only continuous values changed (faders, pan, mute/solo, effect
    // parameters), update the live nodes in place so playing voices and effect
    // tails are never interrupted. A structural change (bus add/remove/rename,
    // route change, or an effect added/removed/reordered/retyped) rebuilds.
    if (m_impl->CanUpdateInPlace(incoming)) {
        m_impl->mixer = std::move(incoming);
        m_impl->ApplyBusParams();
        m_impl->PushLiveEffects(m_impl->mixer);
    } else {
        m_impl->mixer = std::move(incoming);
        m_impl->BuildGraph();
    }
}

const AudioMixerAsset& AudioEngine::Mixer() const { return m_impl->mixer; }

void AudioEngine::SetMasterVolume(f32 linear) {
    m_impl->mixer.masterGainDb = ClampFaderDb(LinearToDb(std::max(0.0f, linear)));
    if (m_impl->engineReady) m_impl->ApplyBusParams();
}
f32 AudioEngine::MasterVolume() const { return DbToLinear(ClampFaderDb(m_impl->mixer.masterGainDb)); }

void AudioEngine::SetBusGainDb(std::string_view bus, f32 db) {
    if (bus.empty() || bus == kMasterBusName) {
        m_impl->mixer.masterGainDb = ClampFaderDb(db);
    } else if (AudioBusDef* b = m_impl->mixer.graph.Find(bus)) {
        b->gainDb = ClampFaderDb(db);
    } else {
        return;
    }
    if (m_impl->engineReady) m_impl->ApplyBusParams();
}
void AudioEngine::SetBusVolume(std::string_view bus, f32 linear) {
    SetBusGainDb(bus, LinearToDb(std::max(0.0f, linear)));
}
void AudioEngine::SetBusMute(std::string_view bus, bool mute) {
    if (bus.empty() || bus == kMasterBusName) {
        m_impl->mixer.masterMute = mute;
    } else if (AudioBusDef* b = m_impl->mixer.graph.Find(bus)) {
        b->mute = mute;
    } else {
        return;
    }
    if (m_impl->engineReady) m_impl->ApplyBusParams();
}
void AudioEngine::SetBusSolo(std::string_view bus, bool solo) {
    if (bus.empty() || bus == kMasterBusName) {
        m_impl->mixer.masterSolo = solo;
    } else if (AudioBusDef* b = m_impl->mixer.graph.Find(bus)) {
        b->solo = solo;
    } else {
        return;
    }
    if (m_impl->engineReady) m_impl->ApplyBusParams();
}
void AudioEngine::SetBusPan(std::string_view bus, f32 pan) {
    if (AudioBusDef* b = m_impl->mixer.graph.Find(bus)) {
        b->pan = std::clamp(pan, -1.0f, 1.0f);
        if (m_impl->engineReady) m_impl->ApplyBusParams();
    }
}
bool AudioEngine::HasBus(std::string_view bus) const {
    return bus.empty() || bus == kMasterBusName || m_impl->mixer.graph.Find(bus) != nullptr;
}

void AudioEngine::SetListener(const ListenerState& state) {
    m_impl->listener = state;
    if (!m_impl->engineReady) return;
    ma_engine_listener_set_position(&m_impl->engine, 0, state.position.x, state.position.y,
                                    state.position.z);
    ma_engine_listener_set_direction(&m_impl->engine, 0, state.forward.x, state.forward.y,
                                     state.forward.z);
    ma_engine_listener_set_world_up(&m_impl->engine, 0, state.up.x, state.up.y, state.up.z);
    ma_engine_listener_set_velocity(&m_impl->engine, 0, state.velocity.x, state.velocity.y,
                                    state.velocity.z);
}
const ListenerState& AudioEngine::Listener() const { return m_impl->listener; }

VoiceHandle AudioEngine::Play(const PlayDesc& desc) {
    if (!m_impl->engineReady) return 0;
    if (desc.file.empty()) return 0;

    // Voice stealing: when at the polyphony cap, evict the weakest active voice
    // if the newcomer is at least as important; otherwise drop the request.
    if (m_impl->ActiveCount() >= m_impl->config.maxVoices) {
        Voice* weakest = nullptr;
        for (auto& v : m_impl->voices) {
            if (!v->ready) continue;
            if (weakest == nullptr) {
                weakest = v.get();
                continue;
            }
            if (v->priority < weakest->priority ||
                (v->priority == weakest->priority &&
                 m_impl->Audibility(*v) < m_impl->Audibility(*weakest))) {
                weakest = v.get();
            }
        }
        if (weakest == nullptr || desc.priority < weakest->priority) return 0;
        ma_sound_uninit(&weakest->sound);
        for (auto it = m_impl->voices.begin(); it != m_impl->voices.end(); ++it) {
            if (it->get() == weakest) {
                m_impl->voices.erase(it);
                break;
            }
        }
    }

    auto voice = std::make_unique<Voice>();
    voice->handle = m_impl->nextHandle++;
    voice->ownerTag = desc.ownerTag;
    voice->bus = desc.bus;
    voice->priority = desc.priority;
    voice->spatial = desc.spatial == SpatializationMode::Is3D;
    voice->volume = desc.volume;
    voice->position = desc.position;
    voice->startTime = m_impl->clock;

    ma_uint32 flags = desc.stream ? MA_SOUND_FLAG_STREAM : MA_SOUND_FLAG_DECODE;
    if (!voice->spatial) flags |= MA_SOUND_FLAG_NO_SPATIALIZATION;

    // Route the voice into its bus group (a real bus, else the master group).
    // When the bus graph failed to build, targetGroup stays null and the sound
    // attaches straight to the engine endpoint.
    ma_sound_group* targetGroup = nullptr;
    if (!desc.bus.empty() && desc.bus != kMasterBusName) {
        auto it = m_impl->buses.find(desc.bus);
        if (it != m_impl->buses.end() && it->second->groupReady) targetGroup = &it->second->group;
    }
    if (targetGroup == nullptr && m_impl->master && m_impl->master->groupReady)
        targetGroup = &m_impl->master->group;

    ma_result r;
#if defined(_WIN32)
    r = ma_sound_init_from_file_w(&m_impl->engine, desc.file.wstring().c_str(), flags, targetGroup,
                                  nullptr, &voice->sound);
#else
    r = ma_sound_init_from_file(&m_impl->engine, desc.file.string().c_str(), flags, targetGroup,
                                nullptr, &voice->sound);
#endif
    if (r != MA_SUCCESS) {
        LUMA_LOG_WARN("Audio", "could not play '{}': {}", desc.file.string(),
                      ma_result_description(r));
        return 0;
    }
    voice->ready = true;

    ma_sound_set_volume(&voice->sound, desc.volume);
    ma_sound_set_pitch(&voice->sound, desc.pitch > 0.0f ? desc.pitch : 1.0f);
    ma_sound_set_looping(&voice->sound, desc.loop ? MA_TRUE : MA_FALSE);

    if (voice->spatial) {
        ma_sound_set_spatialization_enabled(&voice->sound, MA_TRUE);
        Attenuation a = desc.attenuation;
        a.Sanitize();
        ma_sound_set_attenuation_model(&voice->sound, ToMaModel(a.model));
        ma_sound_set_position(&voice->sound, desc.position.x, desc.position.y, desc.position.z);
        ma_sound_set_velocity(&voice->sound, desc.velocity.x, desc.velocity.y, desc.velocity.z);
        ma_sound_set_min_distance(&voice->sound, a.minDistance);
        ma_sound_set_max_distance(&voice->sound, a.maxDistance);
        ma_sound_set_rolloff(&voice->sound, a.rolloffFactor);
        ma_sound_set_min_gain(&voice->sound, a.minGain);
        ma_sound_set_max_gain(&voice->sound, a.maxGain);
        ma_sound_set_doppler_factor(&voice->sound, std::max(0.0f, desc.dopplerFactor));
    } else {
        ma_sound_set_spatialization_enabled(&voice->sound, MA_FALSE);
        ma_sound_set_pan(&voice->sound, std::clamp(desc.pan, -1.0f, 1.0f));
    }

    if (desc.fadeInSeconds > 0.0f) {
        ma_sound_set_fade_in_milliseconds(&voice->sound, 0.0f, desc.volume,
                                          static_cast<ma_uint64>(desc.fadeInSeconds * 1000.0f));
    }

    if (!desc.startPaused) {
        if (ma_sound_start(&voice->sound) != MA_SUCCESS) {
            ma_sound_uninit(&voice->sound);
            return 0;
        }
    }

    const VoiceHandle handle = voice->handle;
    m_impl->voices.push_back(std::move(voice));
    return handle;
}

void AudioEngine::Stop(VoiceHandle voice, f32 fadeSeconds) {
    Voice* v = m_impl->FindVoice(voice);
    if (v == nullptr || !v->ready) return;
    if (fadeSeconds > 0.0f) {
        v->stopping = true;
        ma_sound_stop_with_fade_in_milliseconds(&v->sound,
                                                static_cast<ma_uint64>(fadeSeconds * 1000.0f));
    } else {
        ma_sound_stop(&v->sound);
        ma_sound_uninit(&v->sound);
        for (auto it = m_impl->voices.begin(); it != m_impl->voices.end(); ++it) {
            if (it->get() == v) {
                m_impl->voices.erase(it);
                break;
            }
        }
    }
}

void AudioEngine::StopAll() {
    for (auto& v : m_impl->voices)
        if (v->ready) ma_sound_uninit(&v->sound);
    m_impl->voices.clear();
}

void AudioEngine::StopByOwner(u64 ownerTag, f32 fadeSeconds) {
    if (fadeSeconds > 0.0f) {
        for (auto& v : m_impl->voices)
            if (v->ready && v->ownerTag == ownerTag) {
                v->stopping = true;
                ma_sound_stop_with_fade_in_milliseconds(
                    &v->sound, static_cast<ma_uint64>(fadeSeconds * 1000.0f));
            }
        return;
    }
    for (auto it = m_impl->voices.begin(); it != m_impl->voices.end();) {
        if ((*it)->ready && (*it)->ownerTag == ownerTag) {
            ma_sound_uninit(&(*it)->sound);
            it = m_impl->voices.erase(it);
        } else {
            ++it;
        }
    }
}

bool AudioEngine::IsPlaying(VoiceHandle voice) const {
    Voice* v = m_impl->FindVoice(voice);
    return v != nullptr && v->ready && ma_sound_is_playing(&v->sound) == MA_TRUE;
}

void AudioEngine::SetVoiceVolume(VoiceHandle voice, f32 linear) {
    if (Voice* v = m_impl->FindVoice(voice); v && v->ready) {
        v->volume = std::max(0.0f, linear);
        ma_sound_set_volume(&v->sound, v->volume);
    }
}
void AudioEngine::SetVoicePitch(VoiceHandle voice, f32 pitch) {
    if (Voice* v = m_impl->FindVoice(voice); v && v->ready)
        ma_sound_set_pitch(&v->sound, pitch > 0.0f ? pitch : 1.0f);
}
void AudioEngine::SetVoiceLooping(VoiceHandle voice, bool loop) {
    if (Voice* v = m_impl->FindVoice(voice); v && v->ready)
        ma_sound_set_looping(&v->sound, loop ? MA_TRUE : MA_FALSE);
}
void AudioEngine::SetVoicePaused(VoiceHandle voice, bool paused) {
    if (Voice* v = m_impl->FindVoice(voice); v && v->ready) {
        if (paused) ma_sound_stop(&v->sound);
        else ma_sound_start(&v->sound);
    }
}
void AudioEngine::SetVoicePosition(VoiceHandle voice, const Math::Vec3& position) {
    if (Voice* v = m_impl->FindVoice(voice); v && v->ready) {
        v->position = position;
        if (v->spatial) ma_sound_set_position(&v->sound, position.x, position.y, position.z);
    }
}
void AudioEngine::SetVoiceVelocity(VoiceHandle voice, const Math::Vec3& velocity) {
    if (Voice* v = m_impl->FindVoice(voice); v && v->ready && v->spatial)
        ma_sound_set_velocity(&v->sound, velocity.x, velocity.y, velocity.z);
}
void AudioEngine::SetVoiceBus(VoiceHandle voice, std::string_view bus) {
    Voice* v = m_impl->FindVoice(voice);
    if (v == nullptr || !v->ready) return;
    ma_sound_group* group = nullptr;
    if (!bus.empty() && bus != kMasterBusName) {
        auto it = m_impl->buses.find(std::string(bus));
        if (it != m_impl->buses.end() && it->second->groupReady) group = &it->second->group;
    }
    if (group == nullptr && m_impl->master && m_impl->master->groupReady) group = &m_impl->master->group;
    if (group != nullptr) {
        ma_node_attach_output_bus(&v->sound, 0, group, 0);
        v->bus = std::string(bus);
    }
}

usize AudioEngine::ActiveVoiceCount() const { return m_impl->ActiveCount(); }
u32 AudioEngine::MaxVoices() const { return m_impl->config.maxVoices; }

void AudioEngine::Update() {
    if (!m_impl->engineReady) return;
    // Advance the engine clock for age-based stealing (wall-clock frames are
    // fine; this is only used to break ties).
    m_impl->clock += 1.0;
    m_impl->Reap();

    // Decay the per-bus display peak toward the latest atomic peak so the mixer
    // meters fall smoothly instead of snapping.
    auto sample = [](Bus& b) {
        const f32 latest = b.peak.exchange(0.0f, std::memory_order_relaxed);
        if (latest > b.displayPeak) b.displayPeak = latest;        // instant attack
        else b.displayPeak += (latest - b.displayPeak) * 0.2f;      // smooth release
        if (b.displayPeak < 1.0e-4f) b.displayPeak = 0.0f;
    };
    if (m_impl->master) sample(*m_impl->master);
    for (auto& [name, b] : m_impl->buses) sample(*b);
}

f32 AudioEngine::BusPeak(std::string_view bus) const {
    if (bus.empty() || bus == kMasterBusName) return MasterPeak();
    auto it = m_impl->buses.find(std::string(bus));
    return it != m_impl->buses.end() ? it->second->displayPeak : 0.0f;
}
f32 AudioEngine::MasterPeak() const { return m_impl->master ? m_impl->master->displayPeak : 0.0f; }

}  // namespace Luma::Audio
