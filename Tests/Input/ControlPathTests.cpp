#include <catch2/catch_test_macros.hpp>

#include "Luma/Input/Controls/ControlPath.h"

using namespace Luma::Input;

TEST_CASE("ControlPath parses a device/control path", "[input][controlpath]") {
    const ControlPath p = ControlPath::Parse("<Keyboard>/w");
    REQUIRE(p.IsValid());
    CHECK(p.Layout() == "Keyboard");
    CHECK(p.Control() == "w");
    CHECK(p.Device() == DeviceType::Keyboard);
    CHECK_FALSE(p.IsWildcardDevice());
    CHECK(p.ToString() == "<Keyboard>/w");
}

TEST_CASE("ControlPath round-trips through ToString/Parse", "[input][controlpath]") {
    for (const char* s : {"<Mouse>/delta", "<Gamepad>/leftStick",
                          "<Gamepad>/buttonSouth", "<Keyboard>/leftShift"}) {
        const ControlPath p = ControlPath::Parse(s);
        REQUIRE(p.IsValid());
        CHECK(ControlPath::Parse(p.ToString()) == p);
    }
}

TEST_CASE("ControlPath supports wildcard devices", "[input][controlpath]") {
    const ControlPath p = ControlPath::Parse("<*>/submit");
    REQUIRE(p.IsValid());
    CHECK(p.IsWildcardDevice());
    CHECK(p.Device() == DeviceType::Unknown);
    CHECK(p.MatchesDevice(DeviceType::Gamepad));
    CHECK(p.MatchesDevice(DeviceType::Keyboard));
}

TEST_CASE("ControlPath matching respects the device", "[input][controlpath]") {
    const ControlPath p = ControlPath::Parse("<Gamepad>/leftTrigger");
    REQUIRE(p.IsValid());
    CHECK(p.MatchesDevice(DeviceType::Gamepad));
    CHECK_FALSE(p.MatchesDevice(DeviceType::Keyboard));
}

TEST_CASE("ControlPath rejects malformed strings", "[input][controlpath]") {
    for (const char* s : {"", "Keyboard/w", "<Keyboard>", "<Keyboard>/",
                          "<>/w", "<Keyboard>w", "</w", "<Keyboard/w"}) {
        CHECK_FALSE(ControlPath::Parse(s).IsValid());
    }
}

TEST_CASE("ControlPath accepts an unknown but well-formed layout",
          "[input][controlpath]") {
    const ControlPath p = ControlPath::Parse("<SpaceMouse>/twist");
    REQUIRE(p.IsValid());
    CHECK(p.Device() == DeviceType::Unknown);
    CHECK(p.Control() == "twist");
}

TEST_CASE("ControlPath::Make builds a valid path", "[input][controlpath]") {
    const ControlPath p = ControlPath::Make(DeviceType::Mouse, "scroll");
    REQUIRE(p.IsValid());
    CHECK(p.ToString() == "<Mouse>/scroll");
}
