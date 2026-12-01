#include "Luma/CRXSH/Engine/PhysicsDebugDraw.h"

#include <algorithm>
#include <cmath>

#include "Luma/CRXSH/Engine/PhysicsComponents.h"
#include "Luma/CRXSH/Engine/PhysicsSceneSystem.h"
#include "Luma/RHI/DebugDraw.h"
#include "Luma/RHI/MeshData.h"
#include "Luma/Scene/Components.h"
#include "Luma/Scene/Scene.h"

namespace Luma {
namespace {

Math::Vec3 AbsScale(const TransformComponent& transform) {
    return {std::abs(transform.scale.x), std::abs(transform.scale.y),
            std::abs(transform.scale.z)};
}

Math::Vec3 TransformPoint(const Math::Mat4& m, const Math::Vec3& p) {
    return {m.m[0] * p.x + m.m[4] * p.y + m.m[8] * p.z + m.m[12],
            m.m[1] * p.x + m.m[5] * p.y + m.m[9] * p.z + m.m[13],
            m.m[2] * p.x + m.m[6] * p.y + m.m[10] * p.z + m.m[14]};
}

Math::Vec3 AxisY(const Math::Mat4& m) {
    return Math::Normalize(Math::Vec3{m.m[4], m.m[5], m.m[6]});
}

Math::Mat4 WithoutScale(const Math::Mat4& m) {
    Math::Mat4 result = m;
    const Math::Vec3 x = Math::Normalize(Math::Vec3{m.m[0], m.m[1], m.m[2]});
    const Math::Vec3 y = Math::Normalize(Math::Vec3{m.m[4], m.m[5], m.m[6]});
    const Math::Vec3 z = Math::Normalize(Math::Vec3{m.m[8], m.m[9], m.m[10]});
    result.m[0] = x.x; result.m[1] = x.y; result.m[2] = x.z;
    result.m[4] = y.x; result.m[5] = y.y; result.m[6] = y.z;
    result.m[8] = z.x; result.m[9] = z.y; result.m[10] = z.z;
    return result;
}

void Point(DebugDraw& dd, const Math::Vec3& p, const Math::Vec3& color, f32 size = 0.035f) {
    dd.Line(p - Math::Vec3{size, 0.0f, 0.0f}, p + Math::Vec3{size, 0.0f, 0.0f}, color);
    dd.Line(p - Math::Vec3{0.0f, size, 0.0f}, p + Math::Vec3{0.0f, size, 0.0f}, color);
    dd.Line(p - Math::Vec3{0.0f, 0.0f, size}, p + Math::Vec3{0.0f, 0.0f, size}, color);
}

void MeshEdges(const MeshData& mesh, DebugDraw& dd, const Math::Vec3& edgeColor,
               const Math::Vec3& pointColor) {
    for (usize i = 0; i + 2 < mesh.indices.size(); i += 3) {
        const u32 ia = mesh.indices[i], ib = mesh.indices[i + 1], ic = mesh.indices[i + 2];
        if (ia >= mesh.vertices.size() || ib >= mesh.vertices.size() || ic >= mesh.vertices.size()) continue;
        const Math::Vec3& a = mesh.vertices[ia].position;
        const Math::Vec3& b = mesh.vertices[ib].position;
        const Math::Vec3& c = mesh.vertices[ic].position;
        dd.Line(a, b, edgeColor); dd.Line(b, c, edgeColor); dd.Line(c, a, edgeColor);
    }
    for (const MeshVertex& vertex : mesh.vertices) Point(dd, vertex.position, pointColor);
}

void RestCloth(const TransformComponent& transform, const ClothComponent& cloth,
               DebugDraw& dd, const Math::Vec3& color) {
    const u32 nx = std::max(2u, cloth.resolutionX), nz = std::max(2u, cloth.resolutionZ);
    const Math::Mat4 model = transform.Matrix();
    auto position = [&](u32 x, u32 z) {
        const f32 u = static_cast<f32>(x) / static_cast<f32>(nx - 1) - 0.5f;
        const f32 v = static_cast<f32>(z) / static_cast<f32>(nz - 1) - 0.5f;
        const Math::Vec3 local = cloth.orientation == 0
            ? Math::Vec3{u * cloth.width, 0.0f, v * cloth.height}
            : Math::Vec3{u * cloth.width, -v * cloth.height, 0.0f};
        return TransformPoint(model, local);
    };
    for (u32 z = 0; z < nz; ++z) for (u32 x = 0; x < nx; ++x) {
        const Math::Vec3 p = position(x, z);
        Point(dd, p, color);
        if (x + 1 < nx) dd.Line(p, position(x + 1, z), color);
        if (z + 1 < nz) dd.Line(p, position(x, z + 1), color);
    }
}

}  // namespace

void DrawPhysicsColliders(const Scene& scene, DebugDraw& dd, const Math::Vec3& color) {
    const auto& registry = scene.Registry();
    auto transforms = registry.view<const TransformComponent>();
    for (Entity entity : transforms) {
        const auto& transform = transforms.get<const TransformComponent>(entity);
        const Math::Mat4 model = transform.Matrix();
        const Math::Vec3 scale = AbsScale(transform);
        Math::Vec3 shapeColor = color;
        if (const auto* box = registry.try_get<BoxColliderComponent>(entity)) {
            if (box->isTrigger) shapeColor = {1.0f, 0.65f, 0.15f};
            dd.OrientedBox(WithoutScale(model), {box->halfExtents.x * scale.x,
                                   box->halfExtents.y * scale.y,
                                   box->halfExtents.z * scale.z}, shapeColor);
        } else if (const auto* sphere = registry.try_get<SphereColliderComponent>(entity)) {
            if (sphere->isTrigger) shapeColor = {1.0f, 0.65f, 0.15f};
            dd.Sphere(transform.position, sphere->radius * std::max({scale.x, scale.y, scale.z}),
                      shapeColor);
        } else if (const auto* capsule = registry.try_get<CapsuleColliderComponent>(entity)) {
            if (capsule->isTrigger) shapeColor = {1.0f, 0.65f, 0.15f};
            const Math::Vec3 axis = AxisY(model);
            const f32 halfHeight = capsule->halfHeight * scale.y;
            const f32 radius = capsule->radius * std::max(scale.x, scale.z);
            dd.Capsule(transform.position - axis * halfHeight,
                       transform.position + axis * halfHeight, radius, shapeColor);
        }
        if (const auto* character = registry.try_get<PhysicsCharacterControllerComponent>(entity)) {
            const Math::Vec3 axis = AxisY(model);
            const f32 cylinderHalf = std::max(0.0f, character->height * 0.5f - character->radius);
            dd.Capsule(transform.position - axis * cylinderHalf,
                       transform.position + axis * cylinderHalf, character->radius,
                       {0.95f, 0.85f, 0.2f});
        }
        if (const auto* vehicle = registry.try_get<VehicleComponent>(entity)) {
            const f32 halfTrack = vehicle->trackWidth * 0.5f;
            const f32 halfBase = vehicle->wheelBase * 0.5f;
            const Math::Vec3 wheelColor{0.75f, 0.45f, 1.0f};
            for (f32 x : {-halfTrack, halfTrack}) for (f32 z : {-halfBase, halfBase}) {
                const Math::Vec3 mount = TransformPoint(model, {x, -vehicle->wheelMountHeight, z});
                const Math::Vec3 wheel = mount - AxisY(model) * vehicle->suspensionRestLength;
                dd.Line(mount, wheel, wheelColor);
                dd.Sphere(wheel, vehicle->wheelRadius, wheelColor, DebugDraw::Mode::DepthTested, 12);
            }
        }
    }
}

void DrawPhysicsDeformables(Scene& scene, DebugDraw& dd, const Math::Vec3& color) {
    PhysicsSceneSystem* physics = ActivePhysicsSystem(scene);
    MeshData mesh;
    auto& registry = scene.Registry();
    for (Entity entity : registry.view<ClothComponent>()) {
        if (physics && physics->GetClothRenderMesh(scene, entity, mesh)) {
            MeshEdges(mesh, dd, color, {1.0f, 0.45f, 0.15f});
        } else if (const auto* transform = registry.try_get<TransformComponent>(entity)) {
            RestCloth(*transform, registry.get<ClothComponent>(entity), dd, color);
        }
    }
    for (Entity entity : registry.view<SoftBodyComponent>()) {
        if (physics && physics->GetSoftBodyRenderMesh(scene, entity, mesh)) {
            MeshEdges(mesh, dd, color, {1.0f, 0.45f, 0.15f});
        } else if (const auto* transform = registry.try_get<TransformComponent>(entity)) {
            const auto& soft = registry.get<SoftBodyComponent>(entity);
            dd.OrientedBox(transform->Matrix(), soft.halfExtents, color);
            const Math::Vec3 scale = AbsScale(*transform);
            for (u32 z = 0; z < std::max(2u, soft.resolutionZ); ++z)
                for (u32 y = 0; y < std::max(2u, soft.resolutionY); ++y)
                    for (u32 x = 0; x < std::max(2u, soft.resolutionX); ++x) {
                        const Math::Vec3 local{
                            -soft.halfExtents.x + 2.0f * soft.halfExtents.x * x / (std::max(2u, soft.resolutionX) - 1),
                            -soft.halfExtents.y + 2.0f * soft.halfExtents.y * y / (std::max(2u, soft.resolutionY) - 1),
                            -soft.halfExtents.z + 2.0f * soft.halfExtents.z * z / (std::max(2u, soft.resolutionZ) - 1)};
                        Point(dd, TransformPoint(transform->Matrix(), local), {1.0f, 0.45f, 0.15f},
                              0.03f * std::max({scale.x, scale.y, scale.z}));
                    }
        }
    }
}

}  // namespace Luma
