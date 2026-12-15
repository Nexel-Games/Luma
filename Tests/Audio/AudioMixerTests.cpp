// Focused unit tests for the runtime audio feature that need no audio device:
// the mixer bus graph (gains, hierarchy, mute, solo, routing/cycles), the
// distance-attenuation math, dB <-> linear conversion, mixer file round-trip,
// and the agent-facing AudioApi command surface (mixer + scene authoring).

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <filesystem>

#include "Luma/Audio/AudioApi.h"
#include "Luma/Audio/AudioBus.h"
#include "Luma/Audio/AudioMixer.h"
#include "Luma/Audio/AudioTypes.h"
#include "Luma/Audio/Spatial.h"
#include "Luma/Scene/Scene.h"

using namespace Luma;
using namespace Luma::Audio;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

namespace Api = Luma::Audio::Api;

TEST_CASE("dB and linear convert consistently", "[audio][db]") {
    CHECK_THAT(DbToLinear(0.0f), WithinAbs(1.0f, 1e-5f));
    CHECK_THAT(DbToLinear(-6.0f), WithinAbs(0.50119f, 1e-3f));
    CHECK_THAT(DbToLinear(6.0f), WithinAbs(1.99526f, 1e-3f));
    // Round trip for a handful of values in range.
    for (f32 db : {-48.0f, -24.0f, -6.0f, 0.0f, 3.0f, 9.0f}) {
        CHECK_THAT(LinearToDb(DbToLinear(db)), WithinAbs(db, 1e-2f));
    }
    // Silence floor.
    CHECK(DbToLinear(kSilenceDb - 1.0f) == 0.0f);
    // Fader clamp stays within [kSilenceDb, kMaxFaderDb].
    CHECK(ClampFaderDb(1000.0f) == kMaxFaderDb);
    CHECK(ClampFaderDb(-1000.0f) == kSilenceDb);
}

TEST_CASE("Bus graph effective gain respects hierarchy", "[audio][bus]") {
    AudioBusGraph g = AudioBusGraph::Default();
    REQUIRE(g.Find("Music") != nullptr);
    REQUIRE(g.Find("SFX") != nullptr);

    // Default console: every bus at unity (0 dB).
    CHECK_THAT(g.EffectiveGain("Music"), WithinAbs(1.0f, 1e-4f));

    // A child bus multiplies its own and its ancestors' gains.
    g.Add(AudioBusDef{"Guitar", "Music", -6.0f, 0.0f, false, false, ""});
    g.Find("Music")->gainDb = -6.0f;
    CHECK_THAT(g.EffectiveGain("Guitar"), WithinAbs(DbToLinear(-6.0f) * DbToLinear(-6.0f), 1e-3f));

    // Muting an ancestor silences the branch.
    g.Find("Music")->mute = true;
    CHECK(g.EffectiveGain("Guitar") == 0.0f);
    g.Find("Music")->mute = false;

    // Master gain scales everything.
    CHECK_THAT(g.EffectiveGain("SFX", /*masterGainDb*/ -6.0f),
               WithinAbs(DbToLinear(-6.0f), 1e-3f));
    CHECK(g.EffectiveGain("SFX", 0.0f, /*masterMute*/ true) == 0.0f);
}

TEST_CASE("Solo keeps the soloed branch and its path, silences the rest", "[audio][bus][solo]") {
    AudioBusGraph g = AudioBusGraph::Default();
    g.Add(AudioBusDef{"Guitar", "Music", 0.0f, 0.0f, false, false, ""});
    g.Find("Music")->solo = true;

    CHECK(g.AnySolo());
    // The soloed bus and its descendant sound; the path (Music) stays open.
    CHECK(g.EffectiveGain("Music") > 0.0f);
    CHECK(g.EffectiveGain("Guitar") > 0.0f);
    // A non-soloed sibling branch is silenced.
    CHECK(g.EffectiveGain("SFX") == 0.0f);
    // Master always passes audio.
    CHECK_THAT(g.EffectiveGain(kMasterBusName), WithinAbs(1.0f, 1e-4f));
}

