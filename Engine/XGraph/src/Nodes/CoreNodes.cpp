#include "Luma/XGraph/Nodes/BuiltinNodes.h"

#include <algorithm>
#include <cmath>
#include <sstream>

#include "Luma/Core/Log.h"
#include "Luma/XGraph/Graph/XGraph.h"
#include "Luma/XGraph/Types/TypeConversion.h"

namespace Luma::XGraph {

namespace {

using Inputs = std::unordered_map<std::string, RuntimeValue>;
using Outputs = std::unordered_map<std::string, RuntimeValue>;

RuntimeValue GetIn(const Inputs& in, std::string_view key, RuntimeValue fallback = {}) {
    auto it = in.find(std::string(key));
    return it != in.end() ? it->second : std::move(fallback);
}

NodeExecutionResult Ok(std::string next = "Then") {
    return {true, std::move(next), false, {}};
}

}  // namespace

void RegisterCoreExecutionBindings(NodeRegistry& reg) {
    auto bind = [&](std::string_view id, NodeExecuteFn fn) {
        reg.RegisterRuntimeBinding(id, std::move(fn), ImplementationStatus::RuntimeBound);
    };

    // --- Lifecycle & Events ---
    for (const char* ev : {
        "xg.lifecycle_and_engine_events.begin_play",
        "xg.lifecycle_and_engine_events.end_play",
        "xg.lifecycle_and_engine_events.tick",
        "xg.lifecycle_and_engine_events.fixed_tick",
        "xg.lifecycle_and_engine_events.custom_event",
        "xg.lifecycle_and_engine_events.timer_fired",
        "xg.lifecycle_and_engine_events.begin_overlap",
        "xg.lifecycle_and_engine_events.end_overlap",
        "xg.lifecycle_and_engine_events.hit",
        "xg.lifecycle_and_engine_events.world_ready"
    }) {
        bind(ev, [](ExecutionContext& ctx, const NodeInstance&, const Inputs&, Outputs& out) {
            out["DeltaSeconds"] = RuntimeValue(ctx.DeltaSeconds());
            out["FixedDelta"] = RuntimeValue(ctx.DeltaSeconds());
            return Ok("Triggered");
        });
    }

    // --- Flow Control ---
    bind("xg.flow_and_execution.branch", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs&) {
        bool cond = GetIn(in, "Condition").AsBool(false);
        return Ok(cond ? "True" : "False");
    });

