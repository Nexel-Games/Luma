#include "Luma/Scene/NavigationSceneSystem.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>

#include "Luma/Navigation/NavigationService.h"
#include "Luma/RHI/DebugDraw.h"
#include "Luma/Scene/Components.h"
#include "Luma/Scene/Scene.h"
#include "Luma/Terrain/TerrainData.h"
#include "Luma/Terrain/TerrainIO.h"

namespace Luma {
namespace {
Math::Vec3 AbsScale(const Math::Vec3& scale) {
    return {std::fabs(scale.x), std::fabs(scale.y), std::fabs(scale.z)};
}

Navigation::Bounds WorldBounds(const TransformComponent& transform, Math::Vec3 extent) {
    // A navigation service currently rasterizes an axis-aligned X/Z region,
    // but authoring volumes themselves may be rotated. Transform all eight
    // local corners, then use their enclosing world AABB rather than silently
    // dropping the rotation as the old scale-only code did.
    const Math::Mat4 world = transform.Matrix();
    Navigation::Bounds result{{std::numeric_limits<float>::max(), std::numeric_limits<float>::max(), std::numeric_limits<float>::max()},
                              {-std::numeric_limits<float>::max(), -std::numeric_limits<float>::max(), -std::numeric_limits<float>::max()}};
    for (int i = 0; i < 8; ++i) {
        const Math::Vec3 local{(i & 1) ? extent.x : -extent.x,
                               (i & 2) ? extent.y : -extent.y,
                               (i & 4) ? extent.z : -extent.z};
        const Math::Vec3 point{world.m[0] * local.x + world.m[4] * local.y + world.m[8] * local.z + world.m[12],
                               world.m[1] * local.x + world.m[5] * local.y + world.m[9] * local.z + world.m[13],
                               world.m[2] * local.x + world.m[6] * local.y + world.m[10] * local.z + world.m[14]};
        result.min.x = std::min(result.min.x, point.x); result.min.y = std::min(result.min.y, point.y); result.min.z = std::min(result.min.z, point.z);
        result.max.x = std::max(result.max.x, point.x); result.max.y = std::max(result.max.y, point.y); result.max.z = std::max(result.max.z, point.z);
    }
    return result;
}

Math::Vec3 TransformPoint(const Math::Mat4& matrix, const Math::Vec3& point) {
    return {matrix.m[0] * point.x + matrix.m[4] * point.y + matrix.m[8] * point.z + matrix.m[12],
            matrix.m[1] * point.x + matrix.m[5] * point.y + matrix.m[9] * point.z + matrix.m[13],
            matrix.m[2] * point.x + matrix.m[6] * point.y + matrix.m[10] * point.z + matrix.m[14]};
}

Math::Vec3 TransformVector(const Math::Mat4& matrix, const Math::Vec3& vector) {
    return {matrix.m[0] * vector.x + matrix.m[4] * vector.y + matrix.m[8] * vector.z,
            matrix.m[1] * vector.x + matrix.m[5] * vector.y + matrix.m[9] * vector.z,
            matrix.m[2] * vector.x + matrix.m[6] * vector.y + matrix.m[10] * vector.z};
}

Terrain::TerrainConfig TerrainConfigOf(const LandscapeComponent& landscape) {
    return {landscape.sectionSize, landscape.componentsX, landscape.componentsY,
            landscape.quadSize, landscape.heightScale};
}
}  // namespace

bool BuildNavigation(Scene& scene, std::size_t* outObstacleCount,
                     const std::vector<Navigation::Bounds>& externalObstacles, std::string* error) {
    entt::registry& registry = scene.Registry();
    Navigation::BuildSettings settings;
    bool foundBounds = false;
    for (auto [entity, volume, transform] : registry.view<NavMeshBoundsVolumeComponent, TransformComponent>().each()) {
        (void)entity;
        if (!volume.enabled) continue;
        const Navigation::Bounds bounds = WorldBounds(transform, volume.boundsExtent);
        if (!bounds.IsValid()) continue;
        if (!foundBounds) {
            settings.bounds = bounds;
            settings.cellSize = volume.cellSize;
            settings.agentRadius = volume.agentRadius;
            settings.maxStepHeight = volume.maxStepHeight;
            settings.maxWalkableSlopeDegrees = volume.maxWalkableSlopeDegrees;
            foundBounds = true;
        } else {
            // Multiple placed bounds are merged into one derived data set; this
            // preserves reachability across adjacent volumes until tiled data is
            // introduced, instead of silently ignoring later volumes.
            settings.bounds.min.x = std::min(settings.bounds.min.x, bounds.min.x);
            settings.bounds.min.y = std::min(settings.bounds.min.y, bounds.min.y);
            settings.bounds.min.z = std::min(settings.bounds.min.z, bounds.min.z);
            settings.bounds.max.x = std::max(settings.bounds.max.x, bounds.max.x);
            settings.bounds.max.y = std::max(settings.bounds.max.y, bounds.max.y);
            settings.bounds.max.z = std::max(settings.bounds.max.z, bounds.max.z);
            settings.cellSize = std::min(settings.cellSize, volume.cellSize);
            settings.agentRadius = std::max(settings.agentRadius, volume.agentRadius);
            settings.maxStepHeight = std::min(settings.maxStepHeight, volume.maxStepHeight);
            settings.maxWalkableSlopeDegrees = std::min(settings.maxWalkableSlopeDegrees,
                                                        volume.maxWalkableSlopeDegrees);
        }
    }
    if (!foundBounds) {
        scene.Navigation().Clear();
        if (outObstacleCount) *outObstacleCount = 0;
        if (error) *error = "Add and enable a Nav Mesh Bounds Volume.";
        return false;
    }

    constexpr float kMaxGridDimension = 4096.0f;
    const float width = settings.bounds.max.x - settings.bounds.min.x;
    const float height = settings.bounds.max.z - settings.bounds.min.z;
    const float minimumCellSize = std::max(width, height) / kMaxGridDimension;
    if (settings.cellSize < minimumCellSize) {
        // Do not retain a previous successful build when the current authoring
        // values fail. Showing stale cells in another volume is worse than
        // showing no cells and made the limit failure look like a transform bug.
        scene.Navigation().Clear();
        if (outObstacleCount) *outObstacleCount = 0;
        if (error) {
            const float rounded = std::ceil(minimumCellSize * 1000.0f) / 1000.0f;
            *error = "Bounds exceed the 4096 x 4096 grid limit at this Cell Size. Increase Cell Size to at least " +
                     std::to_string(rounded) + ".";
        }
        return false;
    }

    // Terrain is stored directly on LandscapeComponent, so navigation can bake
    // against the same authoritative surface in editor, PIE and standalone.
    // A bounds volume is merely a bake region: a cell without terrain beneath
    // it is deliberately not walkable.
    auto landscapes = registry.view<const LandscapeComponent, const TransformComponent>();
    for (const Entity entity : landscapes) {
        const auto& landscape = landscapes.get<const LandscapeComponent>(entity);
        const auto& transform = landscapes.get<const TransformComponent>(entity);
        const Terrain::TerrainConfig config = TerrainConfigOf(landscape);
        const usize count = static_cast<usize>(config.VertsX()) * config.VertsY();
        const auto heights = Terrain::TerrainIO::DecodeHeights(landscape.heightData, count);
        if (!heights) continue;
        auto terrain = std::make_shared<Terrain::TerrainData>(config);
        for (u32 z = 0; z < config.VertsY(); ++z)
            for (u32 x = 0; x < config.VertsX(); ++x)
                terrain->SetRawHeight(x, z, (*heights)[static_cast<usize>(z) * config.VertsX() + x]);
        const Math::Mat4 localFromWorld = Math::Inverse(transform.Matrix());
        const Math::Mat4 worldFromLocal = transform.Matrix();
        const float halfX = config.ExtentX() * 0.5f, halfZ = config.ExtentY() * 0.5f;
        const Navigation::Bounds bounds = settings.bounds;
        settings.surfaceSampler = [terrain = std::move(terrain), localFromWorld, worldFromLocal, halfX, halfZ, bounds]
            (float worldX, float worldZ, Math::Vec3& surface, float& slopeDegrees) {
            const Math::Vec3 local = TransformPoint(localFromWorld, {worldX, 0.0f, worldZ});
            if (local.x < -halfX || local.x > halfX || local.z < -halfZ || local.z > halfZ) return false;
            const float y = terrain->SampleWorldHeight(local.x, local.z);
            surface = TransformPoint(worldFromLocal, {local.x, y, local.z});
            if (surface.y < bounds.min.y || surface.y > bounds.max.y) return false;
            const float step = std::max(terrain->Config().quadSize, 0.01f);
            const float hx0 = terrain->SampleWorldHeight(local.x - step, local.z);
            const float hx1 = terrain->SampleWorldHeight(local.x + step, local.z);
            const float hz0 = terrain->SampleWorldHeight(local.x, local.z - step);
            const float hz1 = terrain->SampleWorldHeight(local.x, local.z + step);
            const Math::Vec3 normal = Math::Normalize(TransformVector(worldFromLocal,
                Math::Normalize(Math::Vec3{hx0 - hx1, 2.0f * step, hz0 - hz1})));
            slopeDegrees = std::acos(std::clamp(Math::Dot(normal, Math::Vec3{0, 1, 0}), -1.0f, 1.0f)) *
                           (180.0f / Math::kPi);
            return true;
        };
        break;  // one landscape is the current Scene terrain contract.
    }

    std::size_t obstacleCount = 0;
    for (auto [entity, obstacle, transform] : registry.view<NavigationObstacleComponent, TransformComponent>().each()) {
        (void)entity;
        if (!obstacle.enabled || !obstacle.carveNavigation) continue;
        settings.obstacles.push_back(WorldBounds(transform, obstacle.boundsExtent));
        ++obstacleCount;
    }
    // An excluding modifier uses the same carve representation. Cost modifiers
    // are retained as authoring data until per-cell area classes are introduced.
    for (auto [entity, modifier, transform] : registry.view<NavigationModifierComponent, TransformComponent>().each()) {
        (void)entity;
        if (!modifier.enabled || !modifier.excludeFromNavigation) continue;
        settings.obstacles.push_back(WorldBounds(transform, modifier.boundsExtent));
        ++obstacleCount;
    }
    for (const Navigation::Bounds& obstacle : externalObstacles) {
        if (!obstacle.IsValid()) continue;
        settings.obstacles.push_back(obstacle);
        ++obstacleCount;
    }
    for (auto [entity, link, transform] : registry.view<NavigationLinkComponent, TransformComponent>().each()) {
        (void)entity;
        if (!link.enabled) continue;
        const Math::Vec3 scale = AbsScale(transform.scale);
        settings.links.push_back({transform.position + Math::Vec3{link.startOffset.x * scale.x, link.startOffset.y * scale.y, link.startOffset.z * scale.z},
                                  transform.position + Math::Vec3{link.endOffset.x * scale.x, link.endOffset.y * scale.y, link.endOffset.z * scale.z},
                                  link.bidirectional, link.traversalCost});
    }
    if (outObstacleCount) *outObstacleCount = obstacleCount;
    const bool generated = scene.Navigation().RequestRebuild(settings);
    if (!generated) {
        scene.Navigation().Clear();
        if (error) *error = "Navigation generation failed for the current bounds.";
    }
    return generated;
}

bool BuildNavigationPreview(Scene& scene) {
    const auto volumes = scene.Registry().view<const NavMeshBoundsVolumeComponent>();
    for (const Entity entity : volumes) {
        const auto& volume = volumes.get<const NavMeshBoundsVolumeComponent>(entity);
        if (volume.enabled && volume.buildOnLoad) return BuildNavigation(scene);
    }
    return false;
}

void ClearNavigation(Scene& scene) { scene.Navigation().Clear(); }

bool RequestNavigationMove(Scene& scene, Entity entity, Math::Vec3 destination, std::string* error) {
    if (!scene.IsValid(entity)) { if (error) *error = "Invalid Actor"; return false; }
    auto& registry = scene.Registry();
    auto* agent = registry.try_get<NavigationAgentComponent>(entity);
    auto* follower = registry.try_get<PathFollowingComponent>(entity);
    const auto* transform = registry.try_get<TransformComponent>(entity);
    if (!agent || !follower || !transform) { if (error) *error = "Actor requires Navigation Agent and Path Following components"; return false; }
    const Navigation::Path path = scene.Navigation().Service().FindPath(transform->position, destination, agent->allowPartialPath);
    if (!path || (path.partial && !agent->allowPartialPath)) {
        agent->movementStatus = NavigationMovementStatus::Failed;
        agent->hasValidPath = false;
        if (error) *error = "Destination Unreachable";
        return false;
    }
    agent->currentDestination = destination;
    agent->pathPoints = path.points;
    agent->remainingDistance = path.length;
    agent->hasValidPath = true;
    agent->moveRequested = true;
    agent->movementStatus = NavigationMovementStatus::PathPending;
    follower->currentWaypoint = path.points.size() > 1 ? 1u : 0u;
    follower->secondsWithoutProgress = 0.0f;
    follower->lastRemainingDistance = path.length;
    return true;
}

bool CancelNavigationMove(Scene& scene, Entity entity) {
    auto* agent = scene.Registry().try_get<NavigationAgentComponent>(entity);
    if (!agent) return false;
    agent->moveRequested = false;
    agent->hasValidPath = false;
    agent->pathPoints.clear();
    agent->remainingDistance = 0.0f;
    agent->movementStatus = NavigationMovementStatus::Aborted;
    return true;
}

void DrawNavigationDebug(const Scene& scene, DebugDraw& draw) {
    const Navigation::NavigationService& navigation = scene.Navigation().Service();
    bool showGenerated = false;
    for (auto [entity, volume, transform] : scene.Registry().view<const NavMeshBoundsVolumeComponent, const TransformComponent>().each()) {
        (void)entity;
        if (!volume.enabled) continue;
        if (volume.showBounds) {
            // This is the authoring volume, so moving/rotating/scaling its
            // Transform is visible immediately even before generation.
            draw.OrientedBox(transform.Matrix(), volume.boundsExtent, {1.0f, 0.58f, 0.05f}, DebugDraw::Mode::Overlay);
        }
        showGenerated = showGenerated || volume.showNavigationMesh;
    }
    if (!showGenerated || !navigation.IsBuilt()) return;
    // The editor supplies the filled, depth-tested surface preview from these
    // baked cells. Keep this scene-system diagnostic limited to bounds, paths,
    // and agents so the old wireframe-cell rendering cannot obscure it.

    // A live agent test must make both its requested route and current state
    // inspectable. These are transient runtime values, never scene data.
    for (auto [entity, agent, transform] : scene.Registry().view<const NavigationAgentComponent, const TransformComponent>().each()) {
        (void)entity;
        const Math::Vec3 stateColor = agent.movementStatus == NavigationMovementStatus::Failed
                                          ? Math::Vec3{0.95f, 0.12f, 0.12f}
                                          : agent.movementStatus == NavigationMovementStatus::Completed
                                                ? Math::Vec3{0.15f, 0.95f, 0.2f}
                                                : Math::Vec3{0.1f, 0.75f, 1.0f};
        draw.Sphere(transform.position + Math::Vec3{0.0f, 0.25f, 0.0f}, 0.25f, stateColor,
                    DebugDraw::Mode::Overlay, 12);
        if (agent.pathPoints.empty()) continue;
        Math::Vec3 previous = transform.position + Math::Vec3{0.0f, 0.12f, 0.0f};
        const std::size_t start = std::min<std::size_t>(agent.pathPoints.size(),
                                                         agent.hasValidPath ? 0 : agent.pathPoints.size());
        for (std::size_t point = start; point < agent.pathPoints.size(); ++point) {
            const Math::Vec3 current = agent.pathPoints[point] + Math::Vec3{0.0f, 0.12f, 0.0f};
            draw.Line(previous, current, stateColor, DebugDraw::Mode::Overlay);
            draw.Sphere(current, 0.08f, stateColor, DebugDraw::Mode::Overlay, 8);
            previous = current;
        }
    }
}

}  // namespace Luma
