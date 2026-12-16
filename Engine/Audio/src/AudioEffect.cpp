#include "Luma/Audio/AudioEffect.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace Luma::Audio {
namespace {

// Choice label tables (referenced by the descriptors below).
const char* const kFilterTypes[] = {"Low Pass", "High Pass", "Band Pass", "Notch"};
const char* const kDistortionShapes[] = {"Soft Clip", "Hard Clip", "Tanh", "Foldback"};
const char* const kOnOff[] = {"Off", "On"};

// Builders keep the descriptor tables terse and consistent.
AudioParamDesc Flt(const char* key, const char* label, f32 lo, f32 hi, f32 def,
                   const char* unit = "", bool log = false) {
    return AudioParamDesc{key, label, AudioParamKind::Float, lo, hi, def, unit, nullptr, 0, log};
}
AudioParamDesc Choice(const char* key, const char* label, const char* const* choices, u32 n,
                      f32 def) {
    return AudioParamDesc{key,  label, AudioParamKind::Choice, 0.0f, static_cast<f32>(n - 1),
                          def,  "",    choices,                 n,    false};
}
AudioParamDesc Boolean(const char* key, const char* label, bool def) {
    return AudioParamDesc{key,  label,          AudioParamKind::Bool, 0.0f, 1.0f, def ? 1.0f : 0.0f,
                          "",   kOnOff,         2,                    false};
}

// One owned descriptor table per effect type, built once.
const std::vector<AudioParamDesc>& ParamTable(AudioEffectType type) {
    static const std::vector<AudioParamDesc> kEq = {
        Flt("hpf", "High-Pass", 20.0f, 2000.0f, 20.0f, "Hz", true),
        Flt("lowGain", "Low Gain", -18.0f, 18.0f, 0.0f, "dB"),
        Flt("lowFreq", "Low Freq", 30.0f, 500.0f, 100.0f, "Hz", true),
        Flt("midGain", "Mid Gain", -18.0f, 18.0f, 0.0f, "dB"),
        Flt("midFreq", "Mid Freq", 200.0f, 8000.0f, 1000.0f, "Hz", true),
        Flt("midQ", "Mid Q", 0.3f, 8.0f, 1.0f, ""),
        Flt("highGain", "High Gain", -18.0f, 18.0f, 0.0f, "dB"),
        Flt("highFreq", "High Freq", 2000.0f, 18000.0f, 8000.0f, "Hz", true),
    };
    static const std::vector<AudioParamDesc> kFilter = {
        Choice("type", "Type", kFilterTypes, 4, 0.0f),
        Flt("freq", "Cutoff", 20.0f, 20000.0f, 1000.0f, "Hz", true),
        Flt("q", "Resonance", 0.3f, 8.0f, 0.707f, ""),
    };
    static const std::vector<AudioParamDesc> kComp = {
        Flt("threshold", "Threshold", -60.0f, 0.0f, -18.0f, "dB"),
        Flt("ratio", "Ratio", 1.0f, 20.0f, 4.0f, ":1"),
        Flt("attack", "Attack", 0.1f, 200.0f, 10.0f, "ms", true),
        Flt("release", "Release", 5.0f, 1000.0f, 120.0f, "ms", true),
        Flt("knee", "Knee", 0.0f, 24.0f, 6.0f, "dB"),
        Flt("makeup", "Makeup", 0.0f, 24.0f, 0.0f, "dB"),
    };
    static const std::vector<AudioParamDesc> kLimiter = {
        Flt("ceiling", "Ceiling", -24.0f, 0.0f, -0.3f, "dB"),
        Flt("release", "Release", 5.0f, 500.0f, 60.0f, "ms", true),
        Flt("inputGain", "Input Gain", 0.0f, 24.0f, 0.0f, "dB"),
    };
    static const std::vector<AudioParamDesc> kGate = {
        Flt("threshold", "Threshold", -80.0f, 0.0f, -40.0f, "dB"),
        Flt("attack", "Attack", 0.1f, 100.0f, 2.0f, "ms", true),
        Flt("hold", "Hold", 0.0f, 500.0f, 50.0f, "ms", true),
        Flt("release", "Release", 5.0f, 1000.0f, 120.0f, "ms", true),
        Flt("range", "Range", -80.0f, 0.0f, -80.0f, "dB"),
    };
    static const std::vector<AudioParamDesc> kReverb = {
        Flt("roomSize", "Room Size", 0.0f, 1.0f, 0.5f, ""),
        Flt("damping", "Damping", 0.0f, 1.0f, 0.5f, ""),
        Flt("width", "Width", 0.0f, 1.0f, 1.0f, ""),
        Flt("preDelay", "Pre-Delay", 0.0f, 200.0f, 0.0f, "ms"),
    };
    static const std::vector<AudioParamDesc> kDelay = {
        Flt("time", "Time", 1.0f, 2000.0f, 300.0f, "ms", true),
        Flt("feedback", "Feedback", 0.0f, 0.95f, 0.4f, ""),
        Flt("damping", "Damping", 0.0f, 1.0f, 0.2f, ""),
        Boolean("pingpong", "Ping-Pong", false),
    };
    static const std::vector<AudioParamDesc> kChorus = {
        Flt("rate", "Rate", 0.05f, 8.0f, 0.8f, "Hz", true),
        Flt("depth", "Depth", 0.0f, 20.0f, 6.0f, "ms"),
        Flt("feedback", "Feedback", 0.0f, 0.9f, 0.0f, ""),
    };
    static const std::vector<AudioParamDesc> kDistortion = {
        Flt("drive", "Drive", 1.0f, 50.0f, 4.0f, "x", true),
        Choice("shape", "Shape", kDistortionShapes, 4, 2.0f),
        Flt("tone", "Tone", 500.0f, 18000.0f, 8000.0f, "Hz", true),
        Flt("output", "Output", -24.0f, 6.0f, 0.0f, "dB"),
    };
    static const std::vector<AudioParamDesc> kEmpty = {};

    switch (type) {
        case AudioEffectType::ParametricEq: return kEq;
        case AudioEffectType::Filter: return kFilter;
        case AudioEffectType::Compressor: return kComp;
        case AudioEffectType::Limiter: return kLimiter;
        case AudioEffectType::Gate: return kGate;
        case AudioEffectType::Reverb: return kReverb;
        case AudioEffectType::Delay: return kDelay;
        case AudioEffectType::Chorus: return kChorus;
        case AudioEffectType::Distortion: return kDistortion;
        case AudioEffectType::Count: break;
    }
    return kEmpty;
}

// Compile-time guard: every descriptor table length matches its index enum's
// Count, so the DSP's named indices can never run off the end of params[].
static_assert(EqParam::Count == 8, "EQ param count");
static_assert(FilterParam::Count == 3, "Filter param count");
static_assert(CompParam::Count == 6, "Compressor param count");
static_assert(LimiterParam::Count == 3, "Limiter param count");
static_assert(GateParam::Count == 5, "Gate param count");
static_assert(ReverbParam::Count == 4, "Reverb param count");
static_assert(DelayParam::Count == 4, "Delay param count");
static_assert(ChorusParam::Count == 3, "Chorus param count");
static_assert(DistortionParam::Count == 4, "Distortion param count");

}  // namespace

