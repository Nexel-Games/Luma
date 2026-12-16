#include "Luma/Audio/Dsp/EffectDsp.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include "Luma/Audio/AudioEffect.h"
#include "Luma/Audio/AudioTypes.h"
#include "Luma/Audio/Dsp/Biquad.h"

namespace Luma::Audio::Dsp {
namespace {

constexpr f64 kPi = 3.14159265358979323846;
constexpr f32 kTiny = 1.0e-9f;

// One-pole smoothing coefficient for a time constant `ms` at sample rate `sr`.
// coef is applied as: state = coef*state + (1-coef)*target.
inline f32 SmoothingCoef(f32 ms, f32 sr) {
    if (ms <= 0.0f) return 0.0f;
    const f32 t = ms * 0.001f * sr;
    if (t < 1.0e-6f) return 0.0f;
    return std::exp(-1.0f / t);
}

inline f32 DbToLin(f32 db) { return std::pow(10.0f, db * 0.05f); }
inline f32 LinToDb(f32 lin) { return 20.0f * std::log10(std::max(lin, 1.0e-6f)); }

}  // namespace

// --- Bypass / wet-dry shared path -------------------------------------------

void IEffectProcessor::ProcessBlock(const AudioEffectDef& def, f32* io, u32 frames, u32 channels) {
    if (def.bypass || frames == 0 || channels == 0 || io == nullptr) return;
    const u32 n = frames * channels;
    const f32 mix = std::clamp(def.mix, 0.0f, 1.0f);
    if (mix >= 0.9999f) {
        Process(io, frames, channels);
        return;
    }
    if (mix <= 0.0001f) return;  // fully dry: nothing to do
    if (m_dry.size() < n) m_dry.resize(n);
    std::copy(io, io + n, m_dry.begin());
    Process(io, frames, channels);
    const f32 dryGain = 1.0f - mix;
    for (u32 i = 0; i < n; ++i) io[i] = m_dry[i] * dryGain + io[i] * mix;
}

namespace {

// ============================ Parametric EQ =================================
class EqProcessor final : public IEffectProcessor {
public:
    void Prepare(u32 sr, u32 ch) override {
        m_sr = sr ? sr : 48000;
        m_ch = ch ? ch : 2;
        m_hpf.assign(m_ch, {});
        m_low.assign(m_ch, {});
        m_mid.assign(m_ch, {});
        m_high.assign(m_ch, {});
        Reset();
    }
    void SetParams(const AudioEffectDef& d) override {
        const f64 sr = m_sr;
        const f64 hpf = d.Param(EqParam::HpfHz);
        const f64 lg = d.Param(EqParam::LowGainDb), lf = d.Param(EqParam::LowFreqHz);
        const f64 mg = d.Param(EqParam::MidGainDb), mf = d.Param(EqParam::MidFreqHz),
                  mq = d.Param(EqParam::MidQ);
        const f64 hg = d.Param(EqParam::HighGainDb), hf = d.Param(EqParam::HighFreqHz);
        m_hpfActive = hpf > 20.5;
        for (u32 c = 0; c < m_ch; ++c) {
            if (m_hpfActive) m_hpf[c].SetHighPass(sr, hpf, 0.707);
            m_low[c].SetLowShelf(sr, lf, lg);
            m_mid[c].SetPeaking(sr, mf, mq, mg);
            m_high[c].SetHighShelf(sr, hf, hg);
        }
    }
    void Reset() override {
        for (u32 c = 0; c < m_ch; ++c) {
            m_hpf[c].Reset(); m_low[c].Reset(); m_mid[c].Reset(); m_high[c].Reset();
        }
    }
    void Process(f32* io, u32 frames, u32 channels) override {
        const u32 ch = std::min(channels, m_ch);
        for (u32 f = 0; f < frames; ++f) {
            f32* frame = io + static_cast<usize>(f) * channels;
            for (u32 c = 0; c < ch; ++c) {
                f32 s = frame[c];
                if (m_hpfActive) s = m_hpf[c].Process(s);
                s = m_low[c].Process(s);
                s = m_mid[c].Process(s);
                s = m_high[c].Process(s);
                frame[c] = s;
            }
        }
    }

private:
    u32 m_sr = 48000, m_ch = 2;
    bool m_hpfActive = false;
    std::vector<Biquad> m_hpf, m_low, m_mid, m_high;
};

// ============================ Multimode Filter =============================
class FilterProcessor final : public IEffectProcessor {
public:
    void Prepare(u32 sr, u32 ch) override {
        m_sr = sr ? sr : 48000;
        m_ch = ch ? ch : 2;
        m_bq.assign(m_ch, {});
        Reset();
    }
    void SetParams(const AudioEffectDef& d) override {
        const int type = static_cast<int>(std::lround(d.Param(FilterParam::Type)));
        const f64 f = d.Param(FilterParam::FreqHz), q = d.Param(FilterParam::Q);
        for (u32 c = 0; c < m_ch; ++c) {
            switch (type) {
                case 1: m_bq[c].SetHighPass(m_sr, f, q); break;
                case 2: m_bq[c].SetBandPass(m_sr, f, q); break;
                case 3: m_bq[c].SetNotch(m_sr, f, q); break;
                default: m_bq[c].SetLowPass(m_sr, f, q); break;
            }
        }
    }
    void Reset() override { for (auto& b : m_bq) b.Reset(); }
    void Process(f32* io, u32 frames, u32 channels) override {
        const u32 ch = std::min(channels, m_ch);
        for (u32 f = 0; f < frames; ++f) {
            f32* frame = io + static_cast<usize>(f) * channels;
            for (u32 c = 0; c < ch; ++c) frame[c] = m_bq[c].Process(frame[c]);
        }
    }

private:
    u32 m_sr = 48000, m_ch = 2;
    std::vector<Biquad> m_bq;
};

// ============================ Compressor ===================================
class CompressorProcessor final : public IEffectProcessor {
public:
    void Prepare(u32 sr, u32 ch) override {
        m_sr = sr ? sr : 48000;
        m_ch = ch ? ch : 2;
        Reset();
    }
    void SetParams(const AudioEffectDef& d) override {
        m_threshold = d.Param(CompParam::ThresholdDb);
        m_ratio = std::max(1.0f, d.Param(CompParam::Ratio));
        m_knee = std::max(0.0f, d.Param(CompParam::KneeDb));
        m_makeup = d.Param(CompParam::MakeupDb);
        m_attack = SmoothingCoef(d.Param(CompParam::AttackMs), static_cast<f32>(m_sr));
        m_release = SmoothingCoef(d.Param(CompParam::ReleaseMs), static_cast<f32>(m_sr));
    }
    void Reset() override { m_envDb = 0.0f; }
    void Process(f32* io, u32 frames, u32 channels) override {
        const f32 slope = (1.0f / m_ratio) - 1.0f;  // <= 0
        const f32 makeupLin = DbToLin(m_makeup);
        for (u32 f = 0; f < frames; ++f) {
            f32* frame = io + static_cast<usize>(f) * channels;
            f32 peak = 0.0f;
            for (u32 c = 0; c < channels; ++c) peak = std::max(peak, std::fabs(frame[c]));
            const f32 levelDb = LinToDb(peak + kTiny);
            const f32 over = levelDb - m_threshold;
            f32 grDb;  // target gain reduction (<= 0)
            if (m_knee > 0.0f && over > -m_knee * 0.5f && over < m_knee * 0.5f) {
                const f32 x = over + m_knee * 0.5f;        // 0..knee
                grDb = slope * (x * x) / (2.0f * m_knee);
            } else if (over <= -m_knee * 0.5f) {
                grDb = 0.0f;
            } else {
                grDb = slope * over;
            }
            // Attack when more reduction is needed (grDb below current), else release.
            const f32 coef = grDb < m_envDb ? m_attack : m_release;
            m_envDb = coef * m_envDb + (1.0f - coef) * grDb;
            const f32 gain = DbToLin(m_envDb) * makeupLin;
            for (u32 c = 0; c < channels; ++c) frame[c] *= gain;
        }
    }

private:
    u32 m_sr = 48000, m_ch = 2;
    f32 m_threshold = -18.0f, m_ratio = 4.0f, m_knee = 6.0f, m_makeup = 0.0f;
    f32 m_attack = 0.0f, m_release = 0.0f, m_envDb = 0.0f;
};

// ============================ Limiter ======================================
class LimiterProcessor final : public IEffectProcessor {
public:
    void Prepare(u32 sr, u32 ch) override {
        m_sr = sr ? sr : 48000;
        m_ch = ch ? ch : 2;
        m_attack = SmoothingCoef(1.0f, static_cast<f32>(m_sr));  // fast, ~1 ms
        Reset();
    }
    void SetParams(const AudioEffectDef& d) override {
        m_ceiling = d.Param(LimiterParam::CeilingDb);
        m_release = SmoothingCoef(d.Param(LimiterParam::ReleaseMs), static_cast<f32>(m_sr));
        m_inputGain = DbToLin(d.Param(LimiterParam::InputGainDb));
    }
    void Reset() override { m_envDb = 0.0f; }
    void Process(f32* io, u32 frames, u32 channels) override {
        for (u32 f = 0; f < frames; ++f) {
            f32* frame = io + static_cast<usize>(f) * channels;
            f32 peak = 0.0f;
            for (u32 c = 0; c < channels; ++c) {
                frame[c] *= m_inputGain;
                peak = std::max(peak, std::fabs(frame[c]));
            }
            const f32 levelDb = LinToDb(peak + kTiny);
            const f32 grDb = std::min(0.0f, m_ceiling - levelDb);  // brickwall target
            const f32 coef = grDb < m_envDb ? m_attack : m_release;
            m_envDb = coef * m_envDb + (1.0f - coef) * grDb;
            const f32 gain = DbToLin(m_envDb);
            for (u32 c = 0; c < channels; ++c) frame[c] *= gain;
        }
    }

private:
    u32 m_sr = 48000, m_ch = 2;
    f32 m_ceiling = -0.3f, m_release = 0.0f, m_attack = 0.0f, m_inputGain = 1.0f, m_envDb = 0.0f;
};

// ============================ Noise Gate ===================================
class GateProcessor final : public IEffectProcessor {
public:
    void Prepare(u32 sr, u32 ch) override {
        m_sr = sr ? sr : 48000;
        m_ch = ch ? ch : 2;
        Reset();
    }
    void SetParams(const AudioEffectDef& d) override {
        m_threshold = d.Param(GateParam::ThresholdDb);
        m_attack = SmoothingCoef(d.Param(GateParam::AttackMs), static_cast<f32>(m_sr));
        m_release = SmoothingCoef(d.Param(GateParam::ReleaseMs), static_cast<f32>(m_sr));
        m_holdSamples = static_cast<i32>(d.Param(GateParam::HoldMs) * 0.001f * m_sr);
        m_rangeLin = DbToLin(d.Param(GateParam::RangeDb));
    }
    void Reset() override { m_gain = 1.0f; m_hold = 0; }
    void Process(f32* io, u32 frames, u32 channels) override {
        for (u32 f = 0; f < frames; ++f) {
            f32* frame = io + static_cast<usize>(f) * channels;
            f32 peak = 0.0f;
            for (u32 c = 0; c < channels; ++c) peak = std::max(peak, std::fabs(frame[c]));
            const f32 levelDb = LinToDb(peak + kTiny);
            bool open;
            if (levelDb > m_threshold) {
                m_hold = m_holdSamples;
                open = true;
            } else if (m_hold > 0) {
                --m_hold;
                open = true;
            } else {
                open = false;
            }
            const f32 target = open ? 1.0f : m_rangeLin;
            const f32 coef = target > m_gain ? m_attack : m_release;
            m_gain = coef * m_gain + (1.0f - coef) * target;
            for (u32 c = 0; c < channels; ++c) frame[c] *= m_gain;
        }
    }

private:
    u32 m_sr = 48000, m_ch = 2;
    f32 m_threshold = -40.0f, m_attack = 0.0f, m_release = 0.0f, m_rangeLin = 0.0f, m_gain = 1.0f;
    i32 m_holdSamples = 0, m_hold = 0;
};

// ============================ Reverb (Freeverb) ============================
// A faithful Freeverb: 8 lowpass-feedback comb filters and 4 allpass filters
// per channel, with a stereo spread and a width control. Classic tunings scaled
// to the running sample rate, plus a pre-delay line.
class CombFilter {
public:
    void Init(usize size) { m_buf.assign(std::max<usize>(1, size), 0.0f); m_pos = 0; m_store = 0.0f; }
    void SetDamp(f32 d) { m_damp1 = d; m_damp2 = 1.0f - d; }
    void SetFeedback(f32 f) { m_feedback = f; }
    void Reset() { std::fill(m_buf.begin(), m_buf.end(), 0.0f); m_store = 0.0f; }
    inline f32 Process(f32 in) {
        f32 out = m_buf[m_pos];
        m_store = out * m_damp2 + m_store * m_damp1;
        m_buf[m_pos] = in + m_store * m_feedback;
        if (++m_pos >= m_buf.size()) m_pos = 0;
        return out;
    }

private:
    std::vector<f32> m_buf;
    usize m_pos = 0;
    f32 m_feedback = 0.5f, m_damp1 = 0.5f, m_damp2 = 0.5f, m_store = 0.0f;
};

class AllpassFilter {
public:
    void Init(usize size) { m_buf.assign(std::max<usize>(1, size), 0.0f); m_pos = 0; }
    void Reset() { std::fill(m_buf.begin(), m_buf.end(), 0.0f); }
    inline f32 Process(f32 in) {
        const f32 bufout = m_buf[m_pos];
        const f32 out = -in + bufout;
        m_buf[m_pos] = in + bufout * m_feedback;
        if (++m_pos >= m_buf.size()) m_pos = 0;
        return out;
    }

private:
    std::vector<f32> m_buf;
    usize m_pos = 0;
    f32 m_feedback = 0.5f;
};

class ReverbProcessor final : public IEffectProcessor {
    static constexpr int kCombs = 8;
    static constexpr int kAllpasses = 4;
    static constexpr f32 kFixedGain = 0.015f;
    static constexpr f32 kScaleRoom = 0.28f;
    static constexpr f32 kOffsetRoom = 0.7f;

public:
    void Prepare(u32 sr, u32 ch) override {
        m_sr = sr ? sr : 48000;
        m_ch = ch ? ch : 2;
        const f64 scale = static_cast<f64>(m_sr) / 44100.0;
        static const int combTuning[kCombs] = {1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617};
        static const int apTuning[kAllpasses] = {556, 441, 341, 225};
        const int spread = static_cast<int>(std::lround(23 * scale));
        for (int i = 0; i < kCombs; ++i) {
            const usize s = static_cast<usize>(std::lround(combTuning[i] * scale));
            m_combL[i].Init(s);
            m_combR[i].Init(s + spread);
        }
        for (int i = 0; i < kAllpasses; ++i) {
            const usize s = static_cast<usize>(std::lround(apTuning[i] * scale));
            m_apL[i].Init(s);
            m_apR[i].Init(s + spread);
        }
        m_preDelay.assign(static_cast<usize>(0.2 * m_sr) + 2, 0.0f);  // up to 200 ms
        Reset();
    }
    void SetParams(const AudioEffectDef& d) override {
        const f32 room = d.Param(ReverbParam::RoomSize) * kScaleRoom + kOffsetRoom;
        const f32 damp = d.Param(ReverbParam::Damping) * 0.4f;
        m_width = d.Param(ReverbParam::Width);
        m_preDelaySamples = static_cast<usize>(d.Param(ReverbParam::PreDelayMs) * 0.001f * m_sr);
        if (m_preDelaySamples >= m_preDelay.size()) m_preDelaySamples = m_preDelay.size() - 1;
        for (int i = 0; i < kCombs; ++i) {
            m_combL[i].SetFeedback(room); m_combL[i].SetDamp(damp);
            m_combR[i].SetFeedback(room); m_combR[i].SetDamp(damp);
        }
    }
    void Reset() override {
        for (int i = 0; i < kCombs; ++i) { m_combL[i].Reset(); m_combR[i].Reset(); }
        for (int i = 0; i < kAllpasses; ++i) { m_apL[i].Reset(); m_apR[i].Reset(); }
        std::fill(m_preDelay.begin(), m_preDelay.end(), 0.0f);
        m_prePos = 0;
    }
    u32 TailFrames() const override { return m_sr * 3; }
    void Process(f32* io, u32 frames, u32 channels) override {
        const f32 wet1 = m_width * 0.5f + 0.5f;
        const f32 wet2 = (1.0f - m_width) * 0.5f;
        for (u32 f = 0; f < frames; ++f) {
            f32* frame = io + static_cast<usize>(f) * channels;
            const f32 inL = frame[0];
            const f32 inR = channels > 1 ? frame[1] : frame[0];
            // Pre-delay on the mono reverb input.
            f32 mono = (inL + inR) * kFixedGain;
            if (!m_preDelay.empty() && m_preDelaySamples > 0) {
                const usize readPos =
                    (m_prePos + m_preDelay.size() - m_preDelaySamples) % m_preDelay.size();
                const f32 delayed = m_preDelay[readPos];
                m_preDelay[m_prePos] = mono;
                if (++m_prePos >= m_preDelay.size()) m_prePos = 0;
                mono = delayed;
            }
            f32 outL = 0.0f, outR = 0.0f;
            for (int i = 0; i < kCombs; ++i) { outL += m_combL[i].Process(mono); outR += m_combR[i].Process(mono); }
            for (int i = 0; i < kAllpasses; ++i) { outL = m_apL[i].Process(outL); outR = m_apR[i].Process(outR); }
            frame[0] = outL * wet1 + outR * wet2;
            if (channels > 1) frame[1] = outR * wet1 + outL * wet2;
            for (u32 c = 2; c < channels; ++c) frame[c] = outL * wet1 + outR * wet2;
        }
    }

private:
    u32 m_sr = 48000, m_ch = 2;
    CombFilter m_combL[kCombs], m_combR[kCombs];
    AllpassFilter m_apL[kAllpasses], m_apR[kAllpasses];
    std::vector<f32> m_preDelay;
    usize m_prePos = 0, m_preDelaySamples = 0;
    f32 m_width = 1.0f;
};

// ============================ Delay / Echo =================================
class DelayProcessor final : public IEffectProcessor {
public:
    void Prepare(u32 sr, u32 ch) override {
        m_sr = sr ? sr : 48000;
        m_ch = ch ? ch : 2;
        m_maxSamples = static_cast<usize>(2.0 * m_sr) + 4;  // up to 2000 ms
        m_lines.assign(m_ch, std::vector<f32>(m_maxSamples, 0.0f));
        m_lp.assign(m_ch, 0.0f);
        m_pos = 0;
        Reset();
    }
    void SetParams(const AudioEffectDef& d) override {
        const f32 timeMs = d.Param(DelayParam::TimeMs);
        m_delaySamples = std::min<usize>(m_maxSamples - 1,
                                         static_cast<usize>(timeMs * 0.001f * m_sr));
        if (m_delaySamples < 1) m_delaySamples = 1;
        m_feedback = std::clamp(d.Param(DelayParam::Feedback), 0.0f, 0.95f);
        m_damping = std::clamp(d.Param(DelayParam::Damping), 0.0f, 1.0f);
        m_pingpong = d.Param(DelayParam::PingPong) > 0.5f;
    }
    void Reset() override {
        for (auto& l : m_lines) std::fill(l.begin(), l.end(), 0.0f);
        std::fill(m_lp.begin(), m_lp.end(), 0.0f);
    }
    u32 TailFrames() const override {
        const f32 fb = std::max(0.05f, m_feedback);
        const f32 repeats = std::log(0.001f) / std::log(fb);  // to -60 dB
        return static_cast<u32>(m_delaySamples * std::max(1.0f, repeats));
    }
    void Process(f32* io, u32 frames, u32 channels) override {
        const u32 ch = std::min(channels, m_ch);
        for (u32 f = 0; f < frames; ++f) {
            f32* frame = io + static_cast<usize>(f) * channels;
            const usize readPos = (m_pos + m_maxSamples - m_delaySamples) % m_maxSamples;
            // Read each line's delayed sample first.
            std::array<f32, 8> delayed{};
            for (u32 c = 0; c < ch && c < 8; ++c) delayed[c] = m_lines[c][readPos];
            for (u32 c = 0; c < ch; ++c) {
                const f32 in = frame[c];
                // High-frequency damping in the feedback path (one-pole LP).
                f32& lp = m_lp[c];
                const f32 fbSrc = m_pingpong ? delayed[(c + 1) % ch] : delayed[c];
                lp = fbSrc * (1.0f - m_damping) + lp * m_damping;
                m_lines[c][m_pos] = in + lp * m_feedback;
                frame[c] = delayed[c];  // fully wet; dry blended by ProcessBlock
            }
            if (++m_pos >= m_maxSamples) m_pos = 0;
        }
    }

private:
    u32 m_sr = 48000, m_ch = 2;
    usize m_maxSamples = 0, m_delaySamples = 1, m_pos = 0;
    f32 m_feedback = 0.4f, m_damping = 0.2f;
    bool m_pingpong = false;
    std::vector<std::vector<f32>> m_lines;
    std::vector<f32> m_lp;
};

// ============================ Chorus =======================================
class ChorusProcessor final : public IEffectProcessor {
public:
    void Prepare(u32 sr, u32 ch) override {
        m_sr = sr ? sr : 48000;
        m_ch = ch ? ch : 2;
        m_maxSamples = static_cast<usize>(0.05 * m_sr) + 4;  // up to 50 ms modulated
        m_lines.assign(m_ch, std::vector<f32>(m_maxSamples, 0.0f));
        m_phase.assign(m_ch, 0.0f);
        for (u32 c = 0; c < m_ch; ++c)
            m_phase[c] = static_cast<f32>(c) / static_cast<f32>(std::max<u32>(1, m_ch)) * 6.2831853f;
        m_pos = 0;
        Reset();
    }
    void SetParams(const AudioEffectDef& d) override {
        m_rate = d.Param(ChorusParam::RateHz);
        m_depthSamples = d.Param(ChorusParam::DepthMs) * 0.001f * m_sr;
        m_feedback = std::clamp(d.Param(ChorusParam::Feedback), 0.0f, 0.9f);
        m_phaseInc = 2.0f * static_cast<f32>(kPi) * m_rate / static_cast<f32>(m_sr);
        m_baseSamples = 0.001f * m_sr;  // ~1 ms base delay
    }
    void Reset() override { for (auto& l : m_lines) std::fill(l.begin(), l.end(), 0.0f); }
    void Process(f32* io, u32 frames, u32 channels) override {
        const u32 ch = std::min(channels, m_ch);
        for (u32 f = 0; f < frames; ++f) {
            f32* frame = io + static_cast<usize>(f) * channels;
            for (u32 c = 0; c < ch; ++c) {
                const f32 lfo = 0.5f * (1.0f + std::sin(m_phase[c]));
                m_phase[c] += m_phaseInc;
                if (m_phase[c] > 6.2831853f) m_phase[c] -= 6.2831853f;
                const f32 delay = m_baseSamples + lfo * m_depthSamples;
                // Fractional read with linear interpolation.
                const f32 readPosF = static_cast<f32>(m_pos + m_maxSamples) - delay;
                const usize i0 = static_cast<usize>(readPosF) % m_maxSamples;
                const usize i1 = (i0 + 1) % m_maxSamples;
                const f32 frac = readPosF - std::floor(readPosF);
                const f32 wet = m_lines[c][i0] * (1.0f - frac) + m_lines[c][i1] * frac;
                m_lines[c][m_pos] = frame[c] + wet * m_feedback;
                frame[c] = wet;  // fully wet; blended by ProcessBlock
            }
            if (++m_pos >= m_maxSamples) m_pos = 0;
        }
    }

private:
    u32 m_sr = 48000, m_ch = 2;
    usize m_maxSamples = 0, m_pos = 0;
    f32 m_rate = 0.8f, m_depthSamples = 0.0f, m_baseSamples = 48.0f, m_feedback = 0.0f,
        m_phaseInc = 0.0f;
    std::vector<std::vector<f32>> m_lines;
    std::vector<f32> m_phase;
};

// ============================ Distortion ===================================
class DistortionProcessor final : public IEffectProcessor {
public:
    void Prepare(u32 sr, u32 ch) override {
        m_sr = sr ? sr : 48000;
        m_ch = ch ? ch : 2;
        m_tone.assign(m_ch, {});
        Reset();
    }
    void SetParams(const AudioEffectDef& d) override {
        m_drive = std::max(1.0f, d.Param(DistortionParam::Drive));
        m_shape = static_cast<int>(std::lround(d.Param(DistortionParam::Shape)));
        m_output = DbToLin(d.Param(DistortionParam::OutputDb));
        const f64 tone = d.Param(DistortionParam::ToneHz);
        for (u32 c = 0; c < m_ch; ++c) m_tone[c].SetLowPass(m_sr, tone, 0.707);
    }
    void Reset() override { for (auto& b : m_tone) b.Reset(); }
    void Process(f32* io, u32 frames, u32 channels) override {
        const u32 ch = std::min(channels, m_ch);
        for (u32 f = 0; f < frames; ++f) {
            f32* frame = io + static_cast<usize>(f) * channels;
            for (u32 c = 0; c < ch; ++c) {
                f32 x = frame[c] * m_drive;   // Drive pushes the signal into the curve
                x = Shape(x);                 // waveshape (bounded to ~+/-1)
                x = m_tone[c].Process(x);     // post tone-shaping low-pass
                frame[c] = x * m_output;      // Output trim
            }
        }
    }

private:
    inline f32 Shape(f32 x) const {
        switch (m_shape) {
            case 1:  // hard clip
                return std::clamp(x, -1.0f, 1.0f);
            case 2:  // tanh (smooth saturation)
                return std::tanh(x);
            case 3: {  // foldback
                const f32 t = 1.0f;
                while (x > t || x < -t) {
                    if (x > t) x = 2.0f * t - x;
                    else if (x < -t) x = -2.0f * t - x;
                }
                return x;
            }
            default: {  // soft clip (cubic): continuous, reaches +/-1 at x = +/-1
                const f32 xc = std::clamp(x, -1.0f, 1.0f);
                return 1.5f * (xc - xc * xc * xc * (1.0f / 3.0f));
            }
        }
    }

