#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "Luma/Input/Runtime/InputState.h"
#include "Luma/Input/Runtime/KeyActionMap.h"

using namespace Luma;
using namespace Luma::Input;

TEST_CASE("Play input state tracks held keys and per-frame edges", "[input][play]") {
    InputState in;
    in.OnKey(static_cast<i32>(Key::W), true);
    in.NewFrame();
    // NewFrame rolls edges: the press happened before this frame was rolled, so
    // the frame that sees it held reports it as pressed only once.
    in.OnKey(static_cast<i32>(Key::Space), true);
    CHECK(in.KeyDown(Key::W));
    CHECK_FALSE(in.KeyPressed(Key::W));
    CHECK(in.KeyPressed(Key::Space));
    in.NewFrame();
    CHECK_FALSE(in.KeyPressed(Key::Space));
    in.OnKey(static_cast<i32>(Key::Space), false);
    CHECK(in.KeyReleased(Key::Space));

    in.OnKey(-5, true);   // out-of-range codes are ignored
    in.OnKey(9999, true);
    CHECK_FALSE(in.KeyDown(Key::Unknown));
}

TEST_CASE("Play input state computes mouse delta and resets cleanly", "[input][play]") {
    InputState in;
    in.OnMouseMove(100.0f, 50.0f);  // first sample anchors: no spurious delta
    in.NewFrame();
    CHECK(in.MouseDelta().x == Catch::Approx(0.0f));
    in.OnMouseMove(110.0f, 45.0f);
    in.OnScroll(2.0f);
    in.OnMouseButton(static_cast<i32>(MouseButton::Right), true);
    CHECK(in.ScrollDelta() == Catch::Approx(2.0f));
    in.NewFrame();
    CHECK(in.MouseDelta().x == Catch::Approx(10.0f));
    CHECK(in.MouseDelta().y == Catch::Approx(-5.0f));
    CHECK(in.ScrollDelta() == Catch::Approx(0.0f));
    CHECK(in.MouseDown(MouseButton::Right));

    in.Reset();
    CHECK_FALSE(in.MouseDown(MouseButton::Right));
    in.OnMouseMove(500.0f, 500.0f);
    in.NewFrame();
    CHECK(in.MouseDelta().x == Catch::Approx(0.0f));
}

TEST_CASE("Default key action map resolves axes and actions", "[input][play]") {
    const KeyActionMap& map = KeyActionMap::Default();
    InputState in;
    CHECK(map.Axis(in, "MoveForward") == Catch::Approx(0.0f));
    in.OnKey(static_cast<i32>(Key::W), true);
    in.OnKey(static_cast<i32>(Key::Up), true);  // two bindings for one direction clamp to 1
    in.OnKey(static_cast<i32>(Key::A), true);
    CHECK(map.Axis(in, "MoveForward") == Catch::Approx(1.0f));
    CHECK(map.Axis(in, "MoveRight") == Catch::Approx(-1.0f));
    CHECK_FALSE(map.Action(in, "Sprint"));
    in.OnKey(static_cast<i32>(Key::RightShift), true);
    CHECK(map.Action(in, "Sprint"));
    CHECK(map.Axis(in, "Unbound") == Catch::Approx(0.0f));
}
