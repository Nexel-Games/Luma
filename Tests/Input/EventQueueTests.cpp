#include <catch2/catch_test_macros.hpp>

#include "Luma/Input/Events/InputEventQueue.h"

using namespace Luma;
using namespace Luma::Input;

namespace {
InputEvent MakeButton(u32 control, bool pressed, InputTime t) {
    return {pressed ? InputEventType::ButtonPressed : InputEventType::ButtonReleased,
            static_cast<DeviceId>(1), control,
            InputValue::Bool(pressed), t};
}
}  // namespace

TEST_CASE("InputEventQueue preserves FIFO order and assigns sequence",
          "[input][events]") {
    InputEventQueue q(8);
    q.Push(MakeButton(1, true, 1.0));
    q.Push(MakeButton(1, false, 2.0));
    q.Push(MakeButton(2, true, 3.0));

    InputEvent e;
    REQUIRE(q.Pop(e));
    CHECK(e.control == 1);
    CHECK(e.type == InputEventType::ButtonPressed);
    CHECK(e.sequence == 0);
    REQUIRE(q.Pop(e));
    CHECK(e.type == InputEventType::ButtonReleased);
    CHECK(e.sequence == 1);
    REQUIRE(q.Pop(e));
    CHECK(e.control == 2);
    CHECK(e.sequence == 2);
    CHECK_FALSE(q.Pop(e));  // empty
}

TEST_CASE("InputEventQueue is bounded and reports overflow", "[input][events]") {
    InputEventQueue q(4);
    for (int i = 0; i < 4; ++i) CHECK(q.Push(MakeButton(static_cast<u32>(i), true, i)));
    CHECK(q.Size() == 4);
    // Fifth push overflows: oldest dropped, diagnostic incremented, still bounded.
    CHECK_FALSE(q.Push(MakeButton(99, true, 5.0)));
    CHECK(q.Size() == 4);
    CHECK(q.OverflowCount() == 1);
    CHECK(q.TotalPushed() == 5);

    // Oldest (control 0) was dropped; the queue now starts at control 1.
    InputEvent e;
    REQUIRE(q.Pop(e));
    CHECK(e.control == 1);
}

TEST_CASE("InputEventQueue Peek is non-destructive", "[input][events]") {
    InputEventQueue q(8);
    q.Push(MakeButton(1, true, 1.0));
    q.Push(MakeButton(2, true, 2.0));
    const auto snapshot = q.Peek();
    CHECK(snapshot.size() == 2);
    CHECK(q.Size() == 2);  // unchanged
    CHECK(snapshot[0].control == 1);
    CHECK(snapshot[1].control == 2);
}

TEST_CASE("InputEventQueue tracks peak size", "[input][events]") {
    InputEventQueue q(8);
    q.Push(MakeButton(1, true, 1.0));
    q.Push(MakeButton(2, true, 2.0));
    q.Push(MakeButton(3, true, 3.0));
    InputEvent e;
    q.Pop(e);
    CHECK(q.PeakSize() == 3);
}
