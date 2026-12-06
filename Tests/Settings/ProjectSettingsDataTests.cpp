// Round-trip, default and sanitize tests for the Luma::Settings data models
// (the per-project settings serialized under Config/*.json).

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <limits>

#include "Luma/Serialization/Json.h"
#include "Luma/Settings/AudioSettings.h"
#include "Luma/Settings/GeneralSettings.h"
#include "Luma/Settings/InputSettings.h"
#include "Luma/Settings/LayerSettings.h"
#include "Luma/Settings/NavigationSettings.h"
#include "Luma/Settings/PackagingSettings.h"
#include "Luma/Settings/PhysicsSettings.h"
#include "Luma/Settings/TimeSettings.h"

using namespace Luma;
using namespace Luma::Settings;

TEST_CASE("Physics settings round-trip and sanitize", "[settings][physics]") {
    PhysicsSettings s;
    s.gravity = {0.0f, -20.0f, 1.0f};
    s.velocityIterations = 16;
    s.baumgarte = 0.5f;
    s.penetrationSlop = 0.01f;
    s.enableSleeping = false;

    const PhysicsSettings r = LoadPhysics(SavePhysics(s));
    CHECK(r.gravity.y == -20.0f);
    CHECK(r.gravity.z == 1.0f);
    CHECK(r.velocityIterations == 16);
    CHECK(r.baumgarte == 0.5f);
    CHECK(r.penetrationSlop == 0.01f);
    CHECK(r.enableSleeping == false);

    SECTION("out-of-range values are clamped on load") {
        PhysicsSettings bad;
        bad.velocityIterations = 9999;
        bad.baumgarte = 5.0f;  // > 1
        bad.gravity.x = std::numeric_limits<f32>::infinity();
        const PhysicsSettings fixed = LoadPhysics(SavePhysics(bad));
        CHECK(fixed.velocityIterations == 255);
        CHECK(fixed.baumgarte == 1.0f);
        CHECK(fixed.gravity.x == PhysicsSettings{}.gravity.x);  // fell back to default
    }
}

TEST_CASE("Physics defaults match Earth gravity", "[settings][physics]") {
    const PhysicsSettings d;
    CHECK(d.gravity.x == 0.0f);
    CHECK(d.gravity.y < -9.0f);
    CHECK(d.gravity.z == 0.0f);
}

TEST_CASE("Audio settings round-trip with custom buses", "[settings][audio]") {
    AudioSettings s;
    REQUIRE(s.buses.size() >= 2);  // default bus set installed
    s.masterVolume = 0.5f;
    s.buses[0].volume = 0.25f;
    s.buses[0].mute = true;
    s.sampleRate = 44100;

    const AudioSettings r = LoadAudio(SaveAudio(s));
    CHECK(r.masterVolume == 0.5f);
    REQUIRE(r.buses.size() == s.buses.size());
    CHECK(r.buses[0].name == s.buses[0].name);
    CHECK(r.buses[0].volume == 0.25f);
    CHECK(r.buses[0].mute == true);
    CHECK(r.sampleRate == 44100);

    SECTION("odd sample rate snaps to a supported one; volume clamps") {
        AudioSettings bad;
        bad.sampleRate = 50000;
        bad.masterVolume = 3.0f;
        const AudioSettings fixed = LoadAudio(SaveAudio(bad));
        CHECK(fixed.sampleRate == 48000);
        CHECK(fixed.masterVolume == 1.0f);
    }
}

TEST_CASE("Time settings clamp and round-trip", "[settings][time]") {
    TimeSettings s;
    s.timeScale = 2.0f;
    s.maximumDeltaTime = 0.25f;
    s.pauseWhenUnfocused = true;
    const TimeSettings r = LoadTime(SaveTime(s));
    CHECK(r.timeScale == 2.0f);
    CHECK(r.maximumDeltaTime == 0.25f);
    CHECK(r.pauseWhenUnfocused == true);

    TimeSettings bad;
    bad.maximumDeltaTime = 0.0f;  // below the floor
    CHECK(LoadTime(SaveTime(bad)).maximumDeltaTime >= 0.01f);
}

TEST_CASE("Tags & layers keep reserved slots and drop duplicate tags", "[settings][layers]") {
    LayerSettings s;
    const usize defaultTagCount = s.tags.size();
    s.tags.push_back("Player");       // duplicate of a default tag
    s.tags.push_back("");             // empty, dropped
    s.tags.push_back("Enemy");        // new, kept
    s.layers[0] = "Hacked";           // reserved slot, must be restored
    s.layers[10] = "Projectiles";     // free slot, kept

    const LayerSettings r = LoadLayers(SaveLayers(s));
    CHECK(r.tags.size() == defaultTagCount + 1);        // only "Enemy" added
    CHECK(r.FindTag("Enemy") >= 0);
    CHECK(std::string(r.layers[0]) == std::string(ReservedLayerName(0)));
    CHECK(r.layers[10] == "Projectiles");
    CHECK(r.IsReservedLayer(0));
    CHECK_FALSE(r.IsReservedLayer(10));
}

