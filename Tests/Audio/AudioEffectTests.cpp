// Unit tests for the mixer effects system that need no audio device: the effect
// data model (defaults, sanitize, parameter lookup), SerialValue + .lmix
// round-trip with effect chains, the agent-facing effect command API
// (add/remove/move/bypass/mix/param), and the DSP processors' measurable
// behavior (filter attenuation, compressor gain reduction, delay echo, reverb
// tail) driven through real sample buffers.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <filesystem>
#include <vector>

#include "Luma/Audio/AudioApi.h"
#include "Luma/Audio/AudioEffect.h"
#include "Luma/Audio/AudioMixer.h"
#include "Luma/Audio/Dsp/EffectDsp.h"

using namespace Luma;
using namespace Luma::Audio;
namespace Api = Luma::Audio::Api;

namespace {

constexpr u32 kSR = 48000;
constexpr u32 kCH = 2;

std::vector<f32> Sine(f32 freq, f32 amp, u32 frames) {
    std::vector<f32> buf(frames * kCH);
    const f32 w = 2.0f * 3.14159265f * freq / kSR;
    for (u32 i = 0; i < frames; ++i) {
        const f32 s = amp * std::sin(w * i);
        buf[i * kCH] = s;
        buf[i * kCH + 1] = s;
    }
    return buf;
}
f32 Rms(const std::vector<f32>& b) {
    double a = 0;
    for (f32 s : b) a += double(s) * s;
    return static_cast<f32>(std::sqrt(a / b.size()));
}
f32 Peak(const std::vector<f32>& b) {
    f32 p = 0;
    for (f32 s : b) p = std::max(p, std::fabs(s));
    return p;
}
// Run a def over several blocks of freshly generated input; return the last.
std::vector<f32> RunSteady(AudioEffectDef d, const std::vector<f32>& input, u32 frames, int blocks) {
    SanitizeEffect(d);
    auto proc = Dsp::MakeEffectProcessor(d.type);
    proc->Prepare(kSR, kCH);
    proc->SetParams(d);
    std::vector<f32> buf;
    for (int b = 0; b < blocks; ++b) {
        buf = input;
        proc->ProcessBlock(d, buf.data(), frames, kCH);
    }
    return buf;
}

}  // namespace

TEST_CASE("Effect defaults and metadata are consistent", "[audio][effect]") {
    for (u8 i = 0; i < static_cast<u8>(AudioEffectType::Count); ++i) {
        const auto type = static_cast<AudioEffectType>(i);
        AudioEffectDef e = MakeEffect(type);
        // params sized to the descriptor table, named default.
        REQUIRE(e.params.size() == AudioEffectParams(type).size());
        REQUIRE(e.name == AudioEffectTypeName(type));
        // Each param default is within its declared range.
        const auto& descs = AudioEffectParams(type);
        for (usize p = 0; p < descs.size(); ++p) {
            REQUIRE(e.params[p] >= descs[p].min);
            REQUIRE(e.params[p] <= descs[p].max);
        }
        // Round-trips through the type-key resolver.
        AudioEffectType back;
        REQUIRE(AudioEffectTypeFromKey(AudioEffectTypeKey(type), back));
        REQUIRE(back == type);
    }
}

TEST_CASE("SanitizeEffect clamps params, mix and resizes", "[audio][effect]") {
    AudioEffectDef e = MakeEffect(AudioEffectType::Compressor);
    e.params[CompParam::ThresholdDb] = 999.0f;   // above max 0
    e.params[CompParam::Ratio] = -5.0f;          // below min 1
    e.mix = 5.0f;
    e.params.resize(1);                          // truncate: should refill
    SanitizeEffect(e);
    REQUIRE(e.params.size() == static_cast<usize>(CompParam::Count));
    REQUIRE(e.params[CompParam::ThresholdDb] <= 0.0f);
    REQUIRE(e.params[CompParam::Ratio] >= 1.0f);
    // Compressor has wet/dry, so mix clamps to 1 (not forced).
    REQUIRE(e.mix == Catch::Approx(1.0f));

    // EQ/Filter force mix to 1 regardless.
    AudioEffectDef eq = MakeEffect(AudioEffectType::ParametricEq);
    eq.mix = 0.3f;
    SanitizeEffect(eq);
    REQUIRE(eq.mix == Catch::Approx(1.0f));
    REQUIRE_FALSE(AudioEffectHasWetDry(AudioEffectType::ParametricEq));
    REQUIRE(AudioEffectHasWetDry(AudioEffectType::Reverb));
}

