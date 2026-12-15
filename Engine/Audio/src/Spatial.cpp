#include "Luma/Audio/Spatial.h"

#include <algorithm>
#include <cmath>

namespace Luma::Audio {

f32 AttenuationGain(const Attenuation& in, f32 distance) noexcept {
    Attenuation a = in;
    a.Sanitize();

    if (a.model == AttenuationModel::None) {
        return std::clamp(1.0f, a.minGain, a.maxGain);
    }

    const f32 minD = a.minDistance;
    const f32 maxD = a.maxDistance;
    if (minD >= maxD) return std::clamp(1.0f, a.minGain, a.maxGain);

    const f32 d = std::clamp(distance, minD, maxD);
    f32 gain = 1.0f;
    switch (a.model) {
        case AttenuationModel::Inverse:
            gain = minD / (minD + a.rolloffFactor * (d - minD));
            break;
        case AttenuationModel::Linear:
            gain = 1.0f - a.rolloffFactor * (d - minD) / (maxD - minD);
            break;
        case AttenuationModel::Exponential:
            gain = minD > 0.0f ? std::pow(d / minD, -a.rolloffFactor) : 1.0f;
            break;
        case AttenuationModel::None:
            gain = 1.0f;
            break;
    }
    if (!std::isfinite(gain)) gain = 0.0f;
    return std::clamp(gain, a.minGain, a.maxGain);
}

}  // namespace Luma::Audio
