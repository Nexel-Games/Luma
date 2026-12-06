#include "Luma/XGraph/Nodes/BuiltinNodes.h"

#include <algorithm>
#include <cmath>

#include "Luma/Navigation/NavigationService.h"
#include "Luma/Scene/Scene.h"

namespace Luma::XGraph {
namespace {
using Inputs = std::unordered_map<std::string, RuntimeValue>;
using Outputs = std::unordered_map<std::string, RuntimeValue>;

RuntimeValue GetIn(const Inputs& in, std::string_view key, RuntimeValue fallback = {}) {
    const auto it = in.find(std::string(key));
    return it != in.end() ? it->second : std::move(fallback);
}

NodeExecutionResult Ok(std::string next = "Then") { return {true, std::move(next), false, {}}; }

Navigation::NavigationService* NavigationData(ExecutionContext& ctx) {
    // Navigation is a Scene-owned runtime resource. This preserves editor/PIE/
    // standalone isolation and makes destroyed-world access fail safely.
    Scene* scene = ctx.GetScene();
    return scene ? &scene->Navigation().Service() : nullptr;
}

Navigation::Bounds BoundsFrom(const RuntimeValue& value) {
    Navigation::Bounds bounds;
    if (const auto* structure = std::get_if<RuntimeStruct>(&value.data)) {
        const auto min = structure->find("Min");
        const auto max = structure->find("Max");
        if (min != structure->end() && max != structure->end()) {
            bounds.min = min->second.AsVec3();
            bounds.max = max->second.AsVec3();
        }
    }
    // Accept a positive half-extent for authoring paths that currently expose Bounds3
    // as a plain vector. This compatibility route is removed once Bounds3 is registered.
    if (!bounds.IsValid()) {
        const Math::Vec3 extent = value.AsVec3();
        if (extent.x > 0.0f && extent.z > 0.0f) {
            bounds.min = {-extent.x, -std::max(0.0f, extent.y), -extent.z};
            bounds.max = {extent.x, std::max(0.0f, extent.y), extent.z};
        }
    }
    return bounds;
}

RuntimeValue PathValue(const Navigation::Path& path) {
    RuntimeArray points;
    points.reserve(path.points.size());
    for (const Math::Vec3 point : path.points) points.emplace_back(point);
    return RuntimeValue(std::move(points), "NavPathRef");
}

const RuntimeArray* PathPoints(const RuntimeValue& value) {
    return std::get_if<RuntimeArray>(&value.data);
}
}  // namespace

void RegisterNavigationBindings(NodeRegistry& reg) {
    auto bind = [&](std::string_view id, NodeExecuteFn fn) {
        reg.RegisterRuntimeBinding(id, std::move(fn), ImplementationStatus::RuntimeBound);
    };

    bind("xg.navigation_and_paths.find_nav_path", [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
        Navigation::NavigationService* navigation = NavigationData(ctx);
        const auto path = navigation ? navigation->FindPath(GetIn(in, "Start").AsVec3(), GetIn(in, "Goal").AsVec3(), true) : Navigation::Path{};
        out["Path"] = PathValue(path);
        out["Success"] = RuntimeValue(static_cast<bool>(path) && !path.partial);
        return Ok("");
    });
    bind("xg.navigation_and_paths.random_reachable_point", [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
        Math::Vec3 point{};
        Navigation::NavigationService* navigation = NavigationData(ctx);
        const bool found = navigation && navigation->RandomReachablePoint(GetIn(in, "Origin").AsVec3(), static_cast<float>(GetIn(in, "Radius").AsFloat()), static_cast<unsigned int>(GetIn(in, "Seed").AsInt()), point);
        out["Point"] = RuntimeValue(point); out["Found"] = RuntimeValue(found); return Ok("");
    });
    bind("xg.navigation_and_paths.project_to_navigation", [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
        Math::Vec3 projected{}; Navigation::NavigationService* navigation = NavigationData(ctx); const bool found = navigation && navigation->ProjectPoint(GetIn(in, "Point").AsVec3(), projected);
        out["Projected"] = RuntimeValue(projected); out["Found"] = RuntimeValue(found); return Ok("");
    });
    bind("xg.navigation_and_paths.get_path_length", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        const auto path = in.find("Path");
        float length = 0.0f;
        const RuntimeArray* points = path == in.end() ? nullptr : PathPoints(path->second);
        if (points) for (size_t i = 1; i < points->size(); ++i) {
            const Math::Vec3 delta = (*points)[i].AsVec3() - (*points)[i - 1].AsVec3(); length += std::sqrt(Math::Dot(delta, delta));
        }
        out["Length"] = RuntimeValue(length); return Ok("");
    });
    bind("xg.navigation_and_paths.get_path_points", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        const auto path = in.find("Path");
        const RuntimeArray* points = path == in.end() ? nullptr : PathPoints(path->second); out["Points"] = RuntimeValue(points ? *points : RuntimeArray{}, "Array<Vector3>"); return Ok("");
    });
    bind("xg.navigation_and_paths.is_reachable", [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
        Navigation::NavigationService* navigation = NavigationData(ctx);
        out["Reachable"] = RuntimeValue(navigation && navigation->IsReachable(GetIn(in, "Start").AsVec3(), GetIn(in, "Goal").AsVec3())); return Ok("");
    });
    bind("xg.navigation_and_paths.set_area_cost", [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
        const float cost = static_cast<float>(GetIn(in, "Cost", RuntimeValue(1.0)).AsFloat(1.0));
        Navigation::NavigationService* navigation = NavigationData(ctx);
        const bool applied = navigation && navigation->IsBuilt() && cost > 0.0f;
        if (applied) navigation->SetAreaCost(cost);
        out["Applied"] = RuntimeValue(applied); return Ok("Then");
    });
    bind("xg.navigation_and_paths.request_nav_rebuild", [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
        Navigation::BuildSettings settings; settings.bounds = BoundsFrom(GetIn(in, "Bounds"));
        Scene* scene = ctx.GetScene();
        out["Queued"] = RuntimeValue(scene && scene->Navigation().RequestRebuild(settings)); return Ok("Then");
    });
}

}  // namespace Luma::XGraph