TEST_CASE("Effect parameter index lookup by key", "[audio][effect]") {
    usize idx = 999;
    REQUIRE(AudioEffectParamIndex(AudioEffectType::Filter, "freq", idx));
    REQUIRE(idx == static_cast<usize>(FilterParam::FreqHz));
    REQUIRE_FALSE(AudioEffectParamIndex(AudioEffectType::Filter, "nonexistent", idx));
}

TEST_CASE("Effect chain SerialValue round-trip", "[audio][effect][serialize]") {
    std::vector<AudioEffectDef> chain;
    AudioEffectDef comp = MakeEffect(AudioEffectType::Compressor);
    comp.name = "Glue";
    comp.bypass = true;
    comp.params[CompParam::ThresholdDb] = -22.5f;
    comp.params[CompParam::Ratio] = 3.0f;
    chain.push_back(comp);

    AudioEffectDef rev = MakeEffect(AudioEffectType::Reverb);
    rev.mix = 0.35f;
    rev.params[ReverbParam::RoomSize] = 0.8f;
    chain.push_back(rev);

    SerialValue sv = SaveEffectChain(chain);
    std::vector<AudioEffectDef> back = LoadEffectChain(sv);

    REQUIRE(back.size() == 2);
    REQUIRE(back[0].type == AudioEffectType::Compressor);
    REQUIRE(back[0].name == "Glue");
    REQUIRE(back[0].bypass);
    REQUIRE(back[0].params[CompParam::ThresholdDb] == Catch::Approx(-22.5f));
    REQUIRE(back[0].params[CompParam::Ratio] == Catch::Approx(3.0f));
    REQUIRE(back[1].type == AudioEffectType::Reverb);
    REQUIRE(back[1].mix == Catch::Approx(0.35f));
    REQUIRE(back[1].params[ReverbParam::RoomSize] == Catch::Approx(0.8f));
}

TEST_CASE("Mixer .lmix round-trip preserves bus and master effects", "[audio][effect][serialize]") {
    AudioMixerAsset mixer = AudioMixerAsset::Default();
    REQUIRE(Api::AddEffect(mixer, "Music", "eq").ok);
    REQUIRE(Api::AddEffect(mixer, "Music", "compressor").ok);
    REQUIRE(Api::AddEffect(mixer, "Master", "limiter").ok);
    REQUIRE(Api::SetEffectParam(mixer, "Master", 0, "ceiling", -1.0f).ok);

    const std::filesystem::path tmp =
        std::filesystem::temp_directory_path() / "luma_mixer_fx_test.lmix";
    REQUIRE(SaveMixerToFile(mixer, tmp));

    AudioMixerAsset loaded;
    REQUIRE(LoadMixerFromFile(loaded, tmp));
    std::filesystem::remove(tmp);

    const AudioBusDef* music = loaded.graph.Find("Music");
    REQUIRE(music != nullptr);
    REQUIRE(music->effects.size() == 2);
    REQUIRE(music->effects[0].type == AudioEffectType::ParametricEq);
    REQUIRE(music->effects[1].type == AudioEffectType::Compressor);
    REQUIRE(loaded.masterEffects.size() == 1);
    REQUIRE(loaded.masterEffects[0].type == AudioEffectType::Limiter);
    REQUIRE(Api::GetEffectParam(loaded, "Master", 0, "ceiling") == Catch::Approx(-1.0f));
}

