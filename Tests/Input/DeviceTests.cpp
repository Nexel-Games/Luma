#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <memory>

#include "Luma/Input/Devices/DeviceManager.h"
#include "Luma/Input/Devices/GamepadDevice.h"
#include "Luma/Input/Devices/KeyboardDevice.h"
#include "Luma/Input/Devices/MouseDevice.h"
#include "Luma/Input/Devices/VirtualDevice.h"

using namespace Luma;
using namespace Luma::Input;
using Catch::Approx;

TEST_CASE("Keyboard exposes keys and tracks press/release", "[input][device]") {
    KeyboardDevice kb;
    const i32 w = kb.ControlForKey(Key::W);
    REQUIRE(w >= 0);
    CHECK(kb.ControlAt(static_cast<u32>(w))->name == "w");

    kb.BeginFrame();
    kb.SetKey(Key::W, true, 1.0);
    CHECK(kb.Read(static_cast<u32>(w)).ReadBool());
    CHECK_FALSE(kb.ReadPrevious(static_cast<u32>(w)).ReadBool());  // edge detectable

    kb.BeginFrame();
    kb.SetKey(Key::W, false, 2.0);
    CHECK_FALSE(kb.Read(static_cast<u32>(w)).ReadBool());
    CHECK(kb.ReadPrevious(static_cast<u32>(w)).ReadBool());
}

TEST_CASE("Mouse delta accumulates and resets each frame", "[input][device]") {
    MouseDevice mouse;
    mouse.BeginFrame();
    mouse.AddDelta({2.0f, 3.0f}, 1.0);
    mouse.AddDelta({1.0f, -1.0f}, 1.0);
    const auto d = mouse.Read(mouse.DeltaControl()).ReadVector2();
    CHECK(d.x == Approx(3.0f));
    CHECK(d.y == Approx(2.0f));

    mouse.BeginFrame();  // delta is per-update; clears
    CHECK(mouse.Read(mouse.DeltaControl()).ReadVector2().x == Approx(0.0f));
    CHECK(mouse.Read(mouse.DeltaControl()).ReadVector2().y == Approx(0.0f));
}

TEST_CASE("Mouse position is absolute and persists", "[input][device]") {
    MouseDevice mouse;
    mouse.SetPosition({100.0f, 50.0f}, 1.0);
    mouse.BeginFrame();
    CHECK(mouse.Read(mouse.PositionControl()).ReadVector2().x == Approx(100.0f));
}

TEST_CASE("Gamepad exposes sticks, triggers and buttons", "[input][device]") {
    GamepadDevice pad;
    pad.SetStick(GamepadAxis::LeftStick, {0.5f, -0.25f}, 1.0);
    pad.SetTrigger(GamepadAxis::RightTrigger, 0.8f, 1.0);
    pad.SetButton(GamepadButton::South, true, 1.0);

    CHECK(pad.Read(pad.LeftStickControl()).ReadVector2().x == Approx(0.5f));
    CHECK(pad.Read(pad.RightTriggerControl()).ReadFloat() == Approx(0.8f));
    const i32 south = pad.ControlForButton(GamepadButton::South);
    REQUIRE(south >= 0);
    CHECK(pad.Read(static_cast<u32>(south)).ReadBool());
    // No haptic capability claimed without a backend (spec §46).
    CHECK_FALSE(pad.Capabilities().hasHaptics);
}

TEST_CASE("DeviceManager assigns ids and enumerates", "[input][device][manager]") {
    DeviceManager mgr;
    const DeviceId kb = mgr.Register(std::make_unique<KeyboardDevice>());
    const DeviceId mouse = mgr.Register(std::make_unique<MouseDevice>());
    CHECK(kb != DeviceId::Invalid);
    CHECK(kb != mouse);
    CHECK(mgr.Count() == 2);
    CHECK(mgr.Find(kb) != nullptr);
    CHECK(mgr.First(DeviceType::Mouse) != nullptr);
    CHECK(mgr.ConnectedDevices().size() == 2);
}

TEST_CASE("DeviceManager disconnect resets state and fires events",
          "[input][device][manager]") {
    DeviceManager mgr;
    int connects = 0, disconnects = 0, removes = 0;
    mgr.Subscribe([&](DeviceId, DeviceChange c) {
        if (c == DeviceChange::Connected) ++connects;
        else if (c == DeviceChange::Disconnected) ++disconnects;
        else if (c == DeviceChange::Removed) ++removes;
    });

    auto device = std::make_unique<KeyboardDevice>();
    KeyboardDevice* raw = device.get();
    const DeviceId id = mgr.Register(std::move(device));
    CHECK(connects == 1);

    raw->SetKey(Key::Space, true, 1.0);
    const i32 space = raw->ControlForKey(Key::Space);
    CHECK(raw->Read(static_cast<u32>(space)).ReadBool());

    mgr.SetConnected(id, false, 2.0);  // disconnect: no stuck inputs (spec §6)
    CHECK(disconnects == 1);
    CHECK_FALSE(raw->IsConnected());
    CHECK_FALSE(raw->Read(static_cast<u32>(space)).ReadBool());

    mgr.SetConnected(id, true, 3.0);  // reconnect keeps layout
    CHECK(connects == 2);
    CHECK(raw->ControlForKey(Key::Space) == space);

    mgr.Remove(id);
    CHECK(removes == 1);
    CHECK(mgr.Count() == 0);
    CHECK(mgr.Find(id) == nullptr);
}

TEST_CASE("VirtualDevice builds an arbitrary layout", "[input][device]") {
    VirtualDevice dev("Test Pad");
    const u32 axis = dev.DefineControl("throttle", "Throttle", ControlType::Analog);
    dev.Write(axis, InputValue::Float(0.42f), 1.0);
    CHECK(dev.Type() == DeviceType::Virtual);
    CHECK(dev.Read(axis).ReadFloat() == Approx(0.42f));
}