    bind("xg.flow_and_execution.sequence", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs&, Outputs&) {
        for (const auto& outPin : node.outputs) {
            if (!outPin.isExec) continue;
            ctx.ExecuteFromNode(node.nodeId, outPin.name);
        }
        return Ok("");
    });

    bind("xg.flow_and_execution.switch_integer", [](ExecutionContext&, const NodeInstance& node, const Inputs& in, Outputs&) {
        i64 val = GetIn(in, "Value").AsInt(0);
        std::string target = "Case " + std::to_string(val);
        if (node.FindPinByName(target, PinDirection::Output)) return Ok(target);
        return Ok("Default");
    });

    bind("xg.flow_and_execution.switch_string", [](ExecutionContext&, const NodeInstance& node, const Inputs& in, Outputs&) {
        std::string val = GetIn(in, "Value").AsString();
        std::string target = "Case " + val;
        if (node.FindPinByName(target, PinDirection::Output)) return Ok(target);
        return Ok("Default");
    });

    bind("xg.flow_and_execution.select", [](ExecutionContext&, const NodeInstance& node, const Inputs& in, Outputs& out) {
        i64 idx = GetIn(in, "Index").AsInt(0);
        i64 optIdx = 0;
        for (const auto& p : node.inputs) {
            if (p.name == "Index" || p.isExec) continue;
            if (optIdx == idx) {
                out["Value"] = GetIn(in, p.name);
                return Ok("");
            }
            ++optIdx;
        }
        return Ok("");
    });

    bind("xg.flow_and_execution.select_bool", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        bool c = GetIn(in, "Condition").AsBool(false);
        out["Value"] = c ? GetIn(in, "A") : GetIn(in, "B");
        return Ok("");
    });

    bind("xg.flow_and_execution.for_loop", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
        i64 first = GetIn(in, "First").AsInt(0);
        i64 last = GetIn(in, "Last").AsInt(-1);
        i64 step = 1;
        if (const auto* sp = node.GetProperty("step")) step = std::max<i64>(1, sp->AsInt(1));
        i64 maxIter = 100000;
        if (const auto* mp = node.GetProperty("maxiterations")) maxIter = mp->AsInt(100000);

        i64 count = 0;
        for (i64 i = first; i <= last; i += step) {
            if (++count > maxIter) {
                return ctx.Fail(node, "ForLoop exceeded MaxIterations", "XG_LOOP_LIMIT");
            }
            ctx.State().lastOutputs[std::to_string(node.nodeId) + ":Index"] = RuntimeValue(i);
            out["Index"] = RuntimeValue(i);
            ctx.ExecuteFromNode(node.nodeId, "Body");
            if (ctx.State().aborted) break;
        }
        return Ok("Completed");
    });

    bind("xg.flow_and_execution.for_each", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
        auto arrVal = GetIn(in, "Items");
        if (auto* arr = std::get_if<RuntimeArray>(&arrVal.data)) {
            RuntimeArray snapshot = *arr;
            for (usize i = 0; i < snapshot.size(); ++i) {
                ctx.State().lastOutputs[std::to_string(node.nodeId) + ":Item"] = snapshot[i];
                ctx.State().lastOutputs[std::to_string(node.nodeId) + ":Index"] = RuntimeValue(static_cast<i64>(i));
                out["Item"] = snapshot[i];
                out["Index"] = RuntimeValue(static_cast<i64>(i));
                ctx.ExecuteFromNode(node.nodeId, "Body");
                if (ctx.State().aborted) break;
            }
        }
        return Ok("Completed");
    });

    bind("xg.flow_and_execution.while_loop", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs&, Outputs&) {
        i64 maxIter = 100000;
        if (const auto* mp = node.GetProperty("maxiterations")) maxIter = mp->AsInt(100000);
        i64 count = 0;
        while (ctx.EvaluateInput(node, "Condition").AsBool(false)) {
            if (++count > maxIter) {
                return ctx.Fail(node, "WhileLoop exceeded MaxIterations", "XG_LOOP_LIMIT");
            }
            ctx.ExecuteFromNode(node.nodeId, "Body");
            if (ctx.State().aborted) break;
        }
        return Ok("Completed");
    });

    bind("xg.flow_and_execution.do_once", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs&, Outputs&) {
        auto& st = ctx.State().nodeState[node.nodeId];
        bool fired = st.has_value() ? std::any_cast<bool>(st) : false;
        if (fired) return Ok("");
        st = true;
        return Ok("Completed");
    });

    bind("xg.flow_and_execution.do_n", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
        i64 limit = GetIn(in, "Limit").AsInt(1);
        auto& st = ctx.State().nodeState[node.nodeId];
        i64 count = st.has_value() ? std::any_cast<i64>(st) : 0;
        if (count >= limit) return Ok("");
        ++count;
        st = count;
        out["Count"] = RuntimeValue(count);
        return Ok("Completed");
    });

    bind("xg.flow_and_execution.gate", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs&, Outputs&) {
        auto& st = ctx.State().nodeState[node.nodeId];
        bool open = st.has_value() ? std::any_cast<bool>(st) : true;
        return open ? Ok("Exit") : Ok("");
    });

    bind("xg.flow_and_execution.flip_flop", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs&, Outputs& out) {
        auto& st = ctx.State().nodeState[node.nodeId];
        bool nextA = st.has_value() ? std::any_cast<bool>(st) : true;
        st = !nextA;
        out["IsA"] = RuntimeValue(nextA);
        return Ok(nextA ? "A" : "B");
    });

    bind("xg.flow_and_execution.multi_gate", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs&, Outputs&) {
        std::vector<std::string> execOuts;
        for (const auto& p : node.outputs) {
            if (p.isExec) execOuts.push_back(p.name);
        }
        if (execOuts.empty()) return Ok("");
        auto& st = ctx.State().nodeState[node.nodeId];
        usize idx = st.has_value() ? std::any_cast<usize>(st) : 0;
        if (idx >= execOuts.size()) return Ok("");
        st = idx + 1;
        return Ok(execOuts[idx]);
    });

    bind("xg.flow_and_execution.is_valid_flow", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs&) {
        auto e = GetIn(in, "Target").AsEntity();
        return Ok(!e.IsNull() ? "Valid" : "Invalid");
    });

    // --- Variables & Literals ---
    bind("xg.variables_literals_and_type_operations.get_variable", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs&, Outputs& out) {
        std::string sym;
        if (const auto* p = node.GetProperty("symbol")) sym = p->AsString();
        if (auto it = ctx.State().variables.find(sym); it != ctx.State().variables.end()) {
            out["Value"] = it->second;
        } else if (const auto* gv = ctx.GetGraph().FindVariableByName(sym)) {
            out["Value"] = RuntimeValue::FromSerialValue(gv->defaultValue, gv->typeId);
        }
        return Ok("");
    });

    bind("xg.variables_literals_and_type_operations.set_variable", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
        std::string sym;
        if (const auto* p = node.GetProperty("symbol")) sym = p->AsString();
        RuntimeValue val = GetIn(in, "Value");
        ctx.State().variables[sym] = val;
        out["Assigned"] = val;
        return Ok("Then");
    });

    bind("xg.variables_literals_and_type_operations.literal_bool", [](ExecutionContext&, const NodeInstance& n, const Inputs&, Outputs& out) {
        bool v = n.GetProperty("value") ? n.GetProperty("value")->AsBool(false) : false;
        out["Value"] = RuntimeValue(v);
        return Ok("");
    });
    bind("xg.variables_literals_and_type_operations.literal_int", [](ExecutionContext&, const NodeInstance& n, const Inputs&, Outputs& out) {
        i64 v = n.GetProperty("value") ? n.GetProperty("value")->AsInt(0) : 0;
        out["Value"] = RuntimeValue(v);
        return Ok("");
    });
    bind("xg.variables_literals_and_type_operations.literal_float", [](ExecutionContext&, const NodeInstance& n, const Inputs&, Outputs& out) {
        f64 v = n.GetProperty("value") ? n.GetProperty("value")->AsFloat(0.0) : 0.0;
        out["Value"] = RuntimeValue(v);
        return Ok("");
    });
    bind("xg.variables_literals_and_type_operations.literal_string", [](ExecutionContext&, const NodeInstance& n, const Inputs&, Outputs& out) {
        std::string v = n.GetProperty("text") ? n.GetProperty("text")->AsString() : "";
        out["Value"] = RuntimeValue(v, "String");
        return Ok("");
    });
    bind("xg.variables_literals_and_type_operations.literal_vector3", [](ExecutionContext&, const NodeInstance& n, const Inputs&, Outputs& out) {
        f32 x = n.GetProperty("x") ? static_cast<f32>(n.GetProperty("x")->AsFloat(0.0)) : 0.0f;
        f32 y = n.GetProperty("y") ? static_cast<f32>(n.GetProperty("y")->AsFloat(0.0)) : 0.0f;
        f32 z = n.GetProperty("z") ? static_cast<f32>(n.GetProperty("z")->AsFloat(0.0)) : 0.0f;
        out["Value"] = RuntimeValue(Math::Vec3{x, y, z});
        return Ok("");
    });
    bind("xg.variables_literals_and_type_operations.get_self", [](ExecutionContext& ctx, const NodeInstance&, const Inputs&, Outputs& out) {
        out["Self"] = RuntimeValue(ctx.OwnerEntity());
        return Ok("");
    });
    bind("xg.variables_literals_and_type_operations.is_valid", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Valid"] = RuntimeValue(!GetIn(in, "Object").AsEntity().IsNull());
        return Ok("");
    });

    // --- Boolean, Comparison & Conversions ---
    bind("xg.boolean_comparison_and_conversions.boolean_and", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Result"] = RuntimeValue(GetIn(in, "A").AsBool() && GetIn(in, "B").AsBool());
        return Ok("");
    });
    bind("xg.boolean_comparison_and_conversions.boolean_or", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Result"] = RuntimeValue(GetIn(in, "A").AsBool() || GetIn(in, "B").AsBool());
        return Ok("");
    });
    bind("xg.boolean_comparison_and_conversions.boolean_not", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Result"] = RuntimeValue(!GetIn(in, "A").AsBool());
        return Ok("");
    });
    bind("xg.boolean_comparison_and_conversions.boolean_xor", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Result"] = RuntimeValue(GetIn(in, "A").AsBool() != GetIn(in, "B").AsBool());
        return Ok("");
    });
    bind("xg.boolean_comparison_and_conversions.equal", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Equal"] = RuntimeValue(GetIn(in, "A").Equals(GetIn(in, "B")));
        return Ok("");
    });
    bind("xg.boolean_comparison_and_conversions.not_equal", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Different"] = RuntimeValue(!GetIn(in, "A").Equals(GetIn(in, "B")));
        return Ok("");
    });
    bind("xg.boolean_comparison_and_conversions.less_than", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Result"] = RuntimeValue(GetIn(in, "A").AsFloat() < GetIn(in, "B").AsFloat());
        return Ok("");
    });
    bind("xg.boolean_comparison_and_conversions.less_equal", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Result"] = RuntimeValue(GetIn(in, "A").AsFloat() <= GetIn(in, "B").AsFloat());
        return Ok("");
    });
    bind("xg.boolean_comparison_and_conversions.greater_than", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Result"] = RuntimeValue(GetIn(in, "A").AsFloat() > GetIn(in, "B").AsFloat());
        return Ok("");
    });
    bind("xg.boolean_comparison_and_conversions.greater_equal", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Result"] = RuntimeValue(GetIn(in, "A").AsFloat() >= GetIn(in, "B").AsFloat());
        return Ok("");
    });
    bind("xg.boolean_comparison_and_conversions.in_range", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        f64 v = GetIn(in, "Value").AsFloat();
        out["Result"] = RuntimeValue(v >= GetIn(in, "Min").AsFloat() && v <= GetIn(in, "Max").AsFloat());
        return Ok("");
    });
    bind("xg.boolean_comparison_and_conversions.nearly_equal", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        f64 tol = GetIn(in, "Tolerance").AsFloat(1e-5);
        out["Equal"] = RuntimeValue(std::abs(GetIn(in, "A").AsFloat() - GetIn(in, "B").AsFloat()) <= tol);
        return Ok("");
    });
    bind("xg.boolean_comparison_and_conversions.clamp", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        f64 v = GetIn(in, "Value").AsFloat();
        f64 mn = GetIn(in, "Min").AsFloat();
        f64 mx = GetIn(in, "Max").AsFloat();
        if (mn > mx) std::swap(mn, mx);
        out["Result"] = RuntimeValue(std::clamp(v, mn, mx));
        return Ok("");
    });
    bind("xg.boolean_comparison_and_conversions.value_to_string", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Text"] = RuntimeValue(GetIn(in, "Value").AsString(), "String");
        return Ok("");
    });
    bind("xg.boolean_comparison_and_conversions.parse_number", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        std::string s = GetIn(in, "Text").AsString();
        try {
            size_t idx = 0;
            f64 v = std::stod(s, &idx);
            out["Value"] = RuntimeValue(v);
            out["Success"] = RuntimeValue(idx == s.size());
        } catch (...) {
            out["Value"] = RuntimeValue(0.0);
            out["Success"] = RuntimeValue(false);
        }
        return Ok("");
    });

    // --- Time & Latent ---
    bind("xg.time_timers_latent_tasks.delay", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs&) {
        f64 sec = std::max(0.0, GetIn(in, "Duration").AsFloat(0.2));
        if (sec <= 0.0) return Ok("Completed");
        ctx.State().pendingTimers.push_back({node.nodeId, sec, "Completed", false});
        return NodeExecutionResult{true, "", true, {}};
    });
    bind("xg.time_timers_latent_tasks.get_delta_seconds", [](ExecutionContext& ctx, const NodeInstance&, const Inputs&, Outputs& out) {
        out["DeltaSeconds"] = RuntimeValue(ctx.DeltaSeconds());
        return Ok("");
    });

    // --- Debug ---
    bind("xg.debug_logs_and_graph_profiler.print_string", [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
        std::string msg = GetIn(in, "Text").AsString();
        ctx.State().printLog.push_back(msg);
        LUMA_LOG_INFO("XGraph", "{}", msg);
        out["Printed"] = RuntimeValue(true);
        return Ok("Then");
    });
    bind("xg.debug_logs_and_graph_profiler.assert_condition", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs&) {
        if (!GetIn(in, "Condition").AsBool(false)) {
            std::string msg = GetIn(in, "Message").AsString("XGraph Assertion Failed");
            return ctx.Fail(node, msg, "XG_ASSERT");
        }
        return Ok("Then");
    });
}

}  // namespace Luma::XGraph