    u32 m_sr = 48000, m_ch = 2;
    f32 m_drive = 4.0f, m_output = 1.0f;
    int m_shape = 2;
    std::vector<Biquad> m_tone;
};

// ============================ Pass-through =================================
class PassThroughProcessor final : public IEffectProcessor {
public:
    void Prepare(u32, u32) override {}
    void SetParams(const AudioEffectDef&) override {}
    void Reset() override {}
    void Process(f32*, u32, u32) override {}
};

}  // namespace

std::unique_ptr<IEffectProcessor> MakeEffectProcessor(AudioEffectType type) {
    switch (type) {
        case AudioEffectType::ParametricEq: return std::make_unique<EqProcessor>();
        case AudioEffectType::Filter: return std::make_unique<FilterProcessor>();
        case AudioEffectType::Compressor: return std::make_unique<CompressorProcessor>();
        case AudioEffectType::Limiter: return std::make_unique<LimiterProcessor>();
        case AudioEffectType::Gate: return std::make_unique<GateProcessor>();
        case AudioEffectType::Reverb: return std::make_unique<ReverbProcessor>();
        case AudioEffectType::Delay: return std::make_unique<DelayProcessor>();
        case AudioEffectType::Chorus: return std::make_unique<ChorusProcessor>();
        case AudioEffectType::Distortion: return std::make_unique<DistortionProcessor>();
        case AudioEffectType::Count: break;
    }
    return std::make_unique<PassThroughProcessor>();
}

}  // namespace Luma::Audio::Dsp
