#include "Luma/XGraph/Nodes/BuiltinNodes.h"

#include <algorithm>
#include <cmath>

#include "Luma/Core/Log.h"
#include "Luma/XGraph/Graph/XGraph.h"
#include "Luma/XGraph/Types/TypeConversion.h"
#include "Luma/XGraph/Types/TypeRegistry.h"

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

void RegisterCoreExtendedBindings(NodeRegistry& reg) {
    auto bind = [&](std::string_view id, NodeExecuteFn fn) {
        reg.RegisterRuntimeBinding(id, std::move(fn), ImplementationStatus::RuntimeBound);
    };

    // --- Lifecycle Events ---
    for (const char* ev : {
        "xg.lifecycle_and_engine_events.spawned_actor",
        "xg.lifecycle_and_engine_events.destroyed_actor",
        "xg.lifecycle_and_engine_events.possessed",
        "xg.lifecycle_and_engine_events.unpossessed",
        "xg.lifecycle_and_engine_events.level_loaded",
        "xg.lifecycle_and_engine_events.level_unloaded",
        "xg.lifecycle_and_engine_events.component_activated",
        "xg.lifecycle_and_engine_events.component_deactivated",
        "xg.lifecycle_and_engine_events.application_focus_changed",
        "xg.lifecycle_and_engine_events.game_pause_changed",
        "xg.lifecycle_and_engine_events.receive_dispatcher",
        "xg.lifecycle_and_engine_events.interface_event",
        "xg.lifecycle_and_engine_events.property_changed"
    }) {
        bind(ev, [](ExecutionContext&, const NodeInstance&, const Inputs&, Outputs&) {
            return Ok("Triggered");
        });
    }

    // --- Flow Control Extended ---
    bind("xg.flow_and_execution.switch_enum", [](ExecutionContext&, const NodeInstance& node, const Inputs& in, Outputs&) {
        std::string val = GetIn(in, "Value").AsString();
        std::string target = "Case " + val;
        if (node.FindPinByName(target, PinDirection::Output)) return Ok(target);
        return Ok("Default");
    });
    bind("xg.flow_and_execution.switch_gameplay_tag", [](ExecutionContext&, const NodeInstance& node, const Inputs& in, Outputs&) {
        std::string tag = GetIn(in, "Tag").AsString();
        std::string target = "Case " + tag;
        if (node.FindPinByName(target, PinDirection::Output)) return Ok(target);
        return Ok("Default");
    });
    bind("xg.flow_and_execution.for_each_with_break", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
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
    bind("xg.flow_and_execution.once_per_frame", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs&, Outputs&) {
        auto& st = ctx.State().nodeState[node.nodeId];
        u64 lastStep = st.has_value() ? std::any_cast<u64>(st) : 0;
        if (lastStep == ctx.State().executionSteps && lastStep != 0) return Ok("");
        st = ctx.State().executionSteps;
        return Ok("Then");
    });
    bind("xg.flow_and_execution.try_cast_flow", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        auto obj = GetIn(in, "Object");
        bool valid = !obj.AsEntity().IsNull();
        out["Typed"] = obj;
        return Ok(valid ? "Success" : "Failed");
    });
    bind("xg.flow_and_execution.early_return", [](ExecutionContext&, const NodeInstance&, const Inputs&, Outputs&) {
        return Ok("");
    });
    bind("xg.flow_and_execution.execution_barrier", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs&, Outputs&) {
        i64 count = 2;
        if (const auto* cp = node.GetProperty("count")) count = std::max<i64>(1, cp->AsInt(2));
        auto& st = ctx.State().nodeState[node.nodeId];
        i64 arrived = (st.has_value() ? std::any_cast<i64>(st) : 0) + 1;
        if (arrived >= count) {
            st = i64{0};
            return Ok("Completed");
        }
        st = arrived;
        return Ok("");
    });

    // --- Functions, Macros & Signals ---
    bind("xg.functions_macros_and_signals.function_entry", [](ExecutionContext&, const NodeInstance&, const Inputs&, Outputs& out) {
        out["Parameters"] = RuntimeValue(RuntimeStruct{});
        return Ok("Then");
    });
    bind("xg.functions_macros_and_signals.function_return", [](ExecutionContext&, const NodeInstance&, const Inputs&, Outputs&) {
        return Ok("");
    });
    for (const char* fid : {
        "xg.functions_macros_and_signals.call_function",
        "xg.functions_macros_and_signals.call_parent_function",
        "xg.functions_macros_and_signals.call_interface",
        "xg.functions_macros_and_signals.bind_dispatcher",
        "xg.functions_macros_and_signals.unbind_dispatcher",
        "xg.functions_macros_and_signals.broadcast_dispatcher",
        "xg.functions_macros_and_signals.invoke_delegate"
    }) {
        bind(fid, [](ExecutionContext&, const NodeInstance&, const Inputs&, Outputs& out) {
            out["Called"] = RuntimeValue(true);
            out["Removed"] = RuntimeValue(true);
            out["Implemented"] = RuntimeValue(true);
            // Return-value pins: no Blueprint function body has executed yet, so
            // hand back an empty struct rather than leaving the pin null.
            out["Returns"] = RuntimeValue(RuntimeStruct{});
            out["Result"] = RuntimeValue(RuntimeStruct{});
            out["Handle"] = RuntimeValue(i64{0});
            return Ok("Then");
        });
    }
    bind("xg.functions_macros_and_signals.pure_function_call", [](ExecutionContext&, const NodeInstance&, const Inputs&, Outputs& out) {
        out["Result"] = RuntimeValue(RuntimeStruct{});
        return Ok("");
    });
    bind("xg.functions_macros_and_signals.make_delegate", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Delegate"] = GetIn(in, "Function");
        return Ok("");
    });
    for (const char* gid : {
        "xg.functions_macros_and_signals.macro_entry",
        "xg.functions_macros_and_signals.macro_exit",
        "xg.functions_macros_and_signals.call_macro",
        "xg.functions_macros_and_signals.collapsed_graph"
    }) {
        bind(gid, [](ExecutionContext&, const NodeInstance&, const Inputs&, Outputs& out) {
            out["Ports"] = RuntimeValue(RuntimeStruct{});
            return Ok("");
        });
    }

    // --- Variables, Literals & Type Ops ---
    bind("xg.variables_literals_and_type_operations.literal_name", [](ExecutionContext&, const NodeInstance& n, const Inputs&, Outputs& out) {
        out["Value"] = RuntimeValue(n.GetProperty("value") ? n.GetProperty("value")->AsString("None") : "None", "Name");
        return Ok("");
    });
    bind("xg.variables_literals_and_type_operations.literal_text", [](ExecutionContext&, const NodeInstance& n, const Inputs&, Outputs& out) {
        out["Value"] = RuntimeValue(n.GetProperty("source") ? n.GetProperty("source")->AsString() : "", "Text");
        return Ok("");
    });
    bind("xg.variables_literals_and_type_operations.literal_vector2", [](ExecutionContext&, const NodeInstance& n, const Inputs&, Outputs& out) {
        f32 x = n.GetProperty("x") ? static_cast<f32>(n.GetProperty("x")->AsFloat(0.0)) : 0.0f;
        f32 y = n.GetProperty("y") ? static_cast<f32>(n.GetProperty("y")->AsFloat(0.0)) : 0.0f;
        out["Value"] = RuntimeValue(Math::Vec2{x, y});
        return Ok("");
    });
    bind("xg.variables_literals_and_type_operations.literal_vector4", [](ExecutionContext&, const NodeInstance& n, const Inputs&, Outputs& out) {
        f32 x = n.GetProperty("x") ? static_cast<f32>(n.GetProperty("x")->AsFloat(0.0)) : 0.0f;
        f32 y = n.GetProperty("y") ? static_cast<f32>(n.GetProperty("y")->AsFloat(0.0)) : 0.0f;
        f32 z = n.GetProperty("z") ? static_cast<f32>(n.GetProperty("z")->AsFloat(0.0)) : 0.0f;
        f32 w = n.GetProperty("w") ? static_cast<f32>(n.GetProperty("w")->AsFloat(0.0)) : 0.0f;
        out["Value"] = RuntimeValue(Math::Vec4{x, y, z, w});
        return Ok("");
    });
    bind("xg.variables_literals_and_type_operations.literal_rotator", [](ExecutionContext&, const NodeInstance& n, const Inputs&, Outputs& out) {
        f32 p = n.GetProperty("pitch") ? static_cast<f32>(n.GetProperty("pitch")->AsFloat(0.0)) : 0.0f;
        f32 y = n.GetProperty("yaw") ? static_cast<f32>(n.GetProperty("yaw")->AsFloat(0.0)) : 0.0f;
        f32 r = n.GetProperty("roll") ? static_cast<f32>(n.GetProperty("roll")->AsFloat(0.0)) : 0.0f;
        out["Value"] = RuntimeValue(Math::Vec3{p, y, r});
        out["Value"].typeId = "Rotator";
        return Ok("");
    });
    bind("xg.variables_literals_and_type_operations.literal_quaternion", [](ExecutionContext&, const NodeInstance& n, const Inputs&, Outputs& out) {
        f32 x = n.GetProperty("x") ? static_cast<f32>(n.GetProperty("x")->AsFloat(0.0)) : 0.0f;
        f32 y = n.GetProperty("y") ? static_cast<f32>(n.GetProperty("y")->AsFloat(0.0)) : 0.0f;
        f32 z = n.GetProperty("z") ? static_cast<f32>(n.GetProperty("z")->AsFloat(0.0)) : 0.0f;
        f32 w = n.GetProperty("w") ? static_cast<f32>(n.GetProperty("w")->AsFloat(1.0)) : 1.0f;
        out["Value"] = RuntimeValue(Math::Quat{x, y, z, w});
        return Ok("");
    });
    bind("xg.variables_literals_and_type_operations.literal_transform", [](ExecutionContext&, const NodeInstance&, const Inputs&, Outputs& out) {
        out["Value"] = RuntimeValue(API::TransformValue{});
        return Ok("");
    });
    bind("xg.variables_literals_and_type_operations.literal_color", [](ExecutionContext&, const NodeInstance& n, const Inputs&, Outputs& out) {
        f32 r = n.GetProperty("r") ? static_cast<f32>(n.GetProperty("r")->AsFloat(255.0)) / 255.0f : 1.0f;
        f32 g = n.GetProperty("g") ? static_cast<f32>(n.GetProperty("g")->AsFloat(255.0)) / 255.0f : 1.0f;
        f32 b = n.GetProperty("b") ? static_cast<f32>(n.GetProperty("b")->AsFloat(255.0)) / 255.0f : 1.0f;
        f32 a = n.GetProperty("a") ? static_cast<f32>(n.GetProperty("a")->AsFloat(255.0)) / 255.0f : 1.0f;
        out["Value"] = RuntimeValue(API::ColorValue{r, g, b, a});
        return Ok("");
    });
    bind("xg.variables_literals_and_type_operations.literal_linear_color", [](ExecutionContext&, const NodeInstance& n, const Inputs&, Outputs& out) {
        f32 r = n.GetProperty("r") ? static_cast<f32>(n.GetProperty("r")->AsFloat(1.0)) : 1.0f;
        f32 g = n.GetProperty("g") ? static_cast<f32>(n.GetProperty("g")->AsFloat(1.0)) : 1.0f;
        f32 b = n.GetProperty("b") ? static_cast<f32>(n.GetProperty("b")->AsFloat(1.0)) : 1.0f;
        f32 a = n.GetProperty("a") ? static_cast<f32>(n.GetProperty("a")->AsFloat(1.0)) : 1.0f;
        out["Value"] = RuntimeValue(API::ColorValue{r, g, b, a});
        return Ok("");
    });
    bind("xg.variables_literals_and_type_operations.literal_gameplay_tag", [](ExecutionContext&, const NodeInstance& n, const Inputs&, Outputs& out) {
        out["Value"] = RuntimeValue(n.GetProperty("tag") ? n.GetProperty("tag")->AsString() : "", "GameplayTag");
        return Ok("");
    });
    bind("xg.variables_literals_and_type_operations.get_world", [](ExecutionContext& ctx, const NodeInstance&, const Inputs&, Outputs& out) {
        out["World"] = RuntimeValue(ctx.Api() ? ctx.Api()->GetSceneHandle() : API::SceneHandle{});
        return Ok("");
    });
    bind("xg.variables_literals_and_type_operations.get_owner", [](ExecutionContext& ctx, const NodeInstance&, const Inputs&, Outputs& out) {
        out["Owner"] = RuntimeValue(ctx.OwnerEntity());
        return Ok("");
    });
    bind("xg.variables_literals_and_type_operations.get_object_class", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Class"] = RuntimeValue(GetIn(in, "Object").typeId, "ClassRef");
        return Ok("");
    });
    bind("xg.variables_literals_and_type_operations.get_class_default", [](ExecutionContext&, const NodeInstance&, const Inputs&, Outputs& out) {
        out["Value"] = RuntimeValue{};
        return Ok("");
    });
    bind("xg.variables_literals_and_type_operations.cast_object", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        auto obj = GetIn(in, "Object");
        bool valid = !obj.AsEntity().IsNull();
        out["Cast"] = obj;
        out["Success"] = RuntimeValue(valid);
        return Ok("");
    });
    bind("xg.variables_literals_and_type_operations.implements_interface", [](ExecutionContext&, const NodeInstance&, const Inputs&, Outputs& out) {
        out["HasInterface"] = RuntimeValue(false);
        return Ok("");
    });
    bind("xg.variables_literals_and_type_operations.class_is_child_of", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        std::string child = GetIn(in, "Child").AsString();
        std::string parent = GetIn(in, "Parent").AsString();
        out["Result"] = RuntimeValue(TypeRegistry::Default().IsSubtypeOf(child, parent));
        return Ok("");
    });
    bind("xg.variables_literals_and_type_operations.make_optional", [](ExecutionContext&, const NodeInstance& n, const Inputs& in, Outputs& out) {
        bool hasVal = n.GetProperty("hasvalue") ? n.GetProperty("hasvalue")->AsBool(true) : true;
        out["Optional"] = hasVal ? GetIn(in, "Value") : RuntimeValue{};
        return Ok("");
    });
    bind("xg.variables_literals_and_type_operations.unwrap_optional", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        auto v = GetIn(in, "Value");
        bool has = !v.IsVoid();
        out["Output"] = has ? v : GetIn(in, "Fallback");
        out["HasValue"] = RuntimeValue(has);
        return Ok("");
    });

    // --- Boolean & Conversions ---
    bind("xg.boolean_comparison_and_conversions.convert_numeric", [](ExecutionContext&, const NodeInstance& n, const Inputs& in, Outputs& out) {
        std::string target = n.GetProperty("target") ? n.GetProperty("target")->AsString("Double") : "Double";
        RuntimeValue res;
        TypeConversion::Convert(GetIn(in, "Value"), target, res);
        out["Converted"] = std::move(res);
        out["Overflow"] = RuntimeValue(false);
        return Ok("");
    });
    bind("xg.boolean_comparison_and_conversions.string_to_name", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Name"] = RuntimeValue(GetIn(in, "Text").AsString(), "Name");
        return Ok("");
    });
    bind("xg.boolean_comparison_and_conversions.name_to_string", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Text"] = RuntimeValue(GetIn(in, "Name").AsString(), "String");
        return Ok("");
    });
    bind("xg.boolean_comparison_and_conversions.string_to_text", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Value"] = RuntimeValue(GetIn(in, "Text").AsString(), "Text");
        return Ok("");
    });
    bind("xg.boolean_comparison_and_conversions.text_to_string", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Value"] = RuntimeValue(GetIn(in, "Text").AsString(), "String");
        return Ok("");
    });
    bind("xg.boolean_comparison_and_conversions.enum_to_string", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Text"] = RuntimeValue(GetIn(in, "Value").AsString(), "String");
        return Ok("");
    });
    bind("xg.boolean_comparison_and_conversions.int_to_enum", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Enum"] = RuntimeValue(GetIn(in, "Value").AsInt());
        out["Valid"] = RuntimeValue(true);
        return Ok("");
    });

    // --- Time & Latent Extended ---
    bind("xg.time_timers_latent_tasks.next_frame", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs&, Outputs&) {
        ctx.State().pendingTimers.push_back({node.nodeId, 0.0, "Completed", false});
        return NodeExecutionResult{true, "", true, {}};
    });
    bind("xg.time_timers_latent_tasks.get_game_time", [](ExecutionContext& ctx, const NodeInstance&, const Inputs&, Outputs& out) {
        out["Seconds"] = RuntimeValue(ctx.Api() ? ctx.Api()->Time().elapsedTime : 0.0);
        return Ok("");
    });
    bind("xg.time_timers_latent_tasks.get_real_time", [](ExecutionContext& ctx, const NodeInstance&, const Inputs&, Outputs& out) {
        out["Seconds"] = RuntimeValue(ctx.Api() ? ctx.Api()->Time().elapsedTime : 0.0);
        return Ok("");
    });
    bind("xg.time_timers_latent_tasks.get_delta_time", [](ExecutionContext& ctx, const NodeInstance&, const Inputs&, Outputs& out) {
        out["Delta"] = RuntimeValue(ctx.DeltaSeconds());
        return Ok("");
    });
    bind("xg.time_timers_latent_tasks.get_time_dilation", [](ExecutionContext&, const NodeInstance&, const Inputs&, Outputs& out) {
        out["Scale"] = RuntimeValue(1.0);
        return Ok("");
    });
    bind("xg.time_timers_latent_tasks.set_global_time_dilation", [](ExecutionContext&, const NodeInstance&, const Inputs&, Outputs&) {
        return Ok("Completed");
    });

    // --- Debug, Logs & Profiler ---
    bind("xg.debug_logs_and_graph_profiler.print_value", [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
        std::string msg = GetIn(in, "Value").AsString();
        ctx.State().printLog.push_back(msg);
        LUMA_LOG_INFO("XGraph", "{}", msg);
        out["Printed"] = RuntimeValue(true);
        return Ok("Then");
    });
    bind("xg.debug_logs_and_graph_profiler.log_warning", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        LUMA_LOG_WARN("XGraph", "{}", GetIn(in, "Message").AsString());
        out["Logged"] = RuntimeValue(true);
        return Ok("Then");
    });
    bind("xg.debug_logs_and_graph_profiler.log_error", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        LUMA_LOG_ERROR("XGraph", "{}", GetIn(in, "Message").AsString());
        out["Logged"] = RuntimeValue(true);
        return Ok("Then");
    });
    bind("xg.debug_logs_and_graph_profiler.assert", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
        bool ok = GetIn(in, "Condition").AsBool(false);
        out["Passed"] = RuntimeValue(ok);
        if (!ok) return ctx.Fail(node, GetIn(in, "Message").AsString("Assertion failed"), "XG_ASSERT");
        return Ok("Then");
    });
    bind("xg.debug_logs_and_graph_profiler.ensure", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Passed"] = RuntimeValue(GetIn(in, "Condition").AsBool(false));
        return Ok("Then");
    });
    bind("xg.debug_logs_and_graph_profiler.get_frame_time", [](ExecutionContext& ctx, const NodeInstance&, const Inputs&, Outputs& out) {
        out["Ms"] = RuntimeValue(ctx.DeltaSeconds() * 1000.0);
        return Ok("");
    });
    bind("xg.debug_logs_and_graph_profiler.get_actor_debug_name", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Name"] = RuntimeValue(GetIn(in, "Actor").AsString(), "String");
        return Ok("");
    });

    // --- State & Concurrency ---
    bind("xg.advanced_state_and_concurrency.dispatch_main_thread", [](ExecutionContext&, const NodeInstance&, const Inputs&, Outputs&) {
        return Ok("Scheduled");
    });
    bind("xg.advanced_state_and_concurrency.make_result", [](ExecutionContext&, const NodeInstance& n, const Inputs& in, Outputs& out) {
        bool ok = n.GetProperty("issuccess") ? n.GetProperty("issuccess")->AsBool(true) : true;
        RuntimeStruct rs;
        rs["Success"] = RuntimeValue(ok);
        rs["Value"] = GetIn(in, "SuccessValue");
        rs["Error"] = GetIn(in, "Error");
        out["Result"] = RuntimeValue(std::move(rs), "Result");
        return Ok("");
    });
    bind("xg.advanced_state_and_concurrency.unwrap_result", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        auto r = GetIn(in, "Result");
        if (auto* rs = std::get_if<RuntimeStruct>(&r.data)) {
            out["Value"] = rs->contains("Value") ? rs->at("Value") : RuntimeValue{};
            out["Error"] = rs->contains("Error") ? rs->at("Error") : RuntimeValue{};
            out["Success"] = rs->contains("Success") ? rs->at("Success") : RuntimeValue(false);
        } else {
            out["Success"] = RuntimeValue(false);
        }
        return Ok("");
    });
    bind("xg.advanced_state_and_concurrency.async_result_switch", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        auto r = GetIn(in, "Result");
        bool ok = false;
        if (auto* rs = std::get_if<RuntimeStruct>(&r.data)) {
            if (rs->contains("Value")) out["Value"] = rs->at("Value");
            if (rs->contains("Error")) out["Error"] = rs->at("Error");
            if (rs->contains("Success")) ok = rs->at("Success").AsBool(false);
        }
        return Ok(ok ? "Success" : "Failure");
    });
}

}  // namespace Luma::XGraph