const char* AudioEffectTypeName(AudioEffectType type) noexcept {
    switch (type) {
        case AudioEffectType::ParametricEq: return "Parametric EQ";
        case AudioEffectType::Filter: return "Filter";
        case AudioEffectType::Compressor: return "Compressor";
        case AudioEffectType::Limiter: return "Limiter";
        case AudioEffectType::Gate: return "Noise Gate";
        case AudioEffectType::Reverb: return "Reverb";
        case AudioEffectType::Delay: return "Delay";
        case AudioEffectType::Chorus: return "Chorus";
        case AudioEffectType::Distortion: return "Distortion";
        case AudioEffectType::Count: break;
    }
    return "Effect";
}

const char* AudioEffectTypeKey(AudioEffectType type) noexcept {
    switch (type) {
        case AudioEffectType::ParametricEq: return "eq";
        case AudioEffectType::Filter: return "filter";
        case AudioEffectType::Compressor: return "compressor";
        case AudioEffectType::Limiter: return "limiter";
        case AudioEffectType::Gate: return "gate";
        case AudioEffectType::Reverb: return "reverb";
        case AudioEffectType::Delay: return "delay";
        case AudioEffectType::Chorus: return "chorus";
        case AudioEffectType::Distortion: return "distortion";
        case AudioEffectType::Count: break;
    }
    return "effect";
}

const char* AudioEffectTypeDescription(AudioEffectType type) noexcept {
    switch (type) {
        case AudioEffectType::ParametricEq:
            return "3-band console EQ (low shelf, mid peak, high shelf) with a high-pass filter.";
        case AudioEffectType::Filter:
            return "A single resonant multimode filter: low-pass, high-pass, band-pass or notch.";
        case AudioEffectType::Compressor:
            return "Feed-forward dynamics compressor with soft knee and makeup gain.";
        case AudioEffectType::Limiter:
            return "Brickwall peak limiter: a transparent ceiling on the bus output.";
        case AudioEffectType::Gate:
            return "Noise gate: silences the bus below a threshold with attack/hold/release.";
        case AudioEffectType::Reverb:
            return "Algorithmic room reverb (Freeverb) with size, damping, width and pre-delay.";
        case AudioEffectType::Delay:
            return "Stereo delay / echo with feedback, high-frequency damping and ping-pong.";
        case AudioEffectType::Chorus:
            return "Modulated-delay chorus for thickening and ensemble width.";
        case AudioEffectType::Distortion:
            return "Waveshaping drive / saturation with selectable curve and tone control.";
        case AudioEffectType::Count: break;
    }
    return "";
}

bool AudioEffectTypeFromKey(std::string_view key, AudioEffectType& out) noexcept {
    for (u8 i = 0; i < static_cast<u8>(AudioEffectType::Count); ++i) {
        const auto t = static_cast<AudioEffectType>(i);
        if (key == AudioEffectTypeKey(t)) {
            out = t;
            return true;
        }
    }
    return false;
}

