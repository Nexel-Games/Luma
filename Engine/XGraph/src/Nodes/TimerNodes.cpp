// Time, timers and latent tasks — timer bindings.
//
// Timers own a real delegate: when a timer elapses the host's TickLatent call
// invokes that delegate's function body. Handles are stable ids in the graph
// instance's runtime state, so two graph instances never share timers.
// Async-task / timeline / event-wait nodes are not bound here: they require a
// TaskRef, TimelineRef or event bus value type the engine does not define.

#include <algorithm>
#include <string>

#include "BindingHelpers.h"

namespace Luma::XGraph {

namespace {

using namespace Binding;

u32 HandleOf(const RuntimeValue& value) {
    const i64 raw = value.AsInt(0);
    return raw > 0 ? static_cast<u32>(raw) : 0u;
}

GraphRuntimeState::TimerRecord* FindTimer(ExecutionContext& ctx, u32 handle) {
    auto it = ctx.State().timers.find(handle);
    return it != ctx.State().timers.end() ? &it->second : nullptr;
}

}  // namespace

void RegisterTimerBindings(NodeRegistry& reg) {
    auto bind = [&](std::string_view id, NodeExecuteFn fn) {
        reg.RegisterRuntimeBinding(id, std::move(fn), ImplementationStatus::RuntimeBound);
    };

    bind("xg.time_timers_latent_tasks.set_timer",
         [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
             const f64 duration = GetIn(in, "Duration").AsFloat(1.0);
             RuntimeValue callback = GetIn(in, "Callback");
             if (!ExecutionContext::IsDelegate(callback)) {
                 return ctx.Fail(node,
                                 "Set Timer requires a Callback delegate (connect a Make "
                                 "Delegate node).",
                                 "XG_TIMER_NO_CALLBACK");
             }
             bool looping = false;
             if (const auto* p = Prop(node, "Loop")) looping = p->AsBool(false);

             GraphRuntimeState::TimerRecord timer;
             timer.id = ctx.State().nextTimerId++;
             timer.duration = std::max(0.0, duration);
             timer.looping = looping;
             timer.callback = std::move(callback);
             const u32 id = timer.id;
             ctx.State().timers[id] = std::move(timer);

             out["Handle"] = RuntimeValue(static_cast<i64>(id));
             return Ok("Started");
         });

    bind("xg.time_timers_latent_tasks.clear_timer",
         [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
             const u32 handle = HandleOf(GetIn(in, "Handle"));
             const bool wasActive = FindTimer(ctx, handle) != nullptr;
             ctx.State().timers.erase(handle);
             out["WasActive"] = RuntimeValue(wasActive);
             return Ok("Completed");
         });

    bind("xg.time_timers_latent_tasks.pause_timer",
         [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
             if (auto* timer = FindTimer(ctx, HandleOf(GetIn(in, "Handle")))) {
                 timer->paused = true;
                 out["Paused"] = RuntimeValue(true);
                 return Ok("Completed");
             }
             return ctx.Fail(node, "Pause Timer: handle not found.", "XG_TIMER_NOT_FOUND");
         });

    bind("xg.time_timers_latent_tasks.resume_timer",
         [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
             if (auto* timer = FindTimer(ctx, HandleOf(GetIn(in, "Handle")))) {
                 timer->paused = false;
                 out["Resumed"] = RuntimeValue(true);
                 return Ok("Completed");
             }
             return ctx.Fail(node, "Resume Timer: handle not found.", "XG_TIMER_NOT_FOUND");
         });

    bind("xg.time_timers_latent_tasks.wait_until",
         [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs&) {
             RuntimeValue condition = GetIn(in, "Condition");
             if (!ExecutionContext::IsDelegate(condition)) {
                 return ctx.Fail(node,
                                 "Wait Until requires a Condition delegate (connect a Make "
                                 "Delegate node).",
                                 "XG_WAIT_NO_CONDITION");
             }
             f64 poll = 0.0;
             f64 timeout = -1.0;
             if (const auto* p = Prop(node, "Poll")) poll = p->AsFloat(0.0);
             if (const auto* p = Prop(node, "Timeout")) timeout = p->AsFloat(-1.0);
             ctx.AddConditionalWait(node.nodeId, std::move(condition), poll, timeout);
             return NodeExecutionResult{true, "", true, {}};
         });
}

}  // namespace Luma::XGraph
