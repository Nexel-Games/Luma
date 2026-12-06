#include "Luma/XGraph/Nodes/BuiltinNodes.h"

#include "Luma/API/Animation.h"
#include "Luma/API/Asset.h"
#include "Luma/API/Camera.h"
#include "Luma/API/Lighting.h"
#include "Luma/API/MeshMaterial.h"
#include "Luma/API/Transform.h"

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

void RegisterFrameworkBindings(NodeRegistry& reg) {
    auto bind = [&](std::string_view id, NodeExecuteFn fn) {
        reg.RegisterRuntimeBinding(id, std::move(fn), ImplementationStatus::RuntimeBound);
    };

    // --- Camera & Projection (via Luma::API::CameraApi) ---
    bind("xg.camera_and_projection.get_active_camera", [](ExecutionContext& ctx, const NodeInstance&, const Inputs&, Outputs& out) {
        if (!ctx.Api()) { out["Camera"] = RuntimeValue(API::EntityHandle{}); return Ok(""); }
        auto res = API::CameraApi::GetPrimary(*ctx.Api());
        out["Camera"] = RuntimeValue(res.Ok() ? res.Value() : API::EntityHandle{});
        return Ok("");
    });
    bind("xg.camera_and_projection.set_camera_fov", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
        if (!ctx.Api()) return ctx.Fail(node, "Set Camera FOV requires an ApiContext.", "XG_NO_SCENE");
        auto target = GetIn(in, "Camera").AsEntity();
        if (target.IsNull()) target = ctx.OwnerEntity();
        auto res = API::CameraApi::SetFieldOfView(*ctx.Api(), target, static_cast<f32>(GetIn(in, "Degrees").AsFloat(60.0)));
        out["Applied"] = RuntimeValue(res.Ok());
        if (!res) return ctx.Fail(node, res.GetError().message, "XG_CAMERA_ERR");
        return Ok("Then");
    });
    bind("xg.camera_and_projection.get_camera_fov", [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
        if (!ctx.Api()) { out["Degrees"] = RuntimeValue(60.0); return Ok(""); }
        auto target = GetIn(in, "Camera").AsEntity();
        if (target.IsNull()) target = ctx.OwnerEntity();
        auto res = API::CameraApi::GetFieldOfView(*ctx.Api(), target);
        out["Degrees"] = RuntimeValue(res.Ok() ? static_cast<f64>(res.Value()) : 60.0);
        return Ok("");
    });
    bind("xg.camera_and_projection.get_camera_forward", [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
        if (!ctx.Api()) { out["Forward"] = RuntimeValue(Math::Vec3{0, 0, 1}); return Ok(""); }
        auto target = GetIn(in, "Camera").AsEntity();
        if (target.IsNull()) target = ctx.OwnerEntity();
        auto res = API::TransformApi::Forward(*ctx.Api(), target);
        out["Forward"] = RuntimeValue(res.Ok() ? res.Value() : Math::Vec3{0, 0, 1});
        return Ok("");
    });

    // --- Lighting (via Luma::API::LightingApi) ---
    bind("xg.lighting_and_lumenite_gi.set_light_intensity", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
        if (!ctx.Api()) return ctx.Fail(node, "Set Light Intensity requires an ApiContext.", "XG_NO_SCENE");
        auto target = GetIn(in, "Light").AsEntity();
        if (target.IsNull()) target = ctx.OwnerEntity();
        auto res = API::LightingApi::SetIntensity(*ctx.Api(), target, static_cast<f32>(GetIn(in, "Value").AsFloat(1.0)));
        out["Applied"] = RuntimeValue(res.Ok());
        if (!res) return ctx.Fail(node, res.GetError().message, "XG_LIGHT_ERR");
        return Ok("Then");
    });
    bind("xg.lighting_and_lumenite_gi.set_light_radius", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
        if (!ctx.Api()) return ctx.Fail(node, "Set Light Radius requires an ApiContext.", "XG_NO_SCENE");
        auto target = GetIn(in, "Light").AsEntity();
        if (target.IsNull()) target = ctx.OwnerEntity();
        auto res = API::LightingApi::SetRange(*ctx.Api(), target, static_cast<f32>(GetIn(in, "Radius").AsFloat(10.0)));
        out["Applied"] = RuntimeValue(res.Ok());
        if (!res) return ctx.Fail(node, res.GetError().message, "XG_LIGHT_ERR");
        return Ok("Then");
    });
    bind("xg.lighting_and_lumenite_gi.set_light_cast_shadows", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
        if (!ctx.Api()) return ctx.Fail(node, "Set Light Cast Shadows requires an ApiContext.", "XG_NO_SCENE");
        auto target = GetIn(in, "Light").AsEntity();
        if (target.IsNull()) target = ctx.OwnerEntity();
        auto res = API::LightingApi::SetCastShadows(*ctx.Api(), target, GetIn(in, "Enabled").AsBool(true));
        out["Applied"] = RuntimeValue(res.Ok());
        if (!res) return ctx.Fail(node, res.GetError().message, "XG_LIGHT_ERR");
        return Ok("Then");
    });

    // --- Materials & Meshes (via Luma::API::MeshApi) ---
    bind("xg.materials_meshes_and_rendering.set_material", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
        if (!ctx.Api()) return ctx.Fail(node, "Set Material requires an ApiContext.", "XG_NO_SCENE");
        auto target = GetIn(in, "Mesh").AsEntity();
        if (target.IsNull()) target = ctx.OwnerEntity();
        usize slot = static_cast<usize>(std::max<i64>(0, GetIn(in, "Slot").AsInt(0)));
        auto res = API::MeshApi::SetMaterial(*ctx.Api(), target, slot, GetIn(in, "Material").AsString());
        out["Applied"] = RuntimeValue(res.Ok());
        return Ok("Then");
    });
    bind("xg.materials_meshes_and_rendering.get_material", [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
        if (!ctx.Api()) { out["Material"] = RuntimeValue(); return Ok(""); }
        auto target = GetIn(in, "Mesh").AsEntity();
        if (target.IsNull()) target = ctx.OwnerEntity();
        usize slot = static_cast<usize>(std::max<i64>(0, GetIn(in, "Slot").AsInt(0)));
        auto res = API::MeshApi::GetMaterial(*ctx.Api(), target, slot);
        out["Material"] = RuntimeValue(res.Ok() ? res.Value() : std::string(), "MaterialRef");
        return Ok("");
    });
    bind("xg.materials_meshes_and_rendering.set_static_mesh", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
        if (!ctx.Api()) return ctx.Fail(node, "Set Static Mesh requires an ApiContext.", "XG_NO_SCENE");
        auto target = GetIn(in, "Component").AsEntity();
        if (target.IsNull()) target = ctx.OwnerEntity();
        auto res = API::MeshApi::SetMesh(*ctx.Api(), target, GetIn(in, "Asset").AsString());
        out["Applied"] = RuntimeValue(res.Ok());
        return Ok("Then");
    });

    bind("xg.lighting_and_lumenite_gi.set_light_color", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs&) {
        if (!ctx.Api()) return ctx.Fail(node, "Set Light Color requires an ApiContext.", "XG_NO_SCENE");
        auto target = GetIn(in, "Light").AsEntity();
        if (target.IsNull()) target = ctx.OwnerEntity();
        auto c = GetIn(in, "Color").AsColor();
        auto res = API::LightingApi::SetColor(*ctx.Api(), target, Math::Vec3{c.r, c.g, c.b});
        if (!res) return ctx.Fail(node, res.GetError().message, "XG_LIGHT_ERR");
        return Ok("Then");
    });

    // --- Animation Runtime (via Luma::API::AnimationApi) ---
    bind("xg.animation_runtime_and_skeleton.play_animation", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
        if (!ctx.Api()) return ctx.Fail(node, "Play Animation requires an ApiContext.", "XG_NO_SCENE");
        auto target = GetIn(in, "Mesh").AsEntity();
        if (target.IsNull()) target = ctx.OwnerEntity();
        std::string clip = GetIn(in, "Clip").AsString();
        auto res = API::AnimationApi::Play(*ctx.Api(), target, clip);
        if (!res) return ctx.Fail(node, res.GetError().message, "XG_ANIM_ERR");
        out["Playing"] = RuntimeValue(true);
        return Ok("Then");
    });

    bind("xg.animation_runtime_and_skeleton.stop_animation", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
        if (!ctx.Api()) return ctx.Fail(node, "Stop Animation requires an ApiContext.", "XG_NO_SCENE");
        auto target = GetIn(in, "Mesh").AsEntity();
        if (target.IsNull()) target = ctx.OwnerEntity();
        auto res = API::AnimationApi::Stop(*ctx.Api(), target);
        if (!res) return ctx.Fail(node, res.GetError().message, "XG_ANIM_ERR");
        out["Stopped"] = RuntimeValue(true);
        return Ok("Then");
    });

    // --- Assets (via Luma::API::AssetApi) ---
    bind("xg.asset_loading_and_data_sources.load_asset_sync", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
        if (!ctx.Api()) return ctx.Fail(node, "Load Asset requires an ApiContext.", "XG_NO_SCENE");
        std::string path = GetIn(in, "Path").AsString();
        auto res = API::AssetApi::Resolve(*ctx.Api(), path);
        const bool loaded = res.Ok() && res.Value().id.IsValid();
        out["Asset"] = RuntimeValue(res.Ok() ? res.Value().id : AssetId{});
        out["Object"] = RuntimeValue(res.Ok() ? res.Value().id : AssetId{});
        out["Loaded"] = RuntimeValue(loaded);
        out["Success"] = RuntimeValue(loaded);
        return Ok("Then");
    });
}

}  // namespace Luma::XGraph