TEST_CASE("Reparent refuses cycles and self-parenting", "[audio][bus][route]") {
    AudioBusGraph g;
    g.Add(AudioBusDef{"A", kMasterBusName, 0, 0, false, false, ""});
    g.Add(AudioBusDef{"B", "A", 0, 0, false, false, ""});
    g.Add(AudioBusDef{"C", "B", 0, 0, false, false, ""});

    CHECK_FALSE(g.Reparent("A", "A"));   // self
    CHECK_FALSE(g.Reparent("A", "C"));   // would create A->C->B->A cycle
    CHECK(g.Reparent("C", kMasterBusName));  // valid move to root
    CHECK(g.Find("C")->parent == std::string(kMasterBusName));
}

TEST_CASE("Distance attenuation matches the documented models", "[audio][spatial]") {
    // No attenuation: always unity.
    {
        Attenuation a;
        a.model = AttenuationModel::None;
        CHECK_THAT(AttenuationGain(a, 0.0f), WithinAbs(1.0f, 1e-5f));
        CHECK_THAT(AttenuationGain(a, 1000.0f), WithinAbs(1.0f, 1e-5f));
    }
    // Inverse: 1 inside minDistance, minD/(minD+rolloff*(d-minD)) between.
    {
        Attenuation a;
        a.model = AttenuationModel::Inverse;
        a.minDistance = 1.0f;
        a.maxDistance = 100.0f;
        a.rolloffFactor = 1.0f;
        CHECK_THAT(AttenuationGain(a, 0.5f), WithinAbs(1.0f, 1e-4f));  // within minDistance
        CHECK_THAT(AttenuationGain(a, 2.0f), WithinAbs(1.0f / 2.0f, 1e-3f));
        CHECK_THAT(AttenuationGain(a, 11.0f), WithinAbs(1.0f / 11.0f, 1e-3f));
    }
    // Linear: 1 - (d-minD)/(maxD-minD), clamped to [0,1] beyond maxDistance.
    {
        Attenuation a;
        a.model = AttenuationModel::Linear;
        a.minDistance = 0.0f;
        a.maxDistance = 10.0f;
        a.rolloffFactor = 1.0f;
        CHECK_THAT(AttenuationGain(a, 5.0f), WithinAbs(0.5f, 1e-3f));
        CHECK_THAT(AttenuationGain(a, 20.0f), WithinAbs(0.0f, 1e-3f));  // clamped at the floor
    }
    // Monotonic non-increasing with distance for Exponential.
    {
        Attenuation a;
        a.model = AttenuationModel::Exponential;
        a.minDistance = 1.0f;
        a.maxDistance = 100.0f;
        a.rolloffFactor = 1.0f;
        const f32 near = AttenuationGain(a, 2.0f);
        const f32 far = AttenuationGain(a, 20.0f);
        CHECK(near >= far);
        CHECK(near <= 1.0f);
        CHECK(far >= 0.0f);
    }
}

TEST_CASE("Mixer file round-trips through JSON", "[audio][mixer][io]") {
    AudioMixerAsset mixer = AudioMixerAsset::Default();
    mixer.masterGainDb = -3.0f;
    REQUIRE(mixer.graph.Find("Music") != nullptr);
    mixer.graph.Find("Music")->gainDb = -6.0f;
    mixer.graph.Find("Music")->pan = -0.25f;
    mixer.graph.Add(AudioBusDef{"Dialogue", "Voice", -1.5f, 0.1f, false, false, "#3366ff"});

    const auto dir = std::filesystem::temp_directory_path();
    const auto file = dir / "luma_mixer_roundtrip.lmix";
    REQUIRE(SaveMixerToFile(mixer, file));

    AudioMixerAsset loaded;
    REQUIRE(LoadMixerFromFile(loaded, file));

    CHECK_THAT(loaded.masterGainDb, WithinAbs(-3.0f, 1e-4f));
    REQUIRE(loaded.graph.Find("Music") != nullptr);
    CHECK_THAT(loaded.graph.Find("Music")->gainDb, WithinAbs(-6.0f, 1e-4f));
    CHECK_THAT(loaded.graph.Find("Music")->pan, WithinAbs(-0.25f, 1e-4f));
    REQUIRE(loaded.graph.Find("Dialogue") != nullptr);
    CHECK(loaded.graph.Find("Dialogue")->parent == "Voice");
    CHECK(loaded.graph.Find("Dialogue")->color == "#3366ff");

    std::error_code ec;
    std::filesystem::remove(file, ec);
}

