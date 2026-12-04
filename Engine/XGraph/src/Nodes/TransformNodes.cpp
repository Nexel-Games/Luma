// Vectors, rotations and transforms — completion bindings.
//
// Implements the transform/rotation nodes that remained editor-only. All maths
// matches the engine: authored rotation is Euler degrees composed Ry * Rx * Rz,
// and API::TransformValue is (position, eulerDegrees, scale).

#include "BindingHelpers.h"

#include "Luma/XGraph/Graph/XGraph.h"

namespace Luma::XGraph {

namespace {

using namespace Binding;

RuntimeValue MakeRotator(const Math::Vec3& degrees) {
    RuntimeValue v(degrees);
    v.typeId = "Rotator";
    return v;
}

Math::Vec3 AsVec3ByType(const RuntimeValue& v) {
    if (v.typeId == "Rotator") return v.AsVec3();
    return v.AsVec3();
}

Math::Quat AsQuat(const RuntimeValue& v) {
    return v.AsQuat(Math::Quat::Identity());
}

}  // namespace

void RegisterTransformBindings(NodeRegistry& reg) {
    auto bind = [&](std::string_view id, NodeExecuteFn fn) {
        reg.RegisterRuntimeBinding(id, std::move(fn), ImplementationStatus::RuntimeBound);
    };

    bind("xg.vectors_rotations_and_transforms.vector_rotate_axis",
         [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
             Math::Vec3 value = GetIn(in, "Value").AsVec3();
             Math::Vec3 axis = GetIn(in, "Axis").AsVec3({0.0f, 1.0f, 0.0f});
             f32 angle = static_cast<f32>(GetIn(in, "Angle").AsFloat(0.0));
             Math::Quat q = Math::Quat::FromAxisAngle(axis, Math::Radians(angle));
             out["Result"] = RuntimeValue(q.Rotate(value));
             return Ok("");
         });

    bind("xg.vectors_rotations_and_transforms.rotator_to_quaternion",
         [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
             Math::Vec3 euler = AsVec3ByType(GetIn(in, "Rotation"));
             out["Quat"] = RuntimeValue(EulerToQuat(euler));
             return Ok("");
         });

    bind("xg.vectors_rotations_and_transforms.quaternion_to_rotator",
         [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
             out["Rotation"] = MakeRotator(QuatToEuler(AsQuat(GetIn(in, "Quat"))));
             return Ok("");
         });

    bind("xg.vectors_rotations_and_transforms.quaternion_inverse",
         [](ExecutionContext&, const NodeInstance& node, const Inputs& in, Outputs& out) {
             Math::Quat q = AsQuat(GetIn(in, "Value"));
             bool normalize = true;
             if (const auto* p = Prop(node, "Normalize")) normalize = p->AsBool(true);
             if (normalize) q = Math::Normalize(q);
             f32 lenSq = Math::Dot(q, q);
             if (lenSq <= 1e-12f) {
                 out["Result"] = RuntimeValue(Math::Quat::Identity());
                 return Ok("");
             }
             // For a unit quaternion the inverse is the conjugate.
             out["Result"] = RuntimeValue(Math::Quat{-q.x, -q.y, -q.z, q.w});
             return Ok("");
         });

    bind("xg.vectors_rotations_and_transforms.look_rotation",
         [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
             Math::Vec3 forward = GetIn(in, "Forward").AsVec3({0.0f, 0.0f, -1.0f});
             Math::Vec3 up = GetIn(in, "Up").AsVec3({0.0f, 1.0f, 0.0f});
             if (Math::Length(forward) <= 1e-6f) {
                 out["Rotation"] = RuntimeValue(Math::Quat::Identity());
                 out["Valid"] = RuntimeValue(false);
                 return Ok("");
             }
             forward = Math::Normalize(forward);
             Math::Vec3 right = Math::Cross(up, forward);
             if (Math::Length(right) <= 1e-6f) {
                 // Forward is parallel to Up: pick any perpendicular axis.
                 Math::Vec3 fallback = std::abs(forward.y) > 0.99f ? Math::Vec3{1, 0, 0}
                                                                  : Math::Vec3{0, 1, 0};
                 right = Math::Cross(fallback, forward);
             }
             right = Math::Normalize(right);
             Math::Vec3 trueUp = Math::Cross(forward, right);

             // Basis with +Z mapped to -forward (engine/camera convention).
             Math::Mat4 rot = Math::Mat4::Identity();
             rot.m[0] = right.x;    rot.m[1] = right.y;    rot.m[2] = right.z;
             rot.m[4] = trueUp.x;   rot.m[5] = trueUp.y;   rot.m[6] = trueUp.z;
             rot.m[8] = -forward.x; rot.m[9] = -forward.y; rot.m[10] = -forward.z;

             API::TransformValue decomposed = MatrixToTransform(rot);
             out["Rotation"] = RuntimeValue(EulerToQuat(decomposed.eulerDegrees));
             out["Valid"] = RuntimeValue(true);
             return Ok("");
         });

    bind("xg.vectors_rotations_and_transforms.compose_transforms",
         [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
             API::TransformValue parent = GetIn(in, "Parent").AsTransform();
             API::TransformValue child = GetIn(in, "Child").AsTransform();
             Math::Mat4 world = TransformToMatrix(parent) * TransformToMatrix(child);
             out["World"] = RuntimeValue(MatrixToTransform(world));
             return Ok("");
         });

    bind("xg.vectors_rotations_and_transforms.inverse_transform",
         [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
             API::TransformValue value = GetIn(in, "Value").AsTransform();
             Math::Mat4 mat = TransformToMatrix(value);
             // A singular transform has no inverse; report it instead of
             // returning a fabricated matrix.
             const f32 det =
                 mat.m[0] * (mat.m[5] * mat.m[10] - mat.m[6] * mat.m[9]) -
                 mat.m[4] * (mat.m[1] * mat.m[10] - mat.m[2] * mat.m[9]) +
                 mat.m[8] * (mat.m[1] * mat.m[6] - mat.m[2] * mat.m[5]);
             if (std::abs(det) <= 1e-9f) {
                 out["Inverse"] = RuntimeValue(API::TransformValue{});
                 out["Valid"] = RuntimeValue(false);
                 return Ok("");
             }
             out["Inverse"] = RuntimeValue(MatrixToTransform(Math::Inverse(mat)));
             out["Valid"] = RuntimeValue(true);
             return Ok("");
         });

    bind("xg.vectors_rotations_and_transforms.transform_direction",
         [](ExecutionContext&, const NodeInstance& node, const Inputs& in, Outputs& out) {
             API::TransformValue t = GetIn(in, "Transform").AsTransform();
             Math::Vec3 dir = GetIn(in, "Direction").AsVec3();
             bool includeScale = false;
             if (const auto* p = Prop(node, "IncludeScale")) includeScale = p->AsBool(false);
             Math::Vec3 result = EulerToQuat(t.eulerDegrees).Rotate(dir);
             if (includeScale) result = {result.x * t.scale.x, result.y * t.scale.y,
                                         result.z * t.scale.z};
             out["Result"] = RuntimeValue(result);
             return Ok("");
         });

    bind("xg.vectors_rotations_and_transforms.inverse_transform_position",
         [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
             API::TransformValue t = GetIn(in, "Transform").AsTransform();
             Math::Vec3 world = GetIn(in, "World").AsVec3();
             Math::Mat4 inv = Math::Inverse(TransformToMatrix(t));
             Math::Vec3 local{inv.m[0] * world.x + inv.m[4] * world.y + inv.m[8] * world.z + inv.m[12],
                              inv.m[1] * world.x + inv.m[5] * world.y + inv.m[9] * world.z + inv.m[13],
                              inv.m[2] * world.x + inv.m[6] * world.y + inv.m[10] * world.z + inv.m[14]};
             out["Local"] = RuntimeValue(local);
             return Ok("");
         });

    bind("xg.vectors_rotations_and_transforms.relative_transform",
         [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
             API::TransformValue childWorld = GetIn(in, "ChildWorld").AsTransform();
             API::TransformValue parentWorld = GetIn(in, "ParentWorld").AsTransform();
             Math::Mat4 relative =
                 Math::Inverse(TransformToMatrix(parentWorld)) * TransformToMatrix(childWorld);
             out["Relative"] = RuntimeValue(MatrixToTransform(relative));
             return Ok("");
         });

    // --- Delegating function/delegate nodes now execute real bodies ----------
    bind("xg.functions_macros_and_signals.call_function",
         [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
             std::string name;
             if (const auto* p = Prop(node, "Function")) name = p->AsString();
             if (name.empty()) name = GetIn(in, "Function").AsString();
             std::vector<RuntimeValue> args;
             for (const auto& pin : node.inputs) {
                 if (pin.isExec || pin.name == "Function") continue;
                 args.push_back(GetIn(in, pin.name));
             }
             std::vector<RuntimeValue> results;
             if (!ctx.CallFunction(name, args, results)) {
                 out["Called"] = RuntimeValue(false);
                 out["Success"] = RuntimeValue(false);
                 return Ok("Failed");
             }
             out["Called"] = RuntimeValue(true);
             out["Success"] = RuntimeValue(true);
             usize idx = 0;
             for (const auto& pin : node.outputs) {
                 if (pin.isExec || pin.name == "Called" || pin.name == "Success") continue;
                 if (idx < results.size()) out[pin.name] = results[idx++];
             }
             return Ok("Then");
         });

    bind("xg.functions_macros_and_signals.invoke_delegate",
         [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
             RuntimeValue delegate = GetIn(in, "Delegate");
             std::vector<RuntimeValue> args;
             for (const auto& pin : node.inputs) {
                 if (pin.isExec || pin.name == "Delegate") continue;
                 args.push_back(GetIn(in, pin.name));
             }
             std::vector<RuntimeValue> results;
             if (!ctx.InvokeDelegate(delegate, args, results)) {
                 return ctx.Fail(node, "Delegate invocation failed (see diagnostics).",
                                 "XG_DELEGATE_CALL");
             }
             usize idx = 0;
             for (const auto& pin : node.outputs) {
                 if (pin.isExec) continue;
                 if (idx < results.size()) out[pin.name] = results[idx++];
             }
             return Ok("Then");
         });

    bind("xg.functions_macros_and_signals.call_macro",
         [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
             std::string name;
             if (const auto* p = Prop(node, "Macro")) name = p->AsString();
             if (name.empty()) name = GetIn(in, "Macro").AsString();
             std::vector<RuntimeValue> args;
             for (const auto& pin : node.inputs) {
                 if (pin.isExec || pin.name == "Macro") continue;
                 args.push_back(GetIn(in, pin.name));
             }
             std::vector<RuntimeValue> results;
             if (!ctx.CallFunction(name, args, results)) {
                 return ctx.Fail(node, "Macro '" + name + "' could not be executed.",
                                 "XG_MACRO_CALL");
             }
             usize idx = 0;
             for (const auto& pin : node.outputs) {
                 if (pin.isExec) continue;
                 if (idx < results.size()) out[pin.name] = results[idx++];
             }
             return Ok("Then");
         });

    bind("xg.functions_macros_and_signals.make_delegate",
         [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
             std::string name = GetIn(in, "Function").AsString();
             if (name.empty()) {
                 if (const auto* p = Prop(node, "Function")) name = p->AsString();
             }
             GraphId graph = ctx.GetGraph().Id();
             if (const auto* p = Prop(node, "Graph")) {
                 graph = static_cast<GraphId>(p->AsInt(static_cast<i64>(graph)));
             }
             out["Delegate"] = ExecutionContext::MakeDelegate(graph, name);
             return Ok("");
         });
}

}  // namespace Luma::XGraph
