#include <catch2/catch_test_macros.hpp>

#include "Luma/XGraph/Core/XGraphRegistry.h"
#include "Luma/XGraph/Graph/XGraph.h"
#include "Luma/XGraph/Types/TypeRegistry.h"
#include "Luma/XGraph/Validation/ConnectionValidator.h"

using namespace Luma::XGraph;

TEST_CASE("XGraph TypeRegistry inheritance and compatibility", "[xgraph][types]") {
    const auto& types = TypeRegistry::Default();
    REQUIRE(types.IsSubtypeOf("CharacterRef", "ActorRef"));
    REQUIRE(types.IsSubtypeOf("CharacterRef", "ObjectRef"));
    REQUIRE(types.IsSubtypeOf("CameraComponentRef", "ComponentRef"));
    REQUIRE(!types.IsSubtypeOf("Float", "ActorRef"));

    REQUIRE(types.ArePinsCompatible("CharacterRef", ContainerKind::None, "ActorRef", ContainerKind::None));
    REQUIRE(!types.ArePinsCompatible("Float", ContainerKind::None, "ActorRef", ContainerKind::None));
    REQUIRE(!types.ArePinsCompatible("Exec", ContainerKind::None, "Bool", ContainerKind::None));
    REQUIRE(!types.ArePinsCompatible("Pose", ContainerKind::None, "Float", ContainerKind::None));

    // A Get Action Value output (typed ActionValue, but carrying a concrete
    // Bool/Float/Vector at runtime) may drive numeric, boolean and vector inputs,
    // so a controller graph can wire "Move" straight into Add Movement Input.
    REQUIRE(types.ArePinsCompatible("ActionValue", ContainerKind::None, "Vector3", ContainerKind::None));
    REQUIRE(types.ArePinsCompatible("ActionValue", ContainerKind::None, "Vector2", ContainerKind::None));
    REQUIRE(types.ArePinsCompatible("ActionValue", ContainerKind::None, "Float", ContainerKind::None));
    REQUIRE(types.ArePinsCompatible("ActionValue", ContainerKind::None, "Bool", ContainerKind::None));
    // It is not a free pass to unrelated reference/string pins.
    REQUIRE(!types.ArePinsCompatible("ActionValue", ContainerKind::None, "ActorRef", ContainerKind::None));
    REQUIRE(!types.ArePinsCompatible("ActionValue", ContainerKind::None, "String", ContainerKind::None));
}

TEST_CASE("XGraph ConnectionValidator rejects invalid links and pure cycles", "[xgraph][validation]") {
    const auto& reg = NodeRegistry::Default();
    Graph g(1, "ValidationTest");

    auto* begin = g.AddNode(reg, "xg.lifecycle_and_engine_events.begin_play");
    auto* branch = g.AddNode(reg, "xg.flow_and_execution.branch");
    auto* add1 = g.AddNode(reg, "xg.scalar_math_and_trigonometry.add");
    auto* add2 = g.AddNode(reg, "xg.scalar_math_and_trigonometry.add");
    REQUIRE(begin);
    REQUIRE(branch);
    REQUIRE(add1);
    REQUIRE(add2);

    // Reject Exec -> Bool
    auto execOut = begin->FindPinByName("Triggered", PinDirection::Output);
    auto condIn = branch->FindPinByName("Condition", PinDirection::Input);
    auto chkBad = ConnectionValidator::CanConnect(g, execOut->pinId, condIn->pinId);
    REQUIRE(!chkBad.allowed);
    REQUIRE(chkBad.reason.find("Expected:") != std::string::npos);

    // Accept Exec -> Exec
    auto branchIn = branch->FindPinByName("In", PinDirection::Input);
    auto chkGood = ConnectionValidator::CanConnect(g, execOut->pinId, branchIn->pinId);
    REQUIRE(chkGood.allowed);
    REQUIRE(g.Connect(execOut->pinId, branchIn->pinId));

    // Reject pure data cycle: add1 -> add2 -> add1
    REQUIRE(g.ConnectByNodePin(add1->nodeId, "Value", add2->nodeId, "A"));
    auto r2 = add2->FindPinByName("Value", PinDirection::Output);
    auto a1 = add1->FindPinByName("A", PinDirection::Input);
    auto chkCycle = ConnectionValidator::CanConnect(g, r2->pinId, a1->pinId);
    REQUIRE(!chkCycle.allowed);
}

