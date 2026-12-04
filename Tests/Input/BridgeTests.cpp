#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "Luma/Core/Events.h"
#include "Luma/Input/Devices/DeviceManager.h"
#include "Luma/Input/Devices/KeyboardDevice.h"
#include "Luma/Input/Devices/MouseDevice.h"
#include "Luma/Input/Events/InputEventQueue.h"
#include "Luma/Input/Platform/PlatformInputBridge.h"

using namespace Luma;
using namespace Luma::Input;
using Catch::Approx;

TEST_CASE("Bridge registers keyboard and mouse devices", "[input][bridge]") {
    DeviceManager devices;
    InputEventQueue queue;
    PlatformInputBridge bridge(devices, queue);
    CHECK(devices.Count() == 2);
    CHECK(bridge.Keyboard() != nullptr);
    CHECK(bridge.Mouse() != nullptr);
    CHECK(devices.First(DeviceType::Keyboard) == bridge.Keyboard());
}

TEST_CASE("Bridge translates key events to device state and queue",
          "[input][bridge]") {
    DeviceManager devices;
    InputEventQueue queue;
    PlatformInputBridge bridge(devices, queue);

    Luma::KeyPressedEvent press(static_cast<int>(Key::Space), /*isRepeat=*/false);
    bridge.OnEvent(press, 1.0);

    const i32 space = bridge.Keyboard()->ControlForKey(Key::Space);
    REQUIRE(space >= 0);
    CHECK(bridge.Keyboard()->Read(static_cast<u32>(space)).ReadBool());

    InputEvent e;
    REQUIRE(queue.Pop(e));
    CHECK(e.type == InputEventType::ButtonPressed);
    CHECK(e.device == bridge.KeyboardId());
    CHECK(e.timestamp == Approx(1.0));

    Luma::KeyReleasedEvent release(static_cast<int>(Key::Space));
    bridge.OnEvent(release, 2.0);
    CHECK_FALSE(bridge.Keyboard()->Read(static_cast<u32>(space)).ReadBool());
}

TEST_CASE("Bridge ignores key auto-repeat for device state", "[input][bridge]") {
    DeviceManager devices;
    InputEventQueue queue;
    PlatformInputBridge bridge(devices, queue);

    Luma::KeyPressedEvent repeat(static_cast<int>(Key::W), /*isRepeat=*/true);
    bridge.OnEvent(repeat, 1.0);
    CHECK(queue.Empty());  // repeats produce no transition event
}

TEST_CASE("Bridge derives mouse delta from absolute positions",
          "[input][bridge]") {
    DeviceManager devices;
    InputEventQueue queue;
    PlatformInputBridge bridge(devices, queue);

    Luma::MouseMovedEvent m1(10.0f, 10.0f);
    bridge.OnEvent(m1, 1.0);  // first sample: origin, no delta
    CHECK(bridge.Mouse()->Read(bridge.Mouse()->DeltaControl()).IsZero());

    Luma::MouseMovedEvent m2(13.0f, 14.0f);
    bridge.OnEvent(m2, 2.0);
    const auto delta = bridge.Mouse()->Read(bridge.Mouse()->DeltaControl()).ReadVector2();
    CHECK(delta.x == Approx(3.0f));
    CHECK(delta.y == Approx(4.0f));
    CHECK(bridge.Mouse()->Read(bridge.Mouse()->PositionControl()).ReadVector2().x ==
          Approx(13.0f));
}

TEST_CASE("Bridge releases held controls on focus loss", "[input][bridge]") {
    DeviceManager devices;
    InputEventQueue queue;
    PlatformInputBridge bridge(devices, queue);

    Luma::KeyPressedEvent press(static_cast<int>(Key::A), false);
    bridge.OnEvent(press, 1.0);
    const i32 a = bridge.Keyboard()->ControlForKey(Key::A);
    CHECK(bridge.Keyboard()->Read(static_cast<u32>(a)).ReadBool());

    Luma::WindowLostFocusEvent lost;
    bridge.OnEvent(lost, 2.0);
    CHECK_FALSE(bridge.Keyboard()->Read(static_cast<u32>(a)).ReadBool());
}
