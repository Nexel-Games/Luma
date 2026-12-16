#pragma once

#include <memory>
#include <vector>

#include "Luma/Audio/AudioEffect.h"
#include "Luma/Core/Types.h"

// The runtime DSP side of the mixer effects: one processor per AudioEffectDef,
// turning the pure parameter data into real sample processing. Processors are
// plain classes over interleaved float buffers with no miniaudio / device
// dependency, so every effect is unit-testable headless (feed a signal, measure
// the output). The runtime engine wraps each processor in a miniaudio node; the
// tests and the wrapper share this exact code.
//
// Contract:
//   Prepare(sampleRate, channels)  — (re)allocate for a format; clears state.
//   SetParams(def)                 — adopt the effect's current parameters (and
//                                    bypass/mix); cheap, callable every block for
//                                    live editing. `def` must be sanitized.
//   Process(io, frames, channels)  — process `frames` interleaved frames fully
//                                    wet, in place. Wet/dry blend and bypass are
//                                    applied by ProcessBlock (below), not here.
//   Reset()                        — clear filter/delay memory (discontinuity).

namespace Luma::Audio::Dsp {

class IEffectProcessor {
public:
    virtual ~IEffectProcessor() = default;

    virtual void Prepare(u32 sampleRate, u32 channels) = 0;
    virtual void SetParams(const AudioEffectDef& def) = 0;
    virtual void Reset() = 0;

    // Process `frames` interleaved frames in place, fully wet (no dry blend).
    virtual void Process(f32* io, u32 frames, u32 channels) = 0;

    // The tail length in frames the effect keeps ringing after input stops (so
    // the engine can keep a reverb/delay node alive). 0 for memoryless effects.
    virtual u32 TailFrames() const { return 0; }

    // Process a block honoring bypass and wet/dry mix: bypass passes the input
    // through untouched; otherwise the wet result is blended with the dry input
    // by `def.mix`. Shared by the runtime node and the tests so both agree.
    void ProcessBlock(const AudioEffectDef& def, f32* io, u32 frames, u32 channels);

protected:
    // Scratch dry copy for the wet/dry blend, grown on demand by ProcessBlock.
    std::vector<f32> m_dry;
};

// Build the processor for a type (never null; an unknown type yields a
// pass-through). Prepare() and SetParams() must be called before Process().
std::unique_ptr<IEffectProcessor> MakeEffectProcessor(AudioEffectType type);

}  // namespace Luma::Audio::Dsp