TEST_CASE("XGraph wildcard resolution and dynamic pins", "[xgraph][wildcard][dynamic]") {
    const auto& reg = NodeRegistry::Default();
    Graph g(1, "DynamicTest");

    auto* seq = g.AddNode(reg, "xg.flow_and_execution.sequence");
    REQUIRE(seq);
    Luma::usize initialOuts = seq->outputs.size();
    PinId dynPin = g.AddDynamicPin(reg, seq->nodeId, PinDirection::Output);
    REQUIRE(dynPin != kInvalidPinId);
    REQUIRE(seq->outputs.size() == initialOuts + 1);
    REQUIRE(g.RemoveDynamicPin(seq->nodeId, dynPin));
    REQUIRE(seq->outputs.size() == initialOuts);

    // Wildcard resolution: connect LiteralFloat -> Equal.A -> Equal.A resolves to Double
    auto* lit = g.AddNode(reg, "xg.variables_literals_and_type_operations.literal_float");
    auto* eq = g.AddNode(reg, "xg.boolean_comparison_and_conversions.equal");
    REQUIRE(lit);
    REQUIRE(eq);
    REQUIRE(g.ConnectByNodePin(lit->nodeId, "Value", eq->nodeId, "A"));
    REQUIRE(eq->FindPinByName("A", PinDirection::Input)->EffectiveTypeId() == "Double");
    REQUIRE(eq->FindPinByName("B", PinDirection::Input)->EffectiveTypeId() == "Double");

    // Disconnecting resets wildcard back to T
    g.BreakPinLinks(eq->FindPinByName("A", PinDirection::Input)->pinId);
    REQUIRE(eq->FindPinByName("A", PinDirection::Input)->EffectiveTypeId() == "T");
}

#include "Luma/Serialization/SerialValue.h"
#include "Luma/XGraph/Runtime/RuntimeValues.h"

TEST_CASE("XGraph pin defaults: numeric arrays convert to vector runtime values", "[xgraph][runtime]") {
    auto arr = [](std::initializer_list<double> xs) {
        Luma::SerialValue a = Luma::SerialValue::MakeArray();
        for (double x : xs) a.PushBack(Luma::SerialValue(x));
        return a;
    };
    const Luma::Math::Vec3 v3 = RuntimeValue::FromSerialValue(arr({2.0, 5.0, -1.5}), "Vector3").AsVec3();
    CHECK(v3.x == 2.0f);
    CHECK(v3.y == 5.0f);
    CHECK(v3.z == -1.5f);
    const Luma::Math::Vec2 v2 = RuntimeValue::FromSerialValue(arr({0.25, 4.0}), "Vector2").AsVec2();
    CHECK(v2.x == 0.25f);
    CHECK(v2.y == 4.0f);
    const Luma::Math::Vec4 v4 = RuntimeValue::FromSerialValue(arr({1, 2, 3, 4}), "Vector4").AsVec4();
    CHECK(v4.w == 4.0f);
    const Luma::Math::Quat q = RuntimeValue::FromSerialValue(arr({0, 0, 0.6, 0.8}), "Quat").AsQuat();
    CHECK(q.z == 0.6f);
    CHECK(q.w == 0.8f);
    // Integer elements (as JSON writes whole numbers) are accepted too.
    Luma::SerialValue ints = Luma::SerialValue::MakeArray();
    for (Luma::i64 i : {1, 2, 3}) ints.PushBack(Luma::SerialValue(i));
    CHECK(RuntimeValue::FromSerialValue(ints, "Vector3").AsVec3().z == 3.0f);
    // Wrong arity or non-numeric elements are not silently coerced.
    CHECK(RuntimeValue::FromSerialValue(arr({1, 2}), "Vector3").AsVec3({9, 9, 9}).x == 9.0f);
}