bool AudioEffectHasWetDry(AudioEffectType type) noexcept {
    // EQ and Filter are always fully wet (partial blend comb-filters the signal);
    // every other effect benefits from a wet/dry control.
    return type != AudioEffectType::ParametricEq && type != AudioEffectType::Filter;
}

const std::vector<AudioParamDesc>& AudioEffectParams(AudioEffectType type) {
    return ParamTable(type);
}

AudioEffectDef MakeEffect(AudioEffectType type) {
    AudioEffectDef e;
    e.type = type;
    e.name = AudioEffectTypeName(type);
    e.bypass = false;
    e.mix = 1.0f;
    const auto& table = ParamTable(type);
    e.params.reserve(table.size());
    for (const AudioParamDesc& d : table) e.params.push_back(d.def);
    return e;
}

namespace {
f32 ClampParam(const AudioParamDesc& d, f32 v) {
    if (!std::isfinite(v)) v = d.def;
    v = std::clamp(v, d.min, d.max);
    if (d.kind == AudioParamKind::Choice || d.kind == AudioParamKind::Bool) {
        v = std::round(v);
        v = std::clamp(v, d.min, d.max);
    }
    return v;
}
}  // namespace

void SanitizeEffect(AudioEffectDef& effect) {
    if (static_cast<u8>(effect.type) >= static_cast<u8>(AudioEffectType::Count))
        effect.type = AudioEffectType::ParametricEq;
    const auto& table = ParamTable(effect.type);
    effect.params.resize(table.size(), 0.0f);
    for (usize i = 0; i < table.size(); ++i) {
        // A slot that was never set (e.g. a newly added parameter on an old asset)
        // comes in as 0; snap obvious zero-defaults to the descriptor default only
        // when the descriptor's range does not include 0 as a sensible value.
        effect.params[i] = ClampParam(table[i], effect.params[i]);
    }
    effect.mix = std::isfinite(effect.mix) ? std::clamp(effect.mix, 0.0f, 1.0f) : 1.0f;
    if (!AudioEffectHasWetDry(effect.type)) effect.mix = 1.0f;
    if (effect.name.empty()) effect.name = AudioEffectTypeName(effect.type);
}

bool AudioEffectParamIndex(AudioEffectType type, std::string_view key, usize& outIndex) {
    const auto& table = ParamTable(type);
    for (usize i = 0; i < table.size(); ++i) {
        if (key == table[i].key) {
            outIndex = i;
            return true;
        }
    }
    return false;
}

SerialValue SaveEffect(const AudioEffectDef& effect) {
    SerialValue root = SerialValue::MakeObject();
    root["type"] = std::string(AudioEffectTypeKey(effect.type));
    if (!effect.name.empty() && effect.name != AudioEffectTypeName(effect.type))
        root["name"] = effect.name;
    if (effect.bypass) root["bypass"] = true;
    if (AudioEffectHasWetDry(effect.type) && effect.mix != 1.0f)
        root["mix"] = static_cast<f64>(effect.mix);

    const auto& table = ParamTable(effect.type);
    SerialValue params = SerialValue::MakeObject();
    for (usize i = 0; i < table.size() && i < effect.params.size(); ++i)
        params[table[i].key] = static_cast<f64>(effect.params[i]);
    root["params"] = std::move(params);
    return root;
}

AudioEffectDef LoadEffect(const SerialValue& value) {
    AudioEffectDef e;
    if (!value.IsObject()) {
        SanitizeEffect(e);
        return e;
    }
    if (const SerialValue* t = value.Find("type"); t && t->IsString()) {
        AudioEffectType parsed;
        if (AudioEffectTypeFromKey(t->AsString(), parsed)) e.type = parsed;
    }
    // Start from the type defaults so unspecified params are sensible.
    e = [&] {
        AudioEffectDef base = MakeEffect(e.type);
        if (const SerialValue* n = value.Find("name"); n && n->IsString()) base.name = n->AsString();
        if (const SerialValue* b = value.Find("bypass")) base.bypass = b->AsBool(false);
        if (const SerialValue* m = value.Find("mix")) base.mix = static_cast<f32>(m->AsFloat(1.0));
        return base;
    }();

    if (const SerialValue* params = value.Find("params"); params && params->IsObject()) {
        const auto& table = ParamTable(e.type);
        for (usize i = 0; i < table.size(); ++i) {
            if (const SerialValue* p = params->Find(table[i].key))
                e.params[i] = static_cast<f32>(p->AsFloat(table[i].def));
        }
    }
    SanitizeEffect(e);
    return e;
}

SerialValue SaveEffectChain(const std::vector<AudioEffectDef>& chain) {
    SerialValue arr = SerialValue::MakeArray();
    for (const AudioEffectDef& e : chain) arr.PushBack(SaveEffect(e));
    return arr;
}

std::vector<AudioEffectDef> LoadEffectChain(const SerialValue& value) {
    std::vector<AudioEffectDef> chain;
    if (!value.IsArray()) return chain;
    for (const SerialValue& e : value.Elements()) chain.push_back(LoadEffect(e));
    return chain;
}

}  // namespace Luma::Audio
