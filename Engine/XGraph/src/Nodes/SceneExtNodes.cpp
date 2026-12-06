// Actors, objects and components + landscape sampling — completion bindings.
//
// Component operations go through the Unified Engine API (ComponentApi), so
// they validate permissions, thread ownership and scene membership exactly like
// any other API caller. Terrain sampling decodes the landscape component's
// stored u16 heightmap with the engine's own encoding and interpolates it, so
// the value matches what the landscape mesh renders.

#include <string>
#include <vector>

#include "BindingHelpers.h"

#include "Luma/API/Component.h"
#include "Luma/API/Entity.h"
#include "Luma/API/Scene.h"
#include "Luma/API/Transform.h"
#include "Luma/Math/MathUtils.h"
#include "Luma/Scene/Components.h"
#include "Luma/Scene/Scene.h"
#include "Luma/Terrain/TerrainIO.h"

namespace Luma::XGraph {

namespace {

using namespace Binding;

std::string StringOf(const RuntimeValue& value) {
    return value.AsString();
}

// Resolves the target actor: the connected pin, or the graph's owner entity.
API::EntityHandle ActorTarget(ExecutionContext& ctx, const Inputs& in) {
    API::EntityHandle target = GetIn(in, "Actor").AsEntity();
    if (target.IsNull()) target = ctx.OwnerEntity();
    return target;
}

LandscapeComponent* LandscapeOf(ExecutionContext& ctx, const API::EntityHandle& handle) {
    Scene* scene = ctx.GetScene();
    if (!scene || handle.IsNull()) return nullptr;
    const Entity entity = static_cast<Entity>(handle.entity);
    if (!scene->Registry().valid(entity)) return nullptr;
    if (!scene->Registry().all_of<LandscapeComponent>(entity)) return nullptr;
    return &scene->Registry().get<LandscapeComponent>(entity);
}

f32 HeightAt(const std::vector<u16>& heights, const LandscapeComponent& landscape, i32 x, i32 y) {
    const i32 vx = std::clamp(x, 0, static_cast<i32>(landscape.VertsX()) - 1);
    const i32 vy = std::clamp(y, 0, static_cast<i32>(landscape.VertsY()) - 1);
    const usize index = static_cast<usize>(vy) * landscape.VertsX() + static_cast<usize>(vx);
    if (index >= heights.size()) return 0.0f;
    const f32 normalized = (static_cast<f32>(heights[index]) / 65535.0f) * 2.0f - 1.0f;
    return normalized * landscape.heightScale;
}

}  // namespace

void RegisterSceneExtBindings(NodeRegistry& reg) {
    auto bind = [&](std::string_view id, NodeExecuteFn fn) {
        reg.RegisterRuntimeBinding(id, std::move(fn), ImplementationStatus::RuntimeBound);
    };

    bind("xg.actors_objects_and_components.get_component",
         [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
             if (auto r = RequireApi(ctx, node, "Get Component"); !r.succeeded) return r;
             const API::EntityHandle target = ActorTarget(ctx, in);
             const std::string type = StringOf(GetIn(in, "Class"));
             if (type.empty()) {
                 return ctx.Fail(node, "Get Component requires a component Class.", "XG_BAD_CLASS");
             }
             auto result = API::ComponentApi::Get(*ctx.Api(), target, type);
             if (!result) {
                 out["Component"] = RuntimeValue(API::ComponentHandle{});
                 return Ok("");
             }
             out["Component"] = RuntimeValue(result.Value());
             return Ok("");
         });

    bind("xg.actors_objects_and_components.add_component",
         [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
             if (auto r = RequireApi(ctx, node, "Add Component"); !r.succeeded) return r;
             const API::EntityHandle target = ActorTarget(ctx, in);
             const std::string type = StringOf(GetIn(in, "Class"));
             if (type.empty()) {
                 return ctx.Fail(node, "Add Component requires a component Class.", "XG_BAD_CLASS");
             }
             if (auto added = API::ComponentApi::Add(*ctx.Api(), target, type); !added) {
                 return ctx.Fail(node, added.GetError().message, "XG_COMPONENT_ADD");
             }
             auto handle = API::ComponentApi::Get(*ctx.Api(), target, type);
             out["Component"] = handle ? RuntimeValue(handle.Value()) : RuntimeValue(API::ComponentHandle{});
             return Ok("Then");
         });

    bind("xg.actors_objects_and_components.remove_component",
         [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
             if (auto r = RequireApi(ctx, node, "Remove Component"); !r.succeeded) return r;
             const API::ComponentHandle handle = GetIn(in, "Component").AsComponent();
             auto type = API::ComponentApi::HandleType(handle);
             if (!type) {
                 out["Removed"] = RuntimeValue(false);
                 return ctx.Fail(node, "Remove Component received an invalid handle.",
                                 "XG_COMPONENT_INVALID");
             }
             auto removed = API::ComponentApi::Remove(*ctx.Api(), handle.owner, type.Value());
             out["Removed"] = RuntimeValue(removed.Ok());
             if (!removed) {
                 return ctx.Fail(node, removed.GetError().message, "XG_COMPONENT_REMOVE");
             }
             return Ok("Then");
         });

    bind("xg.actors_objects_and_components.find_actors_of_class",
         [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
             if (auto r = RequireApi(ctx, node, "Find Actors Of Class"); !r.succeeded) return r;
             const std::string type = StringOf(GetIn(in, "Class"));
             i64 maxCount = 0;
             if (const auto* p = Prop(node, "MaxCount")) maxCount = p->AsInt(0);

             RuntimeArray actors;
             for (const API::EntityHandle& entity : API::SceneApi::AllEntities(*ctx.Api())) {
                 if (!type.empty()) {
                     auto has = API::EntityApi::HasComponent(*ctx.Api(), entity, type);
                     if (!has || !has.Value()) continue;
                 }
                 actors.emplace_back(entity);
                 if (maxCount > 0 && static_cast<i64>(actors.size()) >= maxCount) break;
             }
             out["Actors"] = RuntimeValue(std::move(actors));
             return Ok("");
         });

    bind("xg.actors_objects_and_components.add_actor_local_rotation",
         [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
             if (auto r = RequireApi(ctx, node, "Add Actor Local Rotation"); !r.succeeded) return r;
             const API::EntityHandle target = ActorTarget(ctx, in);
             const Math::Quat delta = GetIn(in, "Delta").AsQuat(Math::Quat::Identity());
             // Fold the delta into the authored Euler rotation, so the change is
             // visible to serialization and the inspector, not just the pose.
             const Math::Vec3 eulerDelta = QuatToEuler(delta);
             auto rotated = API::TransformApi::Rotate(*ctx.Api(), target, eulerDelta);
             out["Applied"] = RuntimeValue(rotated.Ok());
             if (!rotated) {
                 return ctx.Fail(node, rotated.GetError().message, "XG_TRANSFORM_ERR");
             }
             return Ok("Then");
         });

    // --- Landscape sampling --------------------------------------------------
    bind("xg.landscape_mesh_terrain_and_foliage.sample_terrain_height",
         [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
             LandscapeComponent* landscape = LandscapeOf(ctx, GetIn(in, "Terrain").AsEntity());
             if (landscape == nullptr || landscape->heightData.empty()) {
                 out["Height"] = RuntimeValue(0.0f);
                 out["Valid"] = RuntimeValue(false);
                 return Ok("");
             }
             const usize count = static_cast<usize>(landscape->VertsX()) * landscape->VertsY();
             auto heights = Terrain::TerrainIO::DecodeHeights(landscape->heightData, count);
             if (!heights) {
                 return ctx.Fail(node, "Sample Terrain Height: heightmap could not be decoded.",
                                 "XG_TERRAIN_DATA");
             }
             const Math::Vec2 xy = GetIn(in, "XY").AsVec2();
             bool interpolate = true;
             if (const auto* p = Prop(node, "Interpolate")) interpolate = p->AsBool(true);

             const f32 quad = landscape->quadSize > 0.0f ? landscape->quadSize : 1.0f;
             const f32 gx = xy.x / quad;
             const f32 gy = xy.y / quad;
             f32 height = 0.0f;
             if (interpolate) {
                 const i32 x0 = static_cast<i32>(std::floor(gx));
                 const i32 y0 = static_cast<i32>(std::floor(gy));
                 const f32 fx = gx - static_cast<f32>(x0);
                 const f32 fy = gy - static_cast<f32>(y0);
                 const f32 h00 = HeightAt(*heights, *landscape, x0, y0);
                 const f32 h10 = HeightAt(*heights, *landscape, x0 + 1, y0);
                 const f32 h01 = HeightAt(*heights, *landscape, x0, y0 + 1);
                 const f32 h11 = HeightAt(*heights, *landscape, x0 + 1, y0 + 1);
                 height = Math::Lerp(Math::Lerp(h00, h10, fx), Math::Lerp(h01, h11, fx), fy);
             } else {
                 height = HeightAt(*heights, *landscape,
                                   static_cast<i32>(std::round(gx)),
                                   static_cast<i32>(std::round(gy)));
             }
             // Landscape heights are relative to the landscape actor's origin.
             if (Scene* scene = ctx.GetScene()) {
                 const Entity owner = static_cast<Entity>(GetIn(in, "Terrain").AsEntity().entity);
                 if (scene->Registry().valid(owner) &&
                     scene->Registry().all_of<TransformComponent>(owner)) {
                     height += scene->Registry().get<TransformComponent>(owner).position.y;
                 }
             }
             out["Height"] = RuntimeValue(height);
             out["Valid"] = RuntimeValue(true);
             return Ok("");
         });

    bind("xg.landscape_mesh_terrain_and_foliage.sample_terrain_normal",
         [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
             LandscapeComponent* landscape = LandscapeOf(ctx, GetIn(in, "Terrain").AsEntity());
             if (landscape == nullptr || landscape->heightData.empty()) {
                 out["Normal"] = RuntimeValue(Math::Vec3{0.0f, 1.0f, 0.0f});
                 out["Valid"] = RuntimeValue(false);
                 return Ok("");
             }
             const usize count = static_cast<usize>(landscape->VertsX()) * landscape->VertsY();
             auto heights = Terrain::TerrainIO::DecodeHeights(landscape->heightData, count);
             if (!heights) {
                 return ctx.Fail(node, "Sample Terrain Normal: heightmap could not be decoded.",
                                 "XG_TERRAIN_DATA");
             }
             const Math::Vec2 xy = GetIn(in, "XY").AsVec2();
             const f32 quad = landscape->quadSize > 0.0f ? landscape->quadSize : 1.0f;
             const i32 vx = static_cast<i32>(std::round(xy.x / quad));
             const i32 vy = static_cast<i32>(std::round(xy.y / quad));
             const f32 hx1 = HeightAt(*heights, *landscape, vx + 1, vy);
             const f32 hx0 = HeightAt(*heights, *landscape, vx - 1, vy);
             const f32 hy1 = HeightAt(*heights, *landscape, vx, vy + 1);
             const f32 hy0 = HeightAt(*heights, *landscape, vx, vy - 1);
             // Central differences across two quads give the surface slope.
             const Math::Vec3 tangentX{quad * 2.0f, hx1 - hx0, 0.0f};
             const Math::Vec3 tangentY{0.0f, hy1 - hy0, quad * 2.0f};
             out["Normal"] = RuntimeValue(Math::Normalize(Math::Cross(tangentY, tangentX)));
             out["Valid"] = RuntimeValue(true);
             return Ok("");
         });
}

}  // namespace Luma::XGraph
