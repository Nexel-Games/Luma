#pragma once

#include <algorithm>
#include <cmath>
#include <string>

#include "Luma/Core/Types.h"

// Shared, backend-agnostic audio value types: decibel/linear gain conversions,
// the attenuation (distance roll-off) model, and the spatialization mode. These
// are used by the runtime audio engine, the mixer asset, and (mapped from the
// authoring enums) the scene components. Nothing here includes miniaudio, so the
// header is safe to include anywhere.

namespace Luma::Audio {

// Fader floor: a gain at or below this many decibels is treated as silence. A
// real console fader bottoms out somewhere finite; -80 dB is inaudible.
inline constexpr f32 kSilenceDb = -80.0f;
// Conventional mixer fader range. Buses and the master clamp to this.
inline constexpr f32 kMinFaderDb = -60.0f;
inline constexpr f32 kMaxFaderDb = 12.0f;

// Linear amplitude gain (0 = silent, 1 = unity) from a decibel value.
inline f32 DbToLinear(f32 db) noexcept {
    if (db <= kSilenceDb) return 0.0f;
    return std::pow(10.0f, db * (1.0f / 20.0f));
}

// Decibel value from a linear amplitude gain. Zero/negative maps to the floor.
inline f32 LinearToDb(f32 linear) noexcept {
    if (linear <= 0.0f) return kSilenceDb;
    const f32 db = 20.0f * std::log10(linear);
    return db < kSilenceDb ? kSilenceDb : db;
}

inline f32 ClampFaderDb(f32 db) noexcept {
    if (!std::isfinite(db)) return 0.0f;
    return std::clamp(db, kSilenceDb, kMaxFaderDb);
}

// Distance attenuation (roll-off) curve applied to a 3D source. Mirrors the
// models a runtime mixer offers; the engine maps these to its backend.
enum class AttenuationModel : u8 {
    None = 0,     // no distance attenuation (full volume everywhere)
    Inverse,      // physically based 1/d roll-off (default, like Unreal's Natural)
    Linear,       // straight fade from min to max distance
    Exponential,  // steep fade; rolloffFactor shapes the curve
};

const char* AttenuationModelName(AttenuationModel m) noexcept;

// How a source is placed in the mix.
enum class SpatializationMode : u8 {
    Is2D = 0,  // non-positional; plays at a fixed stereo pan (UI, music)
    Is3D,      // positioned in the world, attenuated and panned by the listener
};

// Clamp an attenuation configuration to sane values. Returned by value so a
// caller can sanitize a loaded/hand-edited configuration.
struct Attenuation {
    AttenuationModel model = AttenuationModel::Inverse;
    f32 minDistance = 1.0f;       // full volume within this radius (metres)
    f32 maxDistance = 100.0f;     // silence (or clamped gain) beyond this
    f32 rolloffFactor = 1.0f;     // curve strength for Inverse/Exponential
    f32 minGain = 0.0f;           // never attenuate below this linear gain
    f32 maxGain = 1.0f;           // never boost above this linear gain

    void Sanitize() noexcept {
        if (!std::isfinite(minDistance) || minDistance < 0.0f) minDistance = 0.0f;
        if (!std::isfinite(maxDistance) || maxDistance < minDistance + 0.001f)
            maxDistance = minDistance + 0.001f;
        if (!std::isfinite(rolloffFactor) || rolloffFactor < 0.0f) rolloffFactor = 0.0f;
        minGain = std::isfinite(minGain) ? std::clamp(minGain, 0.0f, 1.0f) : 0.0f;
        maxGain = std::isfinite(maxGain) ? std::clamp(maxGain, 0.0f, 1.0f) : 1.0f;
        if (maxGain < minGain) std::swap(minGain, maxGain);
    }
};

}  // namespace Luma::Audio
