#include "Luma/XGraph/Nodes/BuiltinNodes.h"

#include "Luma/API/Registration.h"
#include "Luma/LumeX/API/LumeXApi.h"
#include "Luma/Lumenite/API/LumeniteApi.h"
#include "Luma/Waterscape/API/WaterscapeApi.h"

namespace Luma::XGraph {

namespace {

std::string ApiTypeToXGraphType(API::ApiType t) {
    switch (t) {
        case API::ApiType::Void:      return "Void";
        case API::ApiType::Bool:      return "Bool";
        case API::ApiType::Int:       return "Int64";
        case API::ApiType::Float:     return "Double";
        case API::ApiType::String:    return "String";
        case API::ApiType::Vec2:      return "Vector2";
        case API::ApiType::Vec3:      return "Vector3";
        case API::ApiType::Vec4:      return "Vector4";
        case API::ApiType::Mat4:      return "Mat4";
        case API::ApiType::Color:     return "LinearColor";
        case API::ApiType::Transform: return "Transform";
        case API::ApiType::Entity:    return "ActorRef";
        case API::ApiType::Component: return "ComponentRef";
        case API::ApiType::Scene:     return "WorldRef";
        case API::ApiType::Asset:     return "AssetRef";
        case API::ApiType::Array:     return "Array";
    }
    return "Any";
}

}  // namespace

void RegisterEngineApiBindings(NodeRegistry& reg) {
    API::RegisterBuiltinApi(API::Registry());
    API::LumeXApi::RegisterLumeXApi(API::Registry());
    API::LumeniteApi::RegisterLumeniteApi(API::Registry());
    API::WaterscapeApi::RegisterWaterscapeApi(API::Registry());
    const auto& apiReg = API::Registry();

    // Expose every registered Unified Engine API function as a callable XGraph node
    // under the "Engine API/<Namespace>" category so C++, Lua, and XGraph share one surface.
    for (const auto* fn : apiReg.All()) {
        if (!fn) continue;
        std::string nodeId = "xg.api." + fn->ns + "." + fn->key;
        if (reg.IsNodeRegistered(nodeId)) continue;

        NodeDefinition def;
        def.nodeTypeId = nodeId;
        def.displayName = fn->name.empty() ? fn->key : fn->name;
        def.internalName = fn->ns + "." + fn->key;
        def.category = "Engine API/" + fn->ns;
        def.description = fn->description;
        def.tooltip = fn->description;
        def.iconId = "xg/node_function";
        def.kind = NodeKind::Action;
        def.phase = ExecutionPhase::Core;
        def.allowedContexts = fn->runtime ? GraphContextKind::AllGameplay : GraphContextKind::EditorUtilityGraph;
        def.headerColor = HeaderColorForNodeKind(def.kind, def.category);
        def.executionBinding = "EngineAPI:" + fn->ns + "." + fn->key;
        def.availability = ImplementationStatus::RuntimeBound;
        def.isDeprecated = fn->deprecated;

        PinDefinition inExec;
        inExec.id = "in";
        inExec.name = "In";
        inExec.displayName = "In";
        inExec.direction = PinDirection::Input;
        inExec.classification = PinClassification::Execution;
        inExec.typeId = "Exec";
        inExec.isExec = true;
        inExec.allowMultipleLinks = true;
        def.inputPins.push_back(std::move(inExec));

        for (u32 i = 0; i < fn->params.size(); ++i) {
            const auto& p = fn->params[i];
            PinDefinition pd;
            pd.id = p.name;
            pd.name = p.name;
            pd.displayName = p.name;
            pd.tooltip = p.description;
            pd.direction = PinDirection::Input;
            pd.typeId = ApiTypeToXGraphType(p.type);
            pd.classification = pd.typeId.ends_with("Ref") ? PinClassification::ObjectRef : PinClassification::Data;
            pd.displayOrder = i + 1;
            if (p.hasDefault) {
                pd.defaultValue = RuntimeValue::FromApiValue(p.defaultValue).ToSerialValue();
            }
            def.inputPins.push_back(std::move(pd));
        }

        PinDefinition outExec;
        outExec.id = "then";
        outExec.name = "Then";
        outExec.displayName = "Then";
        outExec.direction = PinDirection::Output;
        outExec.classification = PinClassification::Execution;
        outExec.typeId = "Exec";
        outExec.isExec = true;
        def.outputPins.push_back(std::move(outExec));

        if (fn->returnType != API::ApiType::Void) {
            PinDefinition ret;
            ret.id = "result";
            ret.name = "Result";
            ret.displayName = "Result";
            ret.direction = PinDirection::Output;
            ret.typeId = ApiTypeToXGraphType(fn->returnType);
            ret.allowMultipleLinks = true;
            ret.displayOrder = 1;
            def.outputPins.push_back(std::move(ret));
        }

        reg.RegisterNodeDefinition(std::move(def), "EngineAPI");

        API::FunctionId fid = fn->id;
        std::vector<std::string> paramNames;
        for (const auto& p : fn->params) paramNames.push_back(p.name);

        reg.RegisterRuntimeBinding(
            nodeId,
            [fid, paramNames](ExecutionContext& ctx, const NodeInstance& node,
                              const std::unordered_map<std::string, RuntimeValue>& in,
                              std::unordered_map<std::string, RuntimeValue>& out) -> NodeExecutionResult {
                if (!ctx.Api()) {
                    return ctx.Fail(node, "EngineAPI call requires an active ApiContext.", "XG_NO_API_CTX");
                }
                std::vector<API::ApiValue> args;
                args.reserve(paramNames.size());
                for (const auto& pn : paramNames) {
                    auto it = in.find(pn);
                    args.push_back(it != in.end() ? it->second.ToApiValue() : API::ApiValue{});
                }
                auto res = API::Registry().Invoke(fid, *ctx.Api(), args);
                if (!res) {
                    return ctx.Fail(node, res.GetError().message, "XG_API_ERR");
                }
                if (!res.Value().IsVoid()) {
                    out["Result"] = RuntimeValue::FromApiValue(res.Value());
                }
                return {true, "Then", false, {}};
            },
            ImplementationStatus::RuntimeBound);
    }
}

}  // namespace Luma::XGraph