TEST_CASE("A v1 mixer with no effects still loads", "[audio][effect][serialize]") {
    // Simulate an older asset: buses but no "effects" keys anywhere.
    AudioMixerAsset mixer = AudioMixerAsset::Default();
    AudioMixerAsset loaded = LoadMixer(SaveMixer(mixer));
    REQUIRE(loaded.graph.Size() == mixer.graph.Size());
    for (const auto& b : loaded.graph.Buses()) REQUIRE(b.effects.empty());
    REQUIRE(loaded.masterEffects.empty());
}

TEST_CASE("Effect command API: add/move/remove/bypass/param", "[audio][effect][api]") {
    AudioMixerAsset mixer = AudioMixerAsset::Default();

    SECTION("add and count") {
        usize i0 = 99, i1 = 99;
        REQUIRE(Api::AddEffect(mixer, "SFX", "filter", &i0).ok);
        REQUIRE(Api::AddEffect(mixer, "SFX", "delay", &i1).ok);
        REQUIRE(i0 == 0);
        REQUIRE(i1 == 1);
        REQUIRE(Api::EffectCount(mixer, "SFX") == 2);
        REQUIRE(Api::EffectTypeAt(mixer, "SFX", 0) == "filter");
        REQUIRE(Api::EffectTypeAt(mixer, "SFX", 1) == "delay");
    }
    SECTION("unknown type / bus fail") {
        REQUIRE_FALSE(Api::AddEffect(mixer, "SFX", "notareal_fx").ok);
        REQUIRE_FALSE(Api::AddEffect(mixer, "NoSuchBus", "delay").ok);
    }
    SECTION("move reorders") {
        Api::AddEffect(mixer, "SFX", "filter");
        Api::AddEffect(mixer, "SFX", "delay");
        Api::AddEffect(mixer, "SFX", "reverb");
        REQUIRE(Api::MoveEffect(mixer, "SFX", 2, 0).ok);  // reverb to front
        REQUIRE(Api::EffectTypeAt(mixer, "SFX", 0) == "reverb");
        REQUIRE(Api::EffectTypeAt(mixer, "SFX", 1) == "filter");
        REQUIRE(Api::EffectTypeAt(mixer, "SFX", 2) == "delay");
    }
    SECTION("remove") {
        Api::AddEffect(mixer, "SFX", "filter");
        Api::AddEffect(mixer, "SFX", "delay");
        REQUIRE(Api::RemoveEffect(mixer, "SFX", 0).ok);
        REQUIRE(Api::EffectCount(mixer, "SFX") == 1);
        REQUIRE(Api::EffectTypeAt(mixer, "SFX", 0) == "delay");
        REQUIRE_FALSE(Api::RemoveEffect(mixer, "SFX", 5).ok);  // out of range
    }
    SECTION("bypass and mix") {
        Api::AddEffect(mixer, "SFX", "reverb");
        REQUIRE(Api::SetEffectBypass(mixer, "SFX", 0, true).ok);
        REQUIRE(mixer.graph.Find("SFX")->effects[0].bypass);
        REQUIRE(Api::SetEffectMix(mixer, "SFX", 0, 0.5f).ok);
        REQUIRE(mixer.graph.Find("SFX")->effects[0].mix == Catch::Approx(0.5f));
    }
    SECTION("param set clamps to range") {
        Api::AddEffect(mixer, "SFX", "compressor");
        REQUIRE(Api::SetEffectParam(mixer, "SFX", 0, "ratio", 1000.0f).ok);
        const f32 r = Api::GetEffectParam(mixer, "SFX", 0, "ratio");
        REQUIRE(r <= 20.0f);  // clamped to the ratio max
        REQUIRE_FALSE(Api::SetEffectParam(mixer, "SFX", 0, "bogus", 1.0f).ok);
    }
    SECTION("effect type list") {
        const auto types = Api::ListEffectTypes();
        REQUIRE(types.size() == static_cast<usize>(AudioEffectType::Count));
        REQUIRE(Api::EffectTypeLabel("reverb") == "Reverb");
        REQUIRE(Api::EffectTypeLabel("nope").empty());
    }
}

