#include <catch2/catch_test_macros.hpp>

#include "Luma/Input/Interactions/Interaction.h"

using namespace Luma;
using namespace Luma::Input;

namespace {
InteractionOutcome Feed(Interaction& it, f32 actuation, InputTime time) {
    InteractionInput in;
    in.actuation = actuation;
    in.time = time;
    in.pressPoint = 0.5f;
    return it.Update(in);
}
std::unique_ptr<Interaction> Make(std::string type) {
    return Interactions().Build(type);
}
}  // namespace

TEST_CASE("Press performs on press, clears on release", "[input][interaction]") {
    auto p = Make("Press");
    REQUIRE(p != nullptr);
    auto down = Feed(*p, 1.0f, 0.0);
    CHECK(down.started);
    CHECK(down.performed);
    CHECK(down.phase == ActionPhase::Performed);
    auto hold = Feed(*p, 1.0f, 0.1);
    CHECK_FALSE(hold.performed);  // not re-performed while held
    auto up = Feed(*p, 0.0f, 0.2);
    CHECK(up.phase == ActionPhase::Waiting);
}

TEST_CASE("Press release behavior performs on release", "[input][interaction]") {
    InputFeature f;
    f.type = "Press";
    f.SetString("behavior", "release");
    auto p = Interactions().Build(f);
    REQUIRE(p != nullptr);
    CHECK_FALSE(Feed(*p, 1.0f, 0.0).performed);  // press: no perform
    CHECK(Feed(*p, 0.0f, 0.1).performed);        // release: perform
}

TEST_CASE("Hold performs only after the duration", "[input][interaction]") {
    InputFeature f; f.type = "Hold"; f.SetNumber("duration", 0.4);
    auto h = Interactions().Build(f);
    CHECK(Feed(*h, 1.0f, 0.0).started);
    CHECK_FALSE(Feed(*h, 1.0f, 0.3).performed);  // too soon
    CHECK(Feed(*h, 1.0f, 0.4).performed);        // threshold reached
    CHECK_FALSE(Feed(*h, 1.0f, 0.5).performed);  // fires once
}

TEST_CASE("Hold cancels if released early", "[input][interaction]") {
    InputFeature f; f.type = "Hold"; f.SetNumber("duration", 0.4);
    auto h = Interactions().Build(f);
    Feed(*h, 1.0f, 0.0);
    auto up = Feed(*h, 0.0f, 0.2);
    CHECK(up.canceled);
}

TEST_CASE("Tap performs on quick release, cancels on slow", "[input][interaction]") {
    InputFeature f; f.type = "Tap"; f.SetNumber("duration", 0.2);
    {
        auto t = Interactions().Build(f);
        Feed(*t, 1.0f, 0.0);
        CHECK(Feed(*t, 0.0f, 0.1).performed);  // within window
    }
    {
        auto t = Interactions().Build(f);
        Feed(*t, 1.0f, 0.0);
        CHECK(Feed(*t, 0.0f, 0.3).canceled);  // too slow
    }
}

TEST_CASE("Slow tap performs after a minimum hold", "[input][interaction]") {
    InputFeature f; f.type = "SlowTap"; f.SetNumber("duration", 0.5);
    {
        auto t = Interactions().Build(f);
        Feed(*t, 1.0f, 0.0);
        CHECK(Feed(*t, 0.0f, 0.6).performed);
    }
    {
        auto t = Interactions().Build(f);
        Feed(*t, 1.0f, 0.0);
        CHECK(Feed(*t, 0.0f, 0.2).canceled);  // released too early
    }
}

TEST_CASE("Multi tap requires N taps in time", "[input][interaction]") {
    InputFeature f; f.type = "MultiTap";
    f.SetNumber("tapCount", 2);
    f.SetNumber("maxTapDuration", 0.2);
    f.SetNumber("maxTapInterval", 0.3);
    auto t = Interactions().Build(f);
    Feed(*t, 1.0f, 0.0);            // tap 1 down
    Feed(*t, 0.0f, 0.1);           // tap 1 up
    Feed(*t, 1.0f, 0.2);           // tap 2 down
    auto done = Feed(*t, 0.0f, 0.3);  // tap 2 up -> performed
    CHECK(done.performed);
}

TEST_CASE("Toggle flips latched state each press", "[input][interaction]") {
    auto t = Make("Toggle");
    REQUIRE(t->HasLatchedState());
    auto a = Feed(*t, 1.0f, 0.0);
    CHECK(a.performed);
    CHECK(t->LatchedState() == true);
    Feed(*t, 0.0f, 0.1);                 // release (no toggle)
    CHECK(t->LatchedState() == true);
    Feed(*t, 1.0f, 0.2);                 // second press
    CHECK(t->LatchedState() == false);
}

TEST_CASE("Repeat fires on press then at intervals", "[input][interaction]") {
    InputFeature f; f.type = "Repeat";
    f.SetNumber("initialDelay", 0.4);
    f.SetNumber("interval", 0.1);
    auto r = Interactions().Build(f);
    CHECK(Feed(*r, 1.0f, 0.0).performed);   // initial
    CHECK_FALSE(Feed(*r, 1.0f, 0.2).performed);
    CHECK(Feed(*r, 1.0f, 0.4).performed);   // after initial delay
    CHECK(Feed(*r, 1.0f, 0.5).performed);   // after interval
    CHECK(Feed(*r, 0.0f, 0.6).canceled);    // release
}

TEST_CASE("Unknown interaction type returns null", "[input][interaction]") {
    CHECK(Interactions().Build("Nope") == nullptr);
}
