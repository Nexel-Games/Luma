// Advanced state and concurrency — logic state machine bindings.
//
// The state machine's transitions are the graph's own `transition_rule` nodes:
// each declares From/To/Priority/Cooldown. `logic_state_machine` evaluates them
// against the current state and the incoming event, so the rules are authored
// data rather than duplicated C++. Current state and cooldown clocks are stored
// in the graph instance's runtime state, never on the node definition.

#include <algorithm>
#include <string>

#include "BindingHelpers.h"
#include "Luma/XGraph/Graph/XGraph.h"

namespace Luma::XGraph {

namespace {

using namespace Binding;

constexpr const char* kCurrentState = "__sm.current";
constexpr const char* kClock = "__sm.clock";

std::string StateOf(const ExecutionContext& ctx) {
    auto it = ctx.State().variables.find(kCurrentState);
    return it != ctx.State().variables.end() ? it->second.AsString() : std::string();
}

void SetState(ExecutionContext& ctx, std::string state) {
    ctx.State().variables[kCurrentState] = RuntimeValue(std::move(state), "Name");
}

f64 ClockOf(const ExecutionContext& ctx) {
    auto it = ctx.State().variables.find(kClock);
    return it != ctx.State().variables.end() ? it->second.AsFloat(0.0) : 0.0;
}

std::string PropertyString(const NodeInstance& node, std::string_view name) {
    const SerialValue* p = Prop(node, name);
    return p ? p->AsString() : std::string();
}

f64 PropertyFloat(const NodeInstance& node, std::string_view name, f64 fallback) {
    const SerialValue* p = Prop(node, name);
    return p ? p->AsFloat(fallback) : fallback;
}

i64 PropertyInt(const NodeInstance& node, std::string_view name, i64 fallback) {
    const SerialValue* p = Prop(node, name);
    return p ? p->AsInt(fallback) : fallback;
}

// Candidate transition rules declared in the owning graph.
struct Rule {
    const NodeInstance* node = nullptr;
    std::string from;
    std::string to;
    i64 priority = 0;
    f64 cooldown = 0.0;
};

std::vector<Rule> RulesOf(const ExecutionContext& ctx) {
    std::vector<Rule> rules;
    for (const auto& node : ctx.GetGraph().Nodes()) {
        if (node->nodeTypeId != "xg.advanced_state_and_concurrency.transition_rule") continue;
        Rule rule;
        rule.node = node.get();
        rule.from = PropertyString(*node, "From");
        rule.to = PropertyString(*node, "To");
        rule.priority = PropertyInt(*node, "Priority", 0);
        rule.cooldown = PropertyFloat(*node, "Cooldown", 0.0);
        rules.push_back(std::move(rule));
    }
    return rules;
}

}  // namespace

void RegisterStateMachineBindings(NodeRegistry& reg) {
    auto bind = [&](std::string_view id, NodeExecuteFn fn) {
        reg.RegisterRuntimeBinding(id, std::move(fn), ImplementationStatus::RuntimeBound);
    };

    bind("xg.advanced_state_and_concurrency.logic_state_machine",
         [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
             // Advance the shared clock so cooldowns are time-based, not call-based.
             const f64 clock = ClockOf(ctx) + ctx.DeltaSeconds();
             ctx.State().variables[kClock] = RuntimeValue(clock);

             std::string current = StateOf(ctx);
             const std::string initial = PropertyString(node, "Initial");
             if (current.empty() && !initial.empty()) {
                 current = initial;
                 SetState(ctx, current);
             }

             const std::string event = GetIn(in, "Event").AsString();
             bool transitioned = false;
             if (!event.empty()) {
                 const std::vector<Rule> rules = RulesOf(ctx);
                 const Rule* best = nullptr;
                 for (const Rule& rule : rules) {
                     if (rule.to != event) continue;
                     if (!rule.from.empty() && rule.from != current) continue;
                     const std::string key = "__sm.last." + rule.from + "->" + rule.to;
                     auto lastIt = ctx.State().variables.find(key);
                     const f64 last = lastIt != ctx.State().variables.end()
                                          ? lastIt->second.AsFloat(-1e9)
                                          : -1e9;
                     if (rule.cooldown > 0.0 && clock - last < rule.cooldown) continue;
                     if (best == nullptr || rule.priority > best->priority) best = &rule;
                 }
                 if (best != nullptr && best->to != current) {
                     ctx.State().variables["__sm.last." + best->from + "->" + best->to] =
                         RuntimeValue(clock);
                     current = best->to;
                     SetState(ctx, current);
                     transitioned = true;
                 }
             }

             out["State"] = RuntimeValue(current, "Name");
             out["Transitioned"] = RuntimeValue(transitioned);
             return Ok("");
         });

    bind("xg.advanced_state_and_concurrency.enter_state",
         [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
             std::string target = PropertyString(node, "StateId");
             if (target.empty()) target = GetIn(in, "State").AsString();
             const std::string previous = StateOf(ctx);
             if (target.empty()) {
                 return ctx.Fail(node, "Enter State requires a StateId.", "XG_SM_INVALID");
             }
             SetState(ctx, target);
             out["From"] = RuntimeValue(previous, "Name");
             out["State"] = RuntimeValue(target, "Name");
             return Ok("Triggered");
         });

    bind("xg.advanced_state_and_concurrency.exit_state",
         [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
             std::string target = PropertyString(node, "StateId");
             if (target.empty()) target = GetIn(in, "State").AsString();
             const std::string current = StateOf(ctx);
             if (target.empty() || current == target) {
                 SetState(ctx, std::string());
                 out["To"] = RuntimeValue(current, "Name");
                 return Ok("Triggered");
             }
             // Nothing to exit: report the state we stayed in and stop the branch.
             out["To"] = RuntimeValue(current, "Name");
             return Ok("");
         });

    bind("xg.advanced_state_and_concurrency.transition_rule",
         [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
             const bool condition = GetIn(in, "Condition").AsBool(false);
             const std::string from = PropertyString(node, "From");
             const std::string to = PropertyString(node, "To");
             const f64 cooldown = PropertyFloat(node, "Cooldown", 0.0);
             const std::string current = StateOf(ctx);

             bool allowed = condition;
             if (!from.empty() && from != current) allowed = false;
             if (to.empty()) allowed = false;
             if (allowed && cooldown > 0.0) {
                 const std::string key = "__sm.last." + from + "->" + to;
                 auto it = ctx.State().variables.find(key);
                 const f64 last = it != ctx.State().variables.end() ? it->second.AsFloat(-1e9)
                                                                    : -1e9;
                 if (ClockOf(ctx) - last < cooldown) allowed = false;
             }
             out["Allowed"] = RuntimeValue(allowed);
             return Ok("");
         });
}

}  // namespace Luma::XGraph
