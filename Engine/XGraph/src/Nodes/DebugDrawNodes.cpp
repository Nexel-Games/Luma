// Debug, logs and graph profiler — debug-draw and profile-scope bindings.
//
// Shapes are added to the engine's process-wide DebugDraw drawer, which the
// host clears once per frame after building the scene view. Profile scopes go
// to Luma::Profiling's global profiler (visible in the editor stats overlay).

#include "BindingHelpers.h"

#include "Luma/Profiling/Profiler.h"
#include "Luma/RHI/DebugDraw.h"

namespace Luma::XGraph {

namespace {

using namespace Binding;

Math::Vec3 ColorOf(const NodeInstance& node) {
    if (const auto* p = Prop(node, "Color")) {
        const API::ColorValue c = ParseColor(p->AsString(), {1.0f, 1.0f, 0.0f, 1.0f});
        return {c.r, c.g, c.b};
    }
    return {1.0f, 1.0f, 0.0f};
}

}  // namespace

void RegisterDebugDrawBindings(NodeRegistry& reg) {
    auto bind = [&](std::string_view id, NodeExecuteFn fn) {
        reg.RegisterRuntimeBinding(id, std::move(fn), ImplementationStatus::RuntimeBound);
    };

    bind("xg.debug_logs_and_graph_profiler.draw_debug_line",
         [](ExecutionContext&, const NodeInstance& node, const Inputs& in, Outputs& out) {
             const Math::Vec3 start = GetIn(in, "Start").AsVec3();
             const Math::Vec3 end = GetIn(in, "End").AsVec3();
             DebugDrawer().Line(start, end, ColorOf(node), DebugDraw::Mode::DepthTested);
             out["Drawn"] = RuntimeValue(true);
             return Ok("Then");
         });

    bind("xg.debug_logs_and_graph_profiler.draw_debug_sphere",
         [](ExecutionContext&, const NodeInstance& node, const Inputs& in, Outputs& out) {
             const Math::Vec3 center = GetIn(in, "Center").AsVec3();
             const f32 radius = static_cast<f32>(GetIn(in, "Radius").AsFloat(0.5));
             u32 segments = 16;
             if (const auto* p = Prop(node, "Segments")) {
                 segments = static_cast<u32>(std::clamp<i64>(p->AsInt(16), 4, 128));
             }
             DebugDrawer().Sphere(center, radius, ColorOf(node), DebugDraw::Mode::DepthTested,
                                  segments);
             out["Drawn"] = RuntimeValue(true);
             return Ok("Then");
         });

    bind("xg.debug_logs_and_graph_profiler.draw_debug_box",
         [](ExecutionContext&, const NodeInstance& node, const Inputs& in, Outputs& out) {
             const Math::Vec3 center = GetIn(in, "Center").AsVec3();
             const Math::Vec3 extents = GetIn(in, "Extents").AsVec3({0.5f, 0.5f, 0.5f});
             const Math::Quat rotation = GetIn(in, "Rotation").AsQuat(Math::Quat::Identity());
             const Math::Mat4 transform = Math::Translate(center) * rotation.ToMat4();
             DebugDrawer().OrientedBox(transform, extents, ColorOf(node),
                                       DebugDraw::Mode::DepthTested);
             out["Drawn"] = RuntimeValue(true);
             return Ok("Then");
         });

    bind("xg.debug_logs_and_graph_profiler.begin_profile_scope",
         [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
             std::string name = GetIn(in, "Name").AsString();
             if (name.empty()) name = "XGraph Scope";
             Profiling::Global().PushScope(name);
             out["Handle"] = RuntimeValue(std::move(name), "ProfileScopeHandle");
             return Ok("Then");
         });

    bind("xg.debug_logs_and_graph_profiler.end_profile_scope",
         [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
             const std::string handle = GetIn(in, "Handle").AsString();
             Profiling::Profiler& profiler = Profiling::Global();
             if (!profiler.InFrame()) {
                 out["Closed"] = RuntimeValue(false);
                 return ctx.Fail(node,
                                 "End Profile Scope ran outside a profiled frame; the scope "
                                 "was never recorded.",
                                 "XG_PROFILE_SCOPE");
             }
             profiler.PopScope();
             out["Closed"] = RuntimeValue(true);
             return Ok("Then");
         });
}

}  // namespace Luma::XGraph
