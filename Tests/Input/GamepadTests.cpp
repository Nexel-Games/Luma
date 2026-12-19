// Gamepad play-mode wiring tests (no device needed): the runtime raw gamepad
// state mapping, the FeedGamepads bridge, and an end-to-end check that a gamepad
// fed into a GamepadDevice drives the Basic Player template's actions (Jump =
// South, Move = left stick) exactly as the input scene system does in play.

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <memory>

#include "Luma/Core/Gamepad.h"
#include "Luma/Input/Asset/InputAssetTemplates.h"
#include "Luma/Input/Devices/DeviceManager.h"
#include "Luma/Input/Devices/GamepadDevice.h"
#include "Luma/Input/Runtime/InputInstance.h"
#include "Luma/Input/Runtime/InputState.h"

using namespace Luma;
using namespace Luma::Input;

TEST_CASE("Runtime gamepad raw state maps snapshot to buttons/axes", "[input][gamepad]") {
    InputState state;
    GamepadSnapshot snap;
    snap.connected = true;
    snap.south = true;
    snap.dpadLeft = true;
    snap.leftStickX = 0.5f;
    snap.leftStickY = -0.25f;
    snap.rightStickX = -1.0f;
    snap.rightStickY = 0.75f;
    snap.leftTrigger = 0.3f;
    snap.rightTrigger = 1.0f;
    state.SetGamepad(0, snap);

    CHECK(state.GamepadConnected(0));
    CHECK(state.GamepadButtonDown(0, GamepadButton::South));
    CHECK(state.GamepadButtonDown(0, GamepadButton::DPadLeft));
    CHECK_FALSE(state.GamepadButtonDown(0, GamepadButton::North));
    CHECK(state.GamepadStick(0, GamepadAxis::LeftStick).x == Catch::Approx(0.5f));
    CHECK(state.GamepadStick(0, GamepadAxis::LeftStick).y == Catch::Approx(-0.25f));
    CHECK(state.GamepadStick(0, GamepadAxis::RightStick).x == Catch::Approx(-1.0f));
    CHECK(state.GamepadTrigger(0, GamepadAxis::LeftTrigger) == Catch::Approx(0.3f));
    CHECK(state.GamepadTrigger(0, GamepadAxis::RightTrigger) == Catch::Approx(1.0f));

    // An unconnected / out-of-range slot reads as rest.
    CHECK_FALSE(state.GamepadConnected(1));
    CHECK_FALSE(state.GamepadButtonDown(99, GamepadButton::South));
    CHECK(state.GamepadStick(99, GamepadAxis::LeftStick).x == Catch::Approx(0.0f));
}

TEST_CASE("FeedGamepads publishes snapshots into Runtime()", "[input][gamepad]") {
    Runtime().Reset();
    GamepadSnapshot pads[GamepadSnapshot::kMaxGamepads];
    pads[0].connected = true;
    pads[0].north = true;
    pads[0].rightTrigger = 0.8f;
    FeedGamepads(pads, GamepadSnapshot::kMaxGamepads);

    CHECK(Runtime().GamepadConnected(0));
    CHECK(Runtime().GamepadButtonDown(0, GamepadButton::North));
    CHECK(Runtime().GamepadTrigger(0, GamepadAxis::RightTrigger) == Catch::Approx(0.8f));

    Runtime().Reset();  // leave no stuck state for other tests
    CHECK_FALSE(Runtime().GamepadConnected(0));
}

namespace {
// Mirrors what InputSceneSystem::FeedDevices does for one gamepad: roll the
// device and copy the raw snapshot state onto its controls.
void FeedPad(DeviceManager& devices, GamepadDevice& pad, const GamepadSnapshot& s, InputTime t) {
    devices.BeginFrame();
    pad.SetButton(GamepadButton::South, s.south, t);
    pad.SetButton(GamepadButton::East, s.east, t);
    pad.SetButton(GamepadButton::West, s.west, t);
    pad.SetButton(GamepadButton::North, s.north, t);
    pad.SetStick(GamepadAxis::LeftStick, {s.leftStickX, s.leftStickY}, t);
    pad.SetStick(GamepadAxis::RightStick, {s.rightStickX, s.rightStickY}, t);
    pad.SetTrigger(GamepadAxis::LeftTrigger, s.leftTrigger, t);
    pad.SetTrigger(GamepadAxis::RightTrigger, s.rightTrigger, t);
}
}  // namespace

TEST_CASE("Gamepad drives the Basic Player template end to end", "[input][gamepad]") {
    DeviceManager devices;
    auto padOwner = std::make_unique<GamepadDevice>("Test Pad");
    GamepadDevice* pad = padOwner.get();
    devices.Register(std::move(padOwner));

    InputActionAsset asset = BuildTemplate(InputTemplate::BasicPlayer, "Pad");
    InputInstance instance(asset, devices);
    REQUIRE(instance.EnableMap("Player"));

    // Press South (A/Cross) and push the left stick: the template binds Jump to
    // <Gamepad>/buttonSouth and Move to <Gamepad>/leftStick.
    GamepadSnapshot s;
    s.connected = true;
    s.south = true;
    s.leftStickX = 1.0f;
    s.leftStickY = 0.0f;
    FeedPad(devices, *pad, s, 1.0);
    instance.Update(1.0);

    CHECK(instance.IsPressed("Player", "Jump"));
    const Math::Vec2 move = instance.ReadVector2("Player", "Move");
    CHECK(move.x == Catch::Approx(1.0f).margin(0.05));

    // Release South and center the stick: Jump releases, Move returns to rest.
    GamepadSnapshot rest;
    rest.connected = true;
    FeedPad(devices, *pad, rest, 2.0);
    instance.Update(2.0);
    CHECK_FALSE(instance.IsPressed("Player", "Jump"));
    const Math::Vec2 moveRest = instance.ReadVector2("Player", "Move");
    CHECK(moveRest.x == Catch::Approx(0.0f).margin(0.05));
}
