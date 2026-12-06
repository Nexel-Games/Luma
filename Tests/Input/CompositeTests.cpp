#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "Luma/Input/Composites/CompositeEvaluator.h"

using namespace Luma;
using namespace Luma::Input;
using Catch::Approx;

namespace {
PartValue PV(std::string name, f32 v) { return {std::move(name), InputValue::Float(v)}; }
}  // namespace

TEST_CASE("1D axis composite yields signed value", "[input][composite]") {
    auto axis = Composites().Build("1DAxis");
    REQUIRE(axis != nullptr);
    CHECK(axis->Evaluate({PV("negative", 1), PV("positive", 0)}).ReadFloat() == Approx(-1.0f));
    CHECK(axis->Evaluate({PV("negative", 0), PV("positive", 1)}).ReadFloat() == Approx(1.0f));
    CHECK(axis->Evaluate({PV("negative", 0), PV("positive", 0)}).ReadFloat() == Approx(0.0f));
    // Opposing controls both active -> 0 by default (neither wins).
    CHECK(axis->Evaluate({PV("negative", 1), PV("positive", 1)}).ReadFloat() == Approx(0.0f));
}

TEST_CASE("2D vector composite normalizes diagonals", "[input][composite]") {
    auto vec = Composites().Build("2DVector");
    REQUIRE(vec != nullptr);
    // Up only.
    CHECK(vec->Evaluate({PV("up", 1), PV("down", 0), PV("left", 0), PV("right", 0)})
              .ReadVector2()
              .y == Approx(1.0f));
    // Up+Right diagonal normalized to unit length.
    const auto d = vec->Evaluate({PV("up", 1), PV("down", 0), PV("left", 0), PV("right", 1)})
                       .ReadVector2();
    CHECK(std::sqrt(d.x * d.x + d.y * d.y) == Approx(1.0f));
    CHECK(d.x == Approx(d.y));
}

TEST_CASE("2D vector opposing controls cancel", "[input][composite]") {
    auto vec = Composites().Build("2DVector");
    const auto v = vec->Evaluate({PV("up", 1), PV("down", 1), PV("left", 1), PV("right", 1)})
                       .ReadVector2();
    CHECK(v.x == Approx(0.0f));
    CHECK(v.y == Approx(0.0f));
}

TEST_CASE("3D vector composite uses six directions", "[input][composite]") {
    auto vec = Composites().Build("3DVector");
    REQUIRE(vec != nullptr);
    const auto v = vec->Evaluate({PV("up", 1), PV("down", 0), PV("left", 0),
                                  PV("right", 1), PV("forward", 1), PV("backward", 0)})
                       .ReadVector3();
    CHECK(v.x == Approx(1.0f));
    CHECK(v.y == Approx(1.0f));
    CHECK(v.z == Approx(1.0f));
}

TEST_CASE("One-modifier composite gates the binding", "[input][composite]") {
    auto mod = Composites().Build("OneModifier");
    REQUIRE(mod != nullptr);
    CHECK(mod->Evaluate({PV("modifier", 0), PV("binding", 1)}).ReadFloat() == Approx(0.0f));
    CHECK(mod->Evaluate({PV("modifier", 1), PV("binding", 1)}).ReadFloat() == Approx(1.0f));
}

TEST_CASE("Two-modifier composite requires both", "[input][composite]") {
    auto mod = Composites().Build("TwoModifiers");
    REQUIRE(mod != nullptr);
    CHECK(mod->Evaluate({PV("modifier1", 1), PV("modifier2", 0), PV("binding", 1)})
              .ReadFloat() == Approx(0.0f));
    CHECK(mod->Evaluate({PV("modifier1", 1), PV("modifier2", 1), PV("binding", 1)})
              .ReadFloat() == Approx(1.0f));
}

TEST_CASE("Unknown composite type returns null", "[input][composite]") {
    CHECK(Composites().Build("Nonexistent") == nullptr);
}
