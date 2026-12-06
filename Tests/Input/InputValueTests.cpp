#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "Luma/Input/Core/InputValue.h"

using namespace Luma::Input;
using Catch::Approx;

TEST_CASE("InputValue preserves analog precision", "[input][value]") {
    const InputValue v = InputValue::Float(0.137f);
    CHECK(v.Type() == InputValueType::Float);
    CHECK(v.ReadFloat() == Approx(0.137f));
    // Not collapsed to boolean (spec §7).
    CHECK(v.ReadBool(0.5f) == false);
    CHECK(InputValue::Float(0.9f).ReadBool(0.5f) == true);
}

TEST_CASE("InputValue vector magnitude and reads", "[input][value]") {
    const InputValue v = InputValue::Vec2({3.0f, 4.0f});
    CHECK(v.Magnitude() == Approx(5.0f));
    CHECK(v.ReadVector2().x == Approx(3.0f));
    CHECK(v.ReadVector2().y == Approx(4.0f));
    // ReadFloat on a vector yields its magnitude (documented conversion).
    CHECK(v.ReadFloat() == Approx(5.0f));
    // ReadBool on a vector tests magnitude against the press point.
    CHECK(v.ReadBool(0.5f) == true);
}

TEST_CASE("InputValue bool semantics", "[input][value]") {
    CHECK(InputValue::Bool(true).ReadBool() == true);
    CHECK(InputValue::Bool(false).ReadBool() == false);
    CHECK(InputValue::Bool(true).ReadFloat() == Approx(1.0f));
    CHECK(InputValue::Bool(false).IsZero());
    CHECK_FALSE(InputValue::Bool(true).IsZero());
}

TEST_CASE("InputValue natural value types", "[input][value]") {
    CHECK(NaturalValueType(ControlType::Button) == InputValueType::Bool);
    CHECK(NaturalValueType(ControlType::Analog) == InputValueType::Float);
    CHECK(NaturalValueType(ControlType::Stick) == InputValueType::Vector2);
    CHECK(NaturalValueType(ControlType::Delta) == InputValueType::Vector2);
    CHECK(NaturalValueType(ControlType::Vector3) == InputValueType::Vector3);
}

TEST_CASE("InputValue component count", "[input][value]") {
    CHECK(ComponentCount(InputValueType::None) == 0);
    CHECK(ComponentCount(InputValueType::Bool) == 1);
    CHECK(ComponentCount(InputValueType::Vector2) == 2);
    CHECK(ComponentCount(InputValueType::Vector3) == 3);
}