TEST_CASE("DSP: low-pass passes lows, blocks highs", "[audio][effect][dsp]") {
    AudioEffectDef d = MakeEffect(AudioEffectType::Filter);
    d.params[FilterParam::Type] = 0;        // low pass
    d.params[FilterParam::FreqHz] = 500.0f;
    const u32 N = 4096;
    REQUIRE(Rms(RunSteady(d, Sine(100, 0.5f, N), N, 4)) > 0.3f);
    REQUIRE(Rms(RunSteady(d, Sine(8000, 0.5f, N), N, 4)) < 0.05f);
}

TEST_CASE("DSP: compressor reduces loud peaks above threshold", "[audio][effect][dsp]") {
    AudioEffectDef d = MakeEffect(AudioEffectType::Compressor);
    d.params[CompParam::ThresholdDb] = -24.0f;
    d.params[CompParam::Ratio] = 8.0f;
    d.params[CompParam::AttackMs] = 1.0f;
    const u32 N = 4096;
    REQUIRE(Peak(RunSteady(d, Sine(1000, 0.8f, N), N, 8)) < 0.6f);
}

TEST_CASE("DSP: delay produces a discrete echo", "[audio][effect][dsp]") {
    AudioEffectDef d = MakeEffect(AudioEffectType::Delay);
    d.params[DelayParam::TimeMs] = 50.0f;
    d.params[DelayParam::Feedback] = 0.5f;
    d.params[DelayParam::Damping] = 0.0f;
    d.mix = 1.0f;
    SanitizeEffect(d);
    auto proc = Dsp::MakeEffectProcessor(d.type);
    proc->Prepare(kSR, kCH);
    proc->SetParams(d);
    const u32 N = 4096;
    std::vector<f32> buf(N * kCH, 0.0f);
    buf[0] = buf[1] = 1.0f;  // impulse
    proc->ProcessBlock(d, buf.data(), N, kCH);
    const u32 echo = static_cast<u32>(0.050 * kSR);
    f32 atEcho = 0.0f;
    for (u32 i = echo - 2; i <= echo + 2; ++i) atEcho = std::max(atEcho, std::fabs(buf[i * kCH]));
    REQUIRE(atEcho > 0.4f);
    REQUIRE(std::fabs(buf[200 * kCH]) < 1e-5f);  // silence before the echo
}

TEST_CASE("DSP: reverb rings out after input stops", "[audio][effect][dsp]") {
    AudioEffectDef d = MakeEffect(AudioEffectType::Reverb);
    d.params[ReverbParam::RoomSize] = 0.8f;
    d.mix = 1.0f;
    SanitizeEffect(d);
    auto proc = Dsp::MakeEffectProcessor(d.type);
    proc->Prepare(kSR, kCH);
    proc->SetParams(d);
    std::vector<f32> burst = Sine(600, 0.5f, 2400);
    proc->ProcessBlock(d, burst.data(), 2400, kCH);
    std::vector<f32> tail(4096 * kCH, 0.0f);
    proc->ProcessBlock(d, tail.data(), 4096, kCH);
    REQUIRE(Rms(tail) > 1e-3f);
}

TEST_CASE("DSP: bypass passes the signal through untouched", "[audio][effect][dsp]") {
    AudioEffectDef d = MakeEffect(AudioEffectType::Filter);
    d.params[FilterParam::Type] = 0;
    d.params[FilterParam::FreqHz] = 300.0f;
    d.bypass = true;
    SanitizeEffect(d);
    auto proc = Dsp::MakeEffectProcessor(d.type);
    proc->Prepare(kSR, kCH);
    proc->SetParams(d);
    const u32 N = 2048;
    auto in = Sine(8000, 0.5f, N);
    auto buf = in;
    proc->ProcessBlock(d, buf.data(), N, kCH);
    REQUIRE(Rms(buf) == Catch::Approx(Rms(in)));
}