TEST_CASE("AudioApi edits the mixer graph with validation", "[audio][api][mixer]") {
    AudioMixerAsset mixer = AudioMixerAsset::Default();

    std::string created;
    CHECK(Api::AddBus(mixer, "Reverb", &created).ok);
    CHECK(created == "Reverb");
    // A duplicate name is made unique.
    std::string created2;
    CHECK(Api::AddBus(mixer, "Reverb", &created2).ok);
    CHECK(created2 != "Reverb");

    CHECK(Api::SetBusGainDb(mixer, "Reverb", -9.0f).ok);
    CHECK_THAT(mixer.graph.Find("Reverb")->gainDb, WithinAbs(-9.0f, 1e-4f));

    CHECK(Api::RouteBus(mixer, "Reverb", "SFX").ok);
    CHECK(mixer.graph.Find("Reverb")->parent == "SFX");

    // Routing a bus under itself is rejected.
    CHECK_FALSE(Api::RouteBus(mixer, "SFX", "SFX").ok);

    // The Master bus cannot be removed or renamed.
    CHECK_FALSE(Api::RemoveBus(mixer, kMasterBusName).ok);
    CHECK_FALSE(Api::RenameBus(mixer, kMasterBusName, "X").ok);

    CHECK(Api::RenameBus(mixer, "Reverb", "Space").ok);
    CHECK(mixer.graph.Find("Reverb") == nullptr);
    CHECK(mixer.graph.Find("Space") != nullptr);

    CHECK(Api::RemoveBus(mixer, "Space").ok);
    CHECK(mixer.graph.Find("Space") == nullptr);

    // ListBuses puts Master first.
    const auto names = Api::ListBuses(mixer);
    REQUIRE_FALSE(names.empty());
    CHECK(names.front() == std::string(kMasterBusName));
}

TEST_CASE("AudioApi authors AudioSource and AudioListener components", "[audio][api][scene]") {
    Scene scene;
    const Entity speaker = scene.CreateEntity("Speaker");

    CHECK_FALSE(Api::HasAudioSource(scene, speaker));
    CHECK(Api::AddAudioSource(scene, speaker).ok);
    CHECK(Api::HasAudioSource(scene, speaker));
    CHECK(Api::AddAudioSource(scene, speaker).ok);  // idempotent

    CHECK(Api::SetSound(scene, speaker, "/Game/Audio/S_Engine").ok);
    CHECK(Api::SetBus(scene, speaker, "SFX").ok);
    CHECK(Api::SetVolume(scene, speaker, 0.5f).ok);
    CHECK(Api::SetLoop(scene, speaker, true).ok);
    CHECK(Api::SetSpatial(scene, speaker, true).ok);
    CHECK(Api::SetAttenuation(scene, speaker, "linear", 2.0f, 40.0f, 1.0f).ok);
    // An unknown attenuation model is rejected with a message.
    CHECK_FALSE(Api::SetAttenuation(scene, speaker, "bogus", 1.0f, 10.0f, 1.0f).ok);

    const auto& src = scene.Registry().get<AudioSourceComponent>(speaker);
    CHECK(src.sound == "/Game/Audio/S_Engine");
    CHECK(src.bus == "SFX");
    CHECK_THAT(src.volume, WithinAbs(0.5f, 1e-5f));
    CHECK(src.loop);
    CHECK(src.spatialization == AudioSpatialization::Is3D);
    CHECK(src.attenuationModel == AudioAttenuationModel::Linear);
    CHECK_THAT(src.minDistance, WithinAbs(2.0f, 1e-5f));
    CHECK_THAT(src.maxDistance, WithinAbs(40.0f, 1e-5f));

    // Listener: exactly one active at a time.
    const Entity cam = scene.CreateEntity("Camera");
    const Entity head = scene.CreateEntity("Head");
    CHECK(Api::SetAudioListener(scene, cam, true).ok);
    CHECK(Api::SetAudioListener(scene, head, true).ok);
    CHECK(scene.Registry().get<AudioListenerComponent>(head).active);
    CHECK_FALSE(scene.Registry().get<AudioListenerComponent>(cam).active);
    CHECK(Api::ActiveListener(scene) == head);

    CHECK(Api::RemoveAudioSource(scene, speaker).ok);
    CHECK_FALSE(Api::HasAudioSource(scene, speaker));
}
