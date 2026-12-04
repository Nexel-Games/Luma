#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "Luma/Input/Processors/InputProcessor.h"

using namespace Luma;
using namespace Luma::Input;
using Catch::Approx;

namespace {
InputFeature Feat(std::string type) { InputFeature f; f.type = std::move(type); return f; }
}  // namespace

TEST_CASE("Scale multiplies components", "[input][processor]") {
    InputFeature f = Feat("Scale");
    f.SetNumber("factor", 2.0);
    ProcessorFn p = Processors().Build(f);
    CHECK(p(InputValue::Float(0.5f)).ReadFloat() == Approx(1.0f));
    CHECK(p(InputValue::Vec2({1.0f, -2.0f})).ReadVector2().y == Approx(-4.0f));
}

TEST_CASE("Invert negates", "[input][processor]") {
    ProcessorFn p = Processors().Build(Feat("Invert"));
    CHECK(p(InputValue::Float(0.3f)).ReadFloat() == Approx(-0.3f));
}

TEST_CASE("Clamp bounds components", "[input][processor]") {
    InputFeature f = Feat("Clamp");
    f.SetNumber("min", 0.0);
    f.SetNumber("max", 1.0);
    ProcessorFn p = Processors().Build(f);
    CHECK(p(InputValue::Float(2.0f)).ReadFloat() == Approx(1.0f));
    CHECK(p(InputValue::Float(-1.0f)).ReadFloat() == Approx(0.0f));
}

TEST_CASE("Normalize caps magnitude at 1", "[input][processor]") {
    ProcessorFn p = Processors().Build(Feat("Normalize"));
    const auto v = p(InputValue::Vec2({3.0f, 4.0f})).ReadVector2();  // mag 5 -> unit
    CHECK(std::sqrt(v.x * v.x + v.y * v.y) == Approx(1.0f));
    // Sub-unit values pass through unchanged.
    CHECK(p(InputValue::Vec2({0.3f, 0.4f})).ReadVector2().x == Approx(0.3f));
}

TEST_CASE("Axis dead zone rescales", "[input][processor]") {
    InputFeature f = Feat("AxisDeadZone");
    f.SetNumber("min", 0.2);
    f.SetNumber("max", 0.9);
    ProcessorFn p = Processors().Build(f);
    CHECK(p(InputValue::Float(0.1f)).ReadFloat() == Approx(0.0f));   // inside dead zone
    CHECK(p(InputValue::Float(0.95f)).ReadFloat() == Approx(1.0f));  // above max
    CHECK(p(InputValue::Float(0.2f)).ReadFloat() == Approx(0.0f));   // at min boundary
}

TEST_CASE("Stick dead zone is radial", "[input][processor]") {
    InputFeature f = Feat("StickDeadZone");
    f.SetNumber("min", 0.2);
    f.SetNumber("max", 1.0);
    ProcessorFn p = Processors().Build(f);
    // Small vector inside the radius -> zero.
    CHECK(p(InputValue::Vec2({0.1f, 0.1f})).IsZero());
    // Direction preserved for an actuated stick.
    const auto v = p(InputValue::Vec2({0.6f, 0.0f})).ReadVector2();
    CHECK(v.x > 0.0f);
    CHECK(v.y == Approx(0.0f));
}

TEST_CASE("Exponent applies a response curve", "[input][processor]") {
    InputFeature f = Feat("Exponent");
    f.SetNumber("exponent", 2.0);
    ProcessorFn p = Processors().Build(f);
    CHECK(p(InputValue::Float(0.5f)).ReadFloat() == Approx(0.25f));
    CHECK(p(InputValue::Float(-0.5f)).ReadFloat() == Approx(-0.25f));  // sign preserved
}

TEST_CASE("Swizzle reorders components", "[input][processor]") {
    InputFeature f = Feat("Swizzle");
    f.SetString("order", "YX");
    ProcessorFn p = Processors().Build(f);
    const auto v = p(InputValue::Vec2({1.0f, 2.0f})).ReadVector2();
    CHECK(v.x == Approx(2.0f));
    CHECK(v.y == Approx(1.0f));
}

TEST_CASE("Processor chain applies in order", "[input][processor]") {
    InputFeature scale = Feat("Scale"); scale.SetNumber("factor", 2.0);
    InputFeature invert = Feat("Invert");
    ProcessorFn chain = Processors().BuildChain({scale, invert});
    // 0.5 -> *2 = 1.0 -> invert = -1.0
    CHECK(chain(InputValue::Float(0.5f)).ReadFloat() == Approx(-1.0f));
}

TEST_CASE("Unknown processor is identity", "[input][processor]") {
    ProcessorFn p = Processors().Build(Feat("DoesNotExist"));
    CHECK(p(InputValue::Float(0.7f)).ReadFloat() == Approx(0.7f));
}
