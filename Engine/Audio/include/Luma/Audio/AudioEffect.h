#pragma once

#include <string>
#include <vector>

#include "Luma/Core/Types.h"
#include "Luma/Serialization/SerialValue.h"

// The mixer effects model: an ordered insert chain of DSP effects that a mixer
// bus (or the master strip) processes its summed output through, the way a DAW
// channel strip or Unreal's Submix Effect Chain works. This header is the pure,
// backend-agnostic data model shared by the mixer asset (serialized into .lmix),
// the mixer editor UI, the agent command API, and the runtime engine (which
// materializes one DSP node per effect). It has no miniaudio or audio-device
// dependency, so authoring and validation are unit-testable without hardware.
//
// An effect is one AudioEffectDef: a type, an optional user label, a bypass
// flag, a wet/dry mix (for the effects where blending is meaningful), and a flat
// array of float parameters whose meaning is given, per type, by the parameter
// descriptor table (AudioEffectParams). Parameter[i] always corresponds to
// descriptor[i]; the DSP reads them back by the same fixed index.

namespace Luma::Audio {

// Every effect the mixer can insert. Stable numeric values: serialized by key
// (not number), but the ordering here drives the editor's "Add Effect" menu.
enum class AudioEffectType : u8 {
    ParametricEq = 0,  // 3-band console EQ (low shelf / mid peak / high shelf) + HPF
    Filter,            // single multimode filter (low/high/band-pass, notch)
    Compressor,        // feed-forward dynamics compressor with soft knee + makeup
    Limiter,           // brickwall peak limiter (transparent ceiling control)
    Gate,              // noise gate with attack/hold/release and a floor range
    Reverb,            // Freeverb-style algorithmic room reverb
    Delay,             // stereo delay / echo with feedback, damping, ping-pong
    Chorus,            // modulated-delay chorus (thickening / ensemble)
    Distortion,        // waveshaping drive / saturation with tone control

    Count
};

// The kind of a parameter, which tells the editor how to present it.
enum class AudioParamKind : u8 {
    Float = 0,  // continuous slider between min and max
    Choice,     // one of `choices` (value stored as the integer index, as f32)
    Bool,       // on/off (stored as 0 or 1)
};

// One tunable parameter of an effect type. The table for a type is fixed and
// ordered; `AudioEffectDef::params[i]` holds the value for descriptor `i`.
struct AudioParamDesc {
    const char* key = "";              // stable serialization key (never changes)
    const char* label = "";            // editor label
    AudioParamKind kind = AudioParamKind::Float;
    f32 min = 0.0f;
    f32 max = 1.0f;
    f32 def = 0.0f;
    const char* unit = "";             // "dB", "Hz", "ms", "%", "x" or ""
    const char* const* choices = nullptr;  // for Choice: labels, length `choiceCount`
    u32 choiceCount = 0;
    bool logScale = false;             // slider should map logarithmically (frequencies)
};

// One effect instance in a chain.
struct AudioEffectDef {
    AudioEffectType type = AudioEffectType::ParametricEq;
    std::string name;             // user label; empty -> the type's display name
    bool bypass = false;          // passes audio through unprocessed when true
    f32 mix = 1.0f;               // wet/dry blend 0..1 (1 = fully processed)
    std::vector<f32> params;      // one value per descriptor, same order

    // The value of parameter `index`, or 0 if out of range.
    f32 Param(usize index) const {
        return index < params.size() ? params[index] : 0.0f;
    }
};

// ---- Parameter indices -------------------------------------------------------
//
// Named indices into AudioEffectDef::params, one sub-namespace per effect type.
// The descriptor table in AudioEffect.cpp and the DSP in Dsp/EffectDsp.cpp both
// index with these, so a parameter's position is defined in exactly one place.
// `Count` closes each list and must equal the type's descriptor-table length (a
// static_assert in AudioEffect.cpp enforces it).

namespace EqParam {
enum { HpfHz, LowGainDb, LowFreqHz, MidGainDb, MidFreqHz, MidQ, HighGainDb, HighFreqHz, Count };
}
namespace FilterParam {
enum { Type, FreqHz, Q, Count };       // Type: 0 LowPass, 1 HighPass, 2 BandPass, 3 Notch
}
namespace CompParam {
enum { ThresholdDb, Ratio, AttackMs, ReleaseMs, KneeDb, MakeupDb, Count };
}
namespace LimiterParam {
enum { CeilingDb, ReleaseMs, InputGainDb, Count };
}
namespace GateParam {
enum { ThresholdDb, AttackMs, HoldMs, ReleaseMs, RangeDb, Count };
}
namespace ReverbParam {
enum { RoomSize, Damping, Width, PreDelayMs, Count };
}
namespace DelayParam {
enum { TimeMs, Feedback, Damping, PingPong, Count };  // PingPong: Bool
}
namespace ChorusParam {
enum { RateHz, DepthMs, Feedback, Count };
}
namespace DistortionParam {
enum { Drive, Shape, ToneHz, OutputDb, Count };  // Shape: 0 Soft, 1 Hard, 2 Tanh, 3 Foldback
}

// ---- Type metadata -----------------------------------------------------------

// The display name of an effect type ("Parametric EQ", "Compressor", ...).
const char* AudioEffectTypeName(AudioEffectType type) noexcept;
// The stable serialization key of a type ("eq", "compressor", ...).
const char* AudioEffectTypeKey(AudioEffectType type) noexcept;
// A one-line description for tooltips.
const char* AudioEffectTypeDescription(AudioEffectType type) noexcept;
// Resolves a serialization key back to a type; returns false on an unknown key.
bool AudioEffectTypeFromKey(std::string_view key, AudioEffectType& out) noexcept;
// Whether the wet/dry Mix control is meaningful for this type (hidden for EQ and
// Filter, where partial blending is unusual and phase-smears the signal).
bool AudioEffectHasWetDry(AudioEffectType type) noexcept;

// The ordered parameter descriptors for a type (its length is the param count).
const std::vector<AudioParamDesc>& AudioEffectParams(AudioEffectType type);

// A fresh effect of `type`: default name, not bypassed, mix 1, params at their
// descriptor defaults.
AudioEffectDef MakeEffect(AudioEffectType type);

// Clamps a def in place: resizes params to the descriptor count (filling new
// slots with defaults, dropping extras), clamps each to its range (and snaps
// Choice/Bool to valid integers), and clamps mix to 0..1.
void SanitizeEffect(AudioEffectDef& effect);

// Looks up a parameter index by its stable key; returns false if the type has no
// such parameter.
bool AudioEffectParamIndex(AudioEffectType type, std::string_view key, usize& outIndex);

// ---- Serialization -----------------------------------------------------------

// A single effect to/from a SerialValue object. Params are written as a nested
// object keyed by each descriptor's `key` so the format is self-describing and
// forward/backward tolerant (unknown keys ignored, missing keys defaulted).
SerialValue SaveEffect(const AudioEffectDef& effect);
AudioEffectDef LoadEffect(const SerialValue& value);

// A whole chain (array of effects).
SerialValue SaveEffectChain(const std::vector<AudioEffectDef>& chain);
std::vector<AudioEffectDef> LoadEffectChain(const SerialValue& value);

}  // namespace Luma::Audio