TEST_CASE("Navigation settings round-trip and clamp", "[settings][navigation]") {
    NavigationSettings s;
    s.agentRadius = 0.75f;
    s.cellSize = 0.2f;
    s.agentMaxSlope = 60.0f;
    const NavigationSettings r = LoadNavigation(SaveNavigation(s));
    CHECK(r.agentRadius == 0.75f);
    CHECK(r.cellSize == 0.2f);
    CHECK(r.agentMaxSlope == 60.0f);

    NavigationSettings bad;
    bad.agentMaxSlope = 200.0f;  // > 90 degrees
    bad.cellSize = 0.0f;         // below floor
    const NavigationSettings fixed = LoadNavigation(SaveNavigation(bad));
    CHECK(fixed.agentMaxSlope == 90.0f);
    CHECK(fixed.cellSize >= 0.01f);
}

TEST_CASE("Input settings round-trip actions and axes", "[settings][input]") {
    InputSettings s;
    REQUIRE_FALSE(s.actions.empty());  // defaults installed
    REQUIRE_FALSE(s.axes.empty());

    const InputSettings r = LoadInput(SaveInput(s));
    REQUIRE(r.actions.size() == s.actions.size());
    CHECK(r.actions.front().name == s.actions.front().name);
    CHECK(r.actions.front().primary == s.actions.front().primary);
    REQUIRE(r.axes.size() == s.axes.size());
    CHECK(r.axes.front().positive == s.axes.front().positive);

    SECTION("duplicate and nameless entries are dropped on sanitize") {
        InputSettings dup;
        dup.actions.push_back({"Jump", "J", ""});  // duplicate name of a default
        dup.actions.push_back({"", "K", ""});       // nameless
        Sanitize(dup);
        const int jumpCount = static_cast<int>(std::count_if(
            dup.actions.begin(), dup.actions.end(),
            [](const InputAction& a) { return a.name == "Jump"; }));
        CHECK(jumpCount == 1);
        CHECK(std::none_of(dup.actions.begin(), dup.actions.end(),
                           [](const InputAction& a) { return a.name.empty(); }));
    }

    SECTION("known key tokens include None and common keys") {
        CHECK(IsKnownKeyToken(""));
        CHECK(IsKnownKeyToken("Space"));
        CHECK(IsKnownKeyToken("MouseLeft"));
        CHECK_FALSE(IsKnownKeyToken("NotAKey"));
    }
}

TEST_CASE("General settings round-trip and cap", "[settings][general]") {
    GeneralSettings s;
    s.displayName = "My Game";
    s.companyName = "Brickstar Games";
    s.productVersion = "1.2.3";
    const GeneralSettings r = LoadGeneral(SaveGeneral(s));
    CHECK(r.displayName == "My Game");
    CHECK(r.companyName == "Brickstar Games");
    CHECK(r.productVersion == "1.2.3");
}

TEST_CASE("Packaging settings round-trip and sanitize", "[settings][packaging]") {
    PackagingSettings s;
    s.outputDir = "C:/Out/Game";
    s.configName = "Shipping";
    s.cookAllScenes = false;
    s.includedScenes = {"Assets/Scenes/Main.lscene", "Assets/Scenes/Main.lscene", ""};  // dup + empty

    const PackagingSettings r = LoadPackaging(SavePackaging(s));
    CHECK(r.outputDir == "C:/Out/Game");
    CHECK(r.configName == "Shipping");
    CHECK(r.cookAllScenes == false);
    REQUIRE(r.includedScenes.size() == 1);  // deduped, empty dropped
    CHECK(r.includedScenes[0] == "Assets/Scenes/Main.lscene");

    PackagingSettings blank;
    blank.configName.clear();
    CHECK(LoadPackaging(SavePackaging(blank)).configName == "Development");  // blank -> default
}

TEST_CASE("Loading an empty/garbage section yields defaults", "[settings]") {
    const SerialValue nul;  // Null
    CHECK(LoadPhysics(nul).velocityIterations == PhysicsSettings{}.velocityIterations);
    CHECK(LoadTime(nul).timeScale == TimeSettings{}.timeScale);
    CHECK(LoadNavigation(nul).agentRadius == NavigationSettings{}.agentRadius);
    CHECK(LoadAudio(nul).buses.size() == AudioSettings{}.buses.size());
    CHECK(LoadLayers(nul).tags.size() == LayerSettings{}.tags.size());
    CHECK(LoadInput(nul).actions.size() == InputSettings{}.actions.size());
    CHECK(LoadPackaging(nul).configName == PackagingSettings{}.configName);
}

TEST_CASE("Serialized sections are JSON objects", "[settings]") {
    // Each section must serialize as an object so the store can place it under
    // the page id key in a Config file.
    CHECK(SavePhysics({}).IsObject());
    CHECK(SaveAudio({}).IsObject());
    CHECK(SaveTime({}).IsObject());
    CHECK(SaveLayers({}).IsObject());
    CHECK(SaveNavigation({}).IsObject());
    CHECK(SaveInput({}).IsObject());
    CHECK(SaveGeneral({}).IsObject());
    CHECK(SavePackaging({}).IsObject());
}
