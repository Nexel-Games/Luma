#include "Luma/CRXSH/Engine/PhysicsSceneSystem.h"

#include <algorithm>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <unordered_map>

#include "Luma/CRXSH/Engine/PhysicsComponents.h"
#include "Luma/CRXSH/Engine/PhysicsConvert.h"
#include "Luma/Scene/Components.h"
#include "Luma/Scene/Scene.h"
#include "Luma/Terrain/TerrainData.h"
#include "Luma/Terrain/TerrainIO.h"

#include <Luma/CRXSH/Collision/CollisionEvents.hpp>
#include "Luma/RHI/MeshData.h"

#include <Luma/CRXSH/Core/PhysicsWorld.hpp>
#include <Luma/CRXSH/Gameplay/CharacterController.hpp>
#include <Luma/CRXSH/Particles/ClothSimulator.hpp>
#include <Luma/CRXSH/SoftBody/SoftBodySimulator.hpp>
#include <Luma/CRXSH/Vehicles/RaycastVehicle.hpp>

namespace Luma {

namespace {

CRXSH::MotionType ToKernelMotion(BodyMotionType m) {
    switch (m) {
        case BodyMotionType::Static:    return CRXSH::MotionType::Static;
        case BodyMotionType::Kinematic: return CRXSH::MotionType::Kinematic;
        case BodyMotionType::Dynamic:   return CRXSH::MotionType::Dynamic;
    }
    return CRXSH::MotionType::Static;
}

PhysicsEventType ToEngineEvent(CRXSH::Collision::CollisionEventType t) {
    using K = CRXSH::Collision::CollisionEventType;
    switch (t) {
        case K::CollisionEnter: return PhysicsEventType::CollisionEnter;
        case K::CollisionStay:  return PhysicsEventType::CollisionStay;
        case K::CollisionExit:  return PhysicsEventType::CollisionExit;
        case K::TriggerEnter:   return PhysicsEventType::TriggerEnter;
        case K::TriggerStay:    return PhysicsEventType::TriggerStay;
        case K::TriggerExit:    return PhysicsEventType::TriggerExit;
    }
    return PhysicsEventType::CollisionEnter;
}

void ApplyFilter(const entt::registry& reg, entt::entity e, CRXSH::Collision::ColliderDesc& out) {
    auto set = [&out](bool isTrigger, u32 layer, u32 mask) {
        out.filter.layer = layer;
        out.filter.mask = mask;
        out.filter.isSensor = isTrigger;
    };
    if (const auto* c = reg.try_get<BoxColliderComponent>(e))      set(c->isTrigger, c->layer, c->collidesWith);
    else if (const auto* s = reg.try_get<SphereColliderComponent>(e))  set(s->isTrigger, s->layer, s->collidesWith);
    else if (const auto* p = reg.try_get<CapsuleColliderComponent>(e)) set(p->isTrigger, p->layer, p->collidesWith);
    else if (const auto* m = reg.try_get<MeshColliderComponent>(e))    set(m->isTrigger, m->layer, m->collidesWith);
    else if (const auto* t = reg.try_get<TerrainColliderComponent>(e)) set(false, t->layer, t->collidesWith);
}

// The landscape's heightmap as a kernel height field (entity scale baked in;
// position and rotation are the body's transform). Null when it has no
// usable height data.
std::shared_ptr<const CRXSH::Collision::HeightfieldData> BuildTerrainHeightfield(const LandscapeComponent& land,
                                                                                const Math::Vec3& scale) {
    const Terrain::TerrainConfig config{land.sectionSize, land.componentsX, land.componentsY, land.quadSize,
                                        land.heightScale};
    if (config.VertsX() < 2 || config.VertsY() < 2 || land.heightData.empty()) return nullptr;
    const usize count = static_cast<usize>(config.VertsX()) * config.VertsY();
    auto raw = Terrain::TerrainIO::DecodeHeights(land.heightData, count);
    if (!raw) return nullptr;
    auto data = std::make_shared<CRXSH::Collision::HeightfieldData>();
    const f32 mid = static_cast<f32>(Terrain::kHeightMidpoint);
    data->samplesX = config.VertsX();
    data->samplesZ = config.VertsY();
    data->spacingX = config.quadSize * std::fabs(scale.x);
    data->spacingZ = config.quadSize * std::fabs(scale.z);
    data->heights.resize(count);
    for (u32 z = 0; z < config.VertsY(); ++z)
        for (u32 x = 0; x < config.VertsX(); ++x)
        {
            const usize k = static_cast<usize>(z) * config.VertsX() + x;
            // Same mapping as TerrainData::WorldHeight (raw u16 around the midpoint).
            data->heights[k] = (static_cast<f32>((*raw)[k]) - mid) / mid * config.heightScale * scale.y;
        }
    data->updateBounds();
    if (data->spacingX <= 0.0f || data->spacingZ <= 0.0f) return nullptr;
    return data;
}

// Convex-hull points (local space, entity scale baked in) for a mesh collider.
// Small meshes keep all vertices; large meshes are reduced to their extreme
// points along 26 directions (a bounded k-DOP convex approximation) so the
// support function stays cheap.
void BuildMeshHullPoints(const std::vector<Math::Vec3>& src, const Math::Vec3& scale,
                         std::vector<CRXSH::Math::Vec3>& out) {
    auto scaled = [&](const Math::Vec3& p) {
        return CRXSH::Math::Vec3{p.x * scale.x, p.y * scale.y, p.z * scale.z};
    };
    if (src.empty()) return;
    if (src.size() <= 256) {
        out.reserve(src.size());
        for (const Math::Vec3& p : src) out.push_back(scaled(p));
        return;
    }
    for (int dx = -1; dx <= 1; ++dx)
        for (int dy = -1; dy <= 1; ++dy)
            for (int dz = -1; dz <= 1; ++dz) {
                if (dx == 0 && dy == 0 && dz == 0) continue;
                usize best = 0;
                f32 bestDot = -std::numeric_limits<f32>::max();
                for (usize i = 0; i < src.size(); ++i) {
                    const f32 d = src[i].x * static_cast<f32>(dx) + src[i].y * static_cast<f32>(dy) +
                                  src[i].z * static_cast<f32>(dz);
                    if (d > bestDot) { bestDot = d; best = i; }
                }
                out.push_back(scaled(src[best]));
            }
}

// Builds a mesh collider from a ProMesh: the geometry is split into connected
// components (vertices joined through shared faces), and each component becomes
// its own convex hull. Disjoint pieces (open stair treads, window bars, door
// jambs) therefore collide as separate solids rather than one merged hull; a
// single connected piece yields one hull. Returns false if nothing usable.
bool BuildMeshColliderShape(const ProMeshComponent& pm, const Math::Vec3& scale,
                            CRXSH::Collision::ColliderDesc& out) {
    const std::vector<Math::Vec3>& pos = pm.mesh.positions;
    const usize vn = pos.size();
    if (vn < 4) return false;

    // Fall back to a single hull over all vertices when there is no face
    // connectivity to decompose by.
    auto singleHull = [&]() -> bool {
        CRXSH::Collision::ConvexShape hull;
        BuildMeshHullPoints(pos, scale, hull.points);
        if (hull.points.size() < 4) return false;
        out.shape = std::move(hull);
        return true;
    };
    if (pm.mesh.faces.empty()) return singleHull();

    // Union-find over vertices connected through shared faces.
    std::vector<u32> parent(vn);
    for (u32 i = 0; i < vn; ++i) parent[i] = i;
    std::function<u32(u32)> find = [&](u32 x) {
        while (parent[x] != x) { parent[x] = parent[parent[x]]; x = parent[x]; }
        return x;
    };
    auto unite = [&](u32 a, u32 b) { parent[find(a)] = find(b); };
    for (const auto& f : pm.mesh.faces)
        for (usize k = 1; k < f.vertices.size(); ++k)
            if (f.vertices[0] < vn && f.vertices[k] < vn) unite(f.vertices[0], f.vertices[k]);

    std::unordered_map<u32, std::vector<Math::Vec3>> groups;
    for (u32 i = 0; i < vn; ++i) groups[find(i)].push_back(pos[i]);

    std::vector<CRXSH::Collision::ConvexShape> hulls;
    for (auto& [root, pts] : groups) {
        if (pts.size() < 4) continue;
        CRXSH::Collision::ConvexShape hull;
        BuildMeshHullPoints(pts, scale, hull.points);
        if (hull.points.size() >= 4) hulls.push_back(std::move(hull));
    }
    if (hulls.empty()) return singleHull();

    if (hulls.size() == 1) {
        out.shape = std::move(hulls.front());
        return true;
    }
    auto compound = std::make_shared<CRXSH::Collision::CompoundShape>();
    compound->children.reserve(hulls.size());
    const f32 frac = 1.0f / static_cast<f32>(hulls.size());
    for (auto& h : hulls) {
        CRXSH::Collision::CompoundChild child;
        child.shape = std::move(h);
        child.localTransform = CRXSH::Math::Transform::identity();
        child.massFraction = frac;
        compound->children.push_back(std::move(child));
    }
    out.shape = std::move(compound);
    return true;
}

// Fan-triangulates a ProMesh's polygon faces into a triangle soup (local space,
// no scale). Leaves `outIdx` empty when the mesh has no faces (a point cloud),
// which the triangle-mesh path treats as "no geometry".
void TriangulateProMesh(const ProMeshComponent& pm, std::vector<Math::Vec3>& outPos,
                        std::vector<u32>& outIdx) {
    outPos = pm.mesh.positions;
    const u32 vn = static_cast<u32>(outPos.size());
    for (const auto& f : pm.mesh.faces) {
        if (f.vertices.size() < 3) continue;
        const u32 v0 = static_cast<u32>(f.vertices[0]);
        for (usize k = 1; k + 1 < f.vertices.size(); ++k) {
            const u32 v1 = static_cast<u32>(f.vertices[k]);
            const u32 v2 = static_cast<u32>(f.vertices[k + 1]);
            if (v0 < vn && v1 < vn && v2 < vn) {
                outIdx.push_back(v0);
                outIdx.push_back(v1);
                outIdx.push_back(v2);
            }
        }
    }
}

// Builds a concave triangle-mesh shape from a triangle soup, baking entity
// scale into the vertices. Returns false when there is nothing usable.
bool BuildTriangleMeshShape(const std::vector<Math::Vec3>& pos, const std::vector<u32>& idx,
                            const Math::Vec3& scale, CRXSH::Collision::ColliderDesc& out) {
    if (pos.size() < 3 || idx.size() < 3 || (idx.size() % 3) != 0) return false;
    auto data = std::make_shared<CRXSH::Collision::TriangleMeshData>();
    data->vertices.reserve(pos.size());
    for (const Math::Vec3& p : pos)
        data->vertices.push_back(CRXSH::Math::Vec3{p.x * scale.x, p.y * scale.y, p.z * scale.z});
    data->indices = idx;
    data->build();
    if (!data->valid() || data->triangleCount() == 0 || data->nodes.empty()) return false;
    out.shape = CRXSH::Collision::TriangleMeshShape{std::move(data)};
    return true;
}

// Builds a single convex hull from a triangle-soup vertex set (scale baked in).
bool BuildHullFromPositions(const std::vector<Math::Vec3>& pos, const Math::Vec3& scale,
                            CRXSH::Collision::ColliderDesc& out) {
    CRXSH::Collision::ConvexShape hull;
    BuildMeshHullPoints(pos, scale, hull.points);
    if (hull.points.size() < 4) return false;
    out.shape = std::move(hull);
    return true;
}

// Builds the collider for an entity, baking entity scale into the shape. Returns
// false if the entity carries no (supported) collider component. `motion` and
// `resolveMesh` support mesh colliders: triangle-mesh mode is static-only, and
// imported static meshes are loaded through the host-supplied resolver.
bool BuildCollider(const entt::registry& reg, entt::entity e, const Math::Vec3& scale, BodyMotionType motion,
                   const PhysicsSceneSystem::MeshGeometryResolver& resolveMesh,
                   CRXSH::Collision::ColliderDesc& out) {
    const f32 maxScale = std::max({std::fabs(scale.x), std::fabs(scale.y), std::fabs(scale.z)});
    const f32 maxXZ = std::max(std::fabs(scale.x), std::fabs(scale.z));

    bool built = false;
    if (const auto* box = reg.try_get<BoxColliderComponent>(e)) {
        CRXSH::Collision::BoxShape shape;
        shape.halfExtents = CRXSH::Math::Vec3{box->halfExtents.x * std::fabs(scale.x),
                                              box->halfExtents.y * std::fabs(scale.y),
                                              box->halfExtents.z * std::fabs(scale.z)};
        out.shape = shape;
        out.friction = box->friction;
        out.restitution = box->restitution;
        built = true;
    } else if (const auto* sphere = reg.try_get<SphereColliderComponent>(e)) {
        out.shape = CRXSH::Collision::SphereShape{sphere->radius * maxScale};
        out.friction = sphere->friction;
        out.restitution = sphere->restitution;
        built = true;
    } else if (const auto* cap = reg.try_get<CapsuleColliderComponent>(e)) {
        out.shape = CRXSH::Collision::CapsuleShape{cap->radius * maxXZ,
                                                   cap->halfHeight * std::fabs(scale.y)};
        out.friction = cap->friction;
        out.restitution = cap->restitution;
        built = true;
    } else if (const auto* mesh = reg.try_get<MeshColliderComponent>(e)) {
        const auto* pm = reg.try_get<ProMeshComponent>(e);

        // Resolve the geometry source: explicit mesh asset, else this entity's
        // ProMesh, else its static mesh renderer. Primitives are not auto-collided.
        std::vector<Math::Vec3> pos;
        std::vector<u32> idx;
        bool fromProMesh = false;
        if (!mesh->mesh.empty() && resolveMesh) {
            resolveMesh(mesh->mesh, pos, idx);
        } else if (pm) {
            TriangulateProMesh(*pm, pos, idx);
            fromProMesh = true;
        } else if (const auto* mr = reg.try_get<MeshRendererComponent>(e)) {
            if (!mr->mesh.empty() && resolveMesh) resolveMesh(mr->mesh, pos, idx);
        }

        // Triangle-mesh mode is concave and static-only; a dynamic/kinematic
        // body (or geometry with no faces) falls back to the convex hull.
        const bool wantTriangleMesh =
            mesh->kind == MeshColliderKind::TriangleMesh && motion == BodyMotionType::Static;

        bool ok = false;
        if (wantTriangleMesh && BuildTriangleMeshShape(pos, idx, scale, out)) {
            ok = true;
        } else if (fromProMesh) {
            // ProMesh convex path keeps its connected-component decomposition.
            ok = BuildMeshColliderShape(*pm, scale, out);
        } else if (!pos.empty()) {
            ok = BuildHullFromPositions(pos, scale, out);
        }
        if (ok) {
            out.friction = mesh->friction;
            out.restitution = mesh->restitution;
            built = true;
        }
    } else if (const auto* terrain = reg.try_get<TerrainColliderComponent>(e)) {
        const auto* land = reg.try_get<LandscapeComponent>(e);
        if (terrain->enabled && land) {
            if (auto data = BuildTerrainHeightfield(*land, scale)) {
                out.shape = CRXSH::Collision::HeightfieldShape{std::move(data)};
                out.friction = terrain->friction;
                out.restitution = terrain->restitution;
                built = true;
            }
        }
    }
    if (built) ApplyFilter(reg, e, out);
    return built;
}

bool HasAnyCollider(const entt::registry& reg, entt::entity e) {
    if (const auto* terrain = reg.try_get<TerrainColliderComponent>(e))
        if (terrain->enabled && reg.all_of<LandscapeComponent>(e)) return true;
    return reg.all_of<BoxColliderComponent>(e) || reg.all_of<SphereColliderComponent>(e) ||
           reg.all_of<CapsuleColliderComponent>(e) || reg.all_of<MeshColliderComponent>(e);
}

}  // namespace

// Per-session listener: translates kernel collision events (body handles) into
// engine events (entities) and queues them for DrainContactEvents.
class CrxshEventCollector : public CRXSH::Collision::ICollisionEventListener {
public:
    void onCollisionEvent(const CRXSH::Collision::CollisionEvent& ev) override {
        PhysicsContactEvent out;
        out.type = ToEngineEvent(ev.type);
        out.a = EntityFor(ev.bodyA);
        out.b = EntityFor(ev.bodyB);
        if (ev.manifold.pointCount > 0) {
            out.point = CRXSH::EngineBridge::ToEngine(ev.manifold.points[0].position);
            out.normal = CRXSH::EngineBridge::ToEngine(ev.manifold.points[0].normal);
        }
        queue.push_back(out);
    }

    Entity EntityFor(CRXSH::BodyHandle h) const {
        auto it = reverse.find(h);
        return it == reverse.end() ? kNullEntity : it->second;
    }

    std::unordered_map<CRXSH::BodyHandle, Entity> reverse;
    std::vector<PhysicsContactEvent> queue;
};

struct PhysicsSceneSystem::Session {
    std::unique_ptr<CRXSH::PhysicsWorld> world;
    std::unique_ptr<CrxshEventCollector> events;
    struct BodyRef {
        CRXSH::BodyHandle handle{};
        BodyMotionType motion = BodyMotionType::Static;
    };
    std::unordered_map<std::uint32_t, BodyRef> bodies;  // entity value -> body
    std::unordered_map<std::uint32_t, std::unique_ptr<CRXSH::Gameplay::KinematicCharacterController>>
        characters;  // entity value -> controller
    std::unordered_map<std::uint32_t, std::unique_ptr<CRXSH::Vehicles::RaycastVehicle>>
        vehicles;  // entity value -> vehicle (chassis is the entity's rigid body)
    std::unordered_map<std::uint32_t, CRXSH::ClothHandle> cloths;  // entity value -> cloth
    std::unordered_map<std::uint32_t, CRXSH::SoftBodyHandle> softBodies;  // entity value -> soft body
};

namespace {
// Scene -> the physics system simulating it (main-thread only).
std::unordered_map<Scene*, PhysicsSceneSystem*>& ActiveMap() {
    static std::unordered_map<Scene*, PhysicsSceneSystem*> map;
    return map;
}
}  // namespace

PhysicsSceneSystem* ActivePhysicsSystem(Scene& scene) {
    auto& map = ActiveMap();
    auto it = map.find(&scene);
    return it == map.end() ? nullptr : it->second;
}

PhysicsSceneSystem::PhysicsSceneSystem(Math::Vec3 gravity) : m_gravity(gravity) {}

PhysicsSceneSystem::~PhysicsSceneSystem() {
    auto& map = ActiveMap();
    for (auto it = map.begin(); it != map.end();) {
        it = (it->second == this) ? map.erase(it) : std::next(it);
    }
}

PhysicsSceneSystem::Session* PhysicsSceneSystem::FindSession(Scene& scene) {
    auto it = m_sessions.find(&scene);
    return it == m_sessions.end() ? nullptr : it->second.get();
}
const PhysicsSceneSystem::Session* PhysicsSceneSystem::FindSession(Scene& scene) const {
    auto it = m_sessions.find(&scene);
    return it == m_sessions.end() ? nullptr : it->second.get();
}

void PhysicsSceneSystem::OnPlayBegin(Scene& scene) {
    auto session = std::make_unique<Session>();

    CRXSH::PhysicsWorldDesc desc;
    desc.gravity = CRXSH::EngineBridge::ToKernel(m_gravity);
    session->world = std::make_unique<CRXSH::PhysicsWorld>(desc);
    session->events = std::make_unique<CrxshEventCollector>();

    entt::registry& reg = scene.Registry();
    auto view = reg.view<TransformComponent>();
    for (entt::entity e : view) {
        const bool hasBody = reg.all_of<RigidBodyComponent>(e);
        const bool hasCollider = HasAnyCollider(reg, e);
        if (!hasBody && !hasCollider) continue;

        const TransformComponent& tc = view.get<TransformComponent>(e);

        CRXSH::RigidBodyDesc bodyDesc;
        bodyDesc.transform = CRXSH::EngineBridge::ToKernelTransform(tc.position, tc.rotationEuler);

        BodyMotionType motion = BodyMotionType::Static;
        if (const auto* rb = reg.try_get<RigidBodyComponent>(e)) {
            motion = rb->motionType;
            bodyDesc.mass = (rb->motionType == BodyMotionType::Dynamic && rb->mass <= 0.0f)
                                ? 1.0f
                                : rb->mass;
            bodyDesc.linearDamping = rb->linearDamping;
            bodyDesc.angularDamping = rb->angularDamping;
            bodyDesc.gravityEnabled = rb->gravityEnabled;
        }
        bodyDesc.motionType = ToKernelMotion(motion);

        auto created = session->world->createBody(bodyDesc);
        if (!created.isSuccess()) continue;
        const CRXSH::BodyHandle handle = created.value();

        CRXSH::Collision::ColliderDesc collider;
        if (BuildCollider(reg, e, tc.scale, motion, m_meshResolver, collider)) {
            session->world->setBodyCollider(handle, collider);
        }

        session->bodies.emplace(static_cast<std::uint32_t>(e), Session::BodyRef{handle, motion});
        session->events->reverse.emplace(handle, e);
    }

    // Second pass: joints (all bodies exist now). Connected bodies are resolved
    // by entity name; empty name anchors to the world via a static anchor body.
    {
        std::unordered_map<std::string, entt::entity> byName;
        for (auto [ne, nc] : reg.view<NameComponent>().each()) byName.emplace(nc.name, ne);

        auto refOf = [&](entt::entity ent) -> const Session::BodyRef* {
            auto it = session->bodies.find(static_cast<std::uint32_t>(ent));
            return it == session->bodies.end() ? nullptr : &it->second;
        };

        auto jview = reg.view<JointComponent>();
        for (entt::entity e : jview) {
            const Session::BodyRef* a = refOf(e);
            if (!a) continue;  // the jointed entity must itself be a body
            const JointComponent& jc = jview.get<JointComponent>(e);

            CRXSH::BodyHandle bodyB{};
            if (jc.connectedEntity.empty()) {
                CRXSH::RigidBodyDesc anchor;
                anchor.motionType = CRXSH::MotionType::Static;
                anchor.transform = CRXSH::Math::Transform{
                    CRXSH::EngineBridge::ToKernel(jc.connectedAnchor), CRXSH::Math::Quat::identity()};
                auto res = session->world->createBody(anchor);
                if (!res.isSuccess()) continue;
                bodyB = res.value();
            } else {
                auto nit = byName.find(jc.connectedEntity);
                if (nit == byName.end()) continue;
                const Session::BodyRef* b = refOf(nit->second);
                if (!b) continue;
                bodyB = b->handle;
            }

            const CRXSH::Math::Vec3 anchorA = CRXSH::EngineBridge::ToKernel(jc.localAnchor);
            const CRXSH::Math::Vec3 anchorB = jc.connectedEntity.empty()
                                                  ? CRXSH::Math::Vec3::zero()
                                                  : CRXSH::EngineBridge::ToKernel(jc.connectedAnchor);
            const CRXSH::Math::Vec3 axis = CRXSH::EngineBridge::ToKernel(jc.axis);

            switch (jc.kind) {
                case JointKind::Distance: {
                    CRXSH::Dynamics::DistanceJointDesc d;
                    d.bodyA = a->handle;        d.bodyB = bodyB;
                    d.localAnchorA = anchorA;   d.localAnchorB = anchorB;
                    d.targetDistance = jc.distance;
                    d.stiffness = jc.stiffness; d.damping = jc.damping;
                    session->world->createDistanceJoint(d);
                    break;
                }
                case JointKind::BallSocket: {
                    CRXSH::Dynamics::BallSocketJointDesc d;
                    d.bodyA = a->handle;        d.bodyB = bodyB;
                    d.localAnchorA = anchorA;   d.localAnchorB = anchorB;
                    session->world->createBallSocketJoint(d);
                    break;
                }
                case JointKind::Hinge: {
                    CRXSH::Dynamics::HingeJointDesc d;
                    d.bodyA = a->handle;        d.bodyB = bodyB;
                    d.localAnchorA = anchorA;   d.localAnchorB = anchorB;
                    d.localAxisA = axis;        d.localAxisB = axis;
                    d.enableLimit = jc.enableLimit;
                    d.minAngle = Math::Radians(jc.lowerLimit);
                    d.maxAngle = Math::Radians(jc.upperLimit);
                    d.enableMotor = jc.enableMotor;
                    d.motorTargetVelocity = Math::Radians(jc.motorTargetVelocity);
                    d.maxMotorTorque = jc.maxMotorForce;
                    session->world->createHingeJoint(d);
                    break;
                }
                case JointKind::Slider: {
                    CRXSH::Dynamics::SliderJointDesc d;
                    d.bodyA = a->handle;        d.bodyB = bodyB;
                    d.localAnchorA = anchorA;   d.localAnchorB = anchorB;
                    d.localAxisA = axis;
                    d.enableLimit = jc.enableLimit;
                    d.minDistance = jc.lowerLimit;
                    d.maxDistance = jc.upperLimit;
                    d.enableMotor = jc.enableMotor;
                    d.motorTargetVelocity = jc.motorTargetVelocity;
                    d.maxMotorForce = jc.maxMotorForce;
                    session->world->createSliderJoint(d);
                    break;
                }
            }
        }
    }

    // Character controllers (kinematic capsules, separate from rigid bodies).
    for (auto [e, cc, tc] : reg.view<PhysicsCharacterControllerComponent, TransformComponent>().each()) {
        CRXSH::Gameplay::CharacterControllerDesc d;
        d.position = CRXSH::EngineBridge::ToKernel(tc.position);
        d.height = cc.height;
        d.radius = cc.radius;
        d.stepOffset = cc.stepOffset;
        d.slopeLimitDegrees = cc.slopeLimitDeg;
        d.walkSpeed = cc.walkSpeed;
        d.jumpSpeed = cc.jumpSpeed;
        d.airControl = cc.airControl;
        d.skinWidth = cc.skinWidth;
        session->characters.emplace(
            static_cast<std::uint32_t>(e),
            std::make_unique<CRXSH::Gameplay::KinematicCharacterController>(d));
    }

    // The engine CharacterController also runs as a kinematic capsule when it opts
    // into physics (so it gains collision + gravity). The dedicated physics
    // controller takes precedence if both are present.
    for (auto [e, cc, tc] : reg.view<CharacterControllerComponent, TransformComponent>().each()) {
        if (!cc.usePhysics) continue;
        if (reg.all_of<PhysicsCharacterControllerComponent>(e)) continue;
        CRXSH::Gameplay::CharacterControllerDesc d;
        d.position = CRXSH::EngineBridge::ToKernel(tc.position + cc.capsuleOffset);
        d.height = cc.capsuleHeight;
        d.radius = cc.capsuleRadius;
        d.stepOffset = cc.stepOffset;
        d.slopeLimitDegrees = cc.slopeLimitDeg;
        d.walkSpeed = cc.moveSpeed;
        d.jumpSpeed = cc.jumpSpeed;
        d.airControl = cc.airControl;
        session->characters.emplace(
            static_cast<std::uint32_t>(e),
            std::make_unique<CRXSH::Gameplay::KinematicCharacterController>(d));
        cc.physicsGoverned = true;  // the simple mover now defers position to us
    }

    // Vehicles (chassis = the entity's own dynamic rigid body; built last so the
    // chassis body already exists).
    for (auto [e, vc] : reg.view<VehicleComponent>().each()) {
        const Session::BodyRef* chassis = [&]() -> const Session::BodyRef* {
            auto it = session->bodies.find(static_cast<std::uint32_t>(e));
            return it == session->bodies.end() ? nullptr : &it->second;
        }();
        if (!chassis) continue;  // a vehicle needs a chassis rigid body

        CRXSH::Vehicles::VehicleDesc vd;
        vd.chassisBody = chassis->handle;
        vd.maxDriveTorque = vc.maxDriveTorque;
        vd.maxBrakeTorque = vc.maxBrakeTorque;
        vd.maxSteerAngle = Math::Radians(vc.maxSteerAngleDeg);

        const f32 hx = vc.trackWidth * 0.5f;
        const f32 hz = vc.wheelBase * 0.5f;
        auto addWheel = [&](f32 x, f32 z, bool steering) {
            CRXSH::Vehicles::WheelConfig w;
            w.localMountPosition = CRXSH::Math::Vec3{x, -vc.wheelMountHeight, z};
            w.suspensionRestLength = vc.suspensionRestLength;
            w.suspensionStiffness = vc.suspensionStiffness;
            w.suspensionDamping = vc.suspensionDamping;
            w.wheelRadius = vc.wheelRadius;
            w.frictionSlip = vc.frictionSlip;
            w.sideFrictionStiffness = vc.sideFrictionStiffness;
            w.isSteering = steering;
            w.isDriven = true;  // all-wheel drive
            vd.wheels.push_back(w);
        };
        addWheel(-hx, hz, true);    // front-left (steers)
        addWheel(hx, hz, true);     // front-right (steers)
        addWheel(-hx, -hz, false);  // rear-left
        addWheel(hx, -hz, false);   // rear-right

        session->vehicles.emplace(static_cast<std::uint32_t>(e),
                                  std::make_unique<CRXSH::Vehicles::RaycastVehicle>(vd));
    }

    // Cloth sheets (XPBD; stepped inside world->step, surface read back on demand).
    for (auto [e, cloth, tc] : reg.view<ClothComponent, TransformComponent>().each()) {
        CRXSH::Particles::ClothDesc d;
        d.resolutionX = cloth.resolutionX;
        d.resolutionZ = cloth.resolutionZ;
        d.width = cloth.width;
        d.height = cloth.height;
        d.origin = CRXSH::EngineBridge::ToKernel(tc.position);
        d.orientation = cloth.orientation == 1 ? CRXSH::Particles::ClothOrientation::VerticalXY
                                               : CRXSH::Particles::ClothOrientation::HorizontalXZ;
        d.totalMass = cloth.totalMass;
        d.bendingCompliance = cloth.bendingCompliance;
        d.damping = cloth.damping;
        d.airDrag = cloth.airDrag;
        d.solverIterations = cloth.solverIterations;
        d.pinTopEdge = cloth.pinTopEdge;
        d.pinCornersOnly = cloth.pinCornersOnly;
        d.groundCollision = cloth.groundCollision;
        d.groundY = cloth.groundY;
        d.collideWithRigidBodies = cloth.collideWithRigidBodies;
        d.preset = CRXSH::Particles::ClothMaterialPreset::Custom;  // honour explicit fields
        auto res = session->world->createCloth(d);
        if (res.isSuccess()) session->cloths.emplace(static_cast<std::uint32_t>(e), res.value());
    }

    // Soft bodies (XPBD tetrahedral volumes; stepped inside world->step).
    for (auto [e, sb, tc] : reg.view<SoftBodyComponent, TransformComponent>().each()) {
        CRXSH::SoftBody::SoftBodyDesc d;
        d.center = CRXSH::EngineBridge::ToKernel(tc.position);
        d.halfExtents = CRXSH::EngineBridge::ToKernel(sb.halfExtents);
        d.resolutionX = sb.resolutionX;
        d.resolutionY = sb.resolutionY;
        d.resolutionZ = sb.resolutionZ;
        d.totalMass = sb.totalMass;
        d.stiffness = sb.stiffness;
        d.edgeCompliance = sb.edgeCompliance;
        d.volumePreservation = sb.volumePreservation;
        d.volumeCompliance = sb.volumeCompliance;
        d.damping = sb.damping;
        d.solverIterations = sb.solverIterations;
        d.groundCollision = sb.groundCollision;
        d.groundY = sb.groundY;
        d.collideWithRigidBodies = sb.collideWithRigidBodies;
        d.preset = CRXSH::SoftBody::SoftBodyMaterialPreset::Custom;  // honour explicit fields
        auto res = session->world->createSoftBody(d);
        if (res.isSuccess()) session->softBodies.emplace(static_cast<std::uint32_t>(e), res.value());
    }

    session->world->setCollisionEventListener(session->events.get());
    m_sessions[&scene] = std::move(session);
    ActiveMap()[&scene] = this;
}

void PhysicsSceneSystem::FixedUpdate(Scene& scene, f64 dt) {
    Session* session = FindSession(scene);
    if (!session || !session->world) return;

    entt::registry& reg = scene.Registry();

    for (auto& [raw, ref] : session->bodies) {
        if (ref.motion != BodyMotionType::Kinematic) continue;
        const entt::entity e{raw};
        if (!reg.valid(e)) continue;
        if (const auto* tc = reg.try_get<TransformComponent>(e)) {
            session->world->setBodyTransform(
                ref.handle, CRXSH::EngineBridge::ToKernelTransform(tc->position, tc->rotationEuler));
        }
    }

    // Vehicles apply suspension/drive/steer forces to their chassis before the step.
    for (auto& [raw, vehicle] : session->vehicles) {
        const entt::entity e{raw};
        if (!reg.valid(e)) continue;
        if (const auto* vc = reg.try_get<VehicleComponent>(e)) {
            vehicle->setThrottle(static_cast<CRXSH::Real>(vc->throttle));
            vehicle->setSteer(static_cast<CRXSH::Real>(vc->steer));
            vehicle->setBrake(static_cast<CRXSH::Real>(vc->brake));
        }
        vehicle->update(static_cast<CRXSH::Real>(dt), *session->world);
    }

    session->world->step(static_cast<CRXSH::Real>(dt));

    for (auto& [raw, ref] : session->bodies) {
        if (ref.motion != BodyMotionType::Dynamic) continue;
        const entt::entity e{raw};
        if (!reg.valid(e)) continue;
        auto* tc = reg.try_get<TransformComponent>(e);
        if (!tc) continue;
        auto xf = session->world->getBodyTransform(ref.handle);
        if (!xf.isSuccess()) continue;
        tc->position = CRXSH::EngineBridge::ToEngine(xf.value().position);
        tc->rotationEuler =
            CRXSH::EngineBridge::QuatToEulerDegYXZ(CRXSH::EngineBridge::ToEngineQuat(xf.value().rotation));
    }

    // Character controllers: consume this frame's input, move against the world,
    // write the resulting position back to the Transform.
    for (auto& [raw, controller] : session->characters) {
        const entt::entity e{raw};
        if (!reg.valid(e)) continue;
        auto* tc = reg.try_get<TransformComponent>(e);
        if (!tc) continue;
        if (auto* pc = reg.try_get<PhysicsCharacterControllerComponent>(e)) {
            controller->update(static_cast<CRXSH::Real>(dt),
                               CRXSH::EngineBridge::ToKernel(pc->moveInput), pc->jumpRequested,
                               *session->world);
            pc->jumpRequested = false;  // edge-triggered
        } else if (auto* cc = reg.try_get<CharacterControllerComponent>(e)) {
            controller->update(static_cast<CRXSH::Real>(dt),
                               CRXSH::EngineBridge::ToKernel(cc->desiredMove), cc->jumpRequested,
                               *session->world);
            cc->jumpRequested = false;  // edge-triggered
            cc->grounded = controller->isGrounded();
            // The capsule tracks the body centre; the transform (feet/art origin)
            // is that minus the authored offset.
            tc->position = CRXSH::EngineBridge::ToEngine(controller->getPosition()) - cc->capsuleOffset;
            continue;
        } else {
            continue;
        }
        tc->position = CRXSH::EngineBridge::ToEngine(controller->getPosition());
    }
}

void PhysicsSceneSystem::OnPlayEnd(Scene& scene) {
    m_sessions.erase(&scene);
    auto& map = ActiveMap();
    if (auto it = map.find(&scene); it != map.end() && it->second == this) map.erase(it);
}

usize PhysicsSceneSystem::ActiveBodyCount(Scene& scene) const {
    const Session* session = FindSession(scene);
    return session ? session->bodies.size() : 0;
}

usize PhysicsSceneSystem::ActiveCharacterCount(Scene& scene) const {
    const Session* session = FindSession(scene);
    return session ? session->characters.size() : 0;
}

bool PhysicsSceneSystem::IsCharacterGrounded(Scene& scene, Entity entity) const {
    const Session* session = FindSession(scene);
    if (!session) return false;
    auto it = session->characters.find(static_cast<std::uint32_t>(entity));
    return it != session->characters.end() && it->second && it->second->isGrounded();
}

usize PhysicsSceneSystem::ActiveVehicleCount(Scene& scene) const {
    const Session* session = FindSession(scene);
    return session ? session->vehicles.size() : 0;
}

bool PhysicsSceneSystem::GetVehicleForwardSpeed(Scene& scene, Entity entity, f32& out) const {
    const Session* session = FindSession(scene);
    if (!session || !session->world) return false;
    auto it = session->vehicles.find(static_cast<std::uint32_t>(entity));
    if (it == session->vehicles.end() || !it->second) return false;
    out = static_cast<f32>(it->second->getForwardSpeed(*session->world));
    return true;
}

usize PhysicsSceneSystem::ActiveClothCount(Scene& scene) const {
    const Session* session = FindSession(scene);
    return session ? session->cloths.size() : 0;
}

bool PhysicsSceneSystem::GetClothRenderMesh(Scene& scene, Entity entity, MeshData& out) const {
    const Session* session = FindSession(scene);
    if (!session || !session->world) return false;
    auto it = session->cloths.find(static_cast<std::uint32_t>(entity));
    if (it == session->cloths.end()) return false;

    std::vector<CRXSH::Math::Vec3> positions, normals;
    std::vector<std::uint32_t> indices;
    if (session->world->getClothRenderMesh(it->second, positions, normals, indices) !=
        CRXSH::ResultStatus::Success) {
        return false;
    }

    out.vertices.clear();
    out.vertices.reserve(positions.size());
    for (usize i = 0; i < positions.size(); ++i) {
        MeshVertex v;
        v.position = CRXSH::EngineBridge::ToEngine(positions[i]);
        v.normal = i < normals.size() ? CRXSH::EngineBridge::ToEngine(normals[i])
                                      : Math::Vec3{0.0f, 1.0f, 0.0f};
        out.vertices.push_back(v);
    }
    out.indices = indices;
    out.sections.clear();
    out.sections.push_back({0, static_cast<u32>(indices.size()), {}});
    return true;
}

usize PhysicsSceneSystem::ActiveSoftBodyCount(Scene& scene) const {
    const Session* session = FindSession(scene);
    return session ? session->softBodies.size() : 0;
}

bool PhysicsSceneSystem::GetSoftBodyRenderMesh(Scene& scene, Entity entity, MeshData& out) const {
    const Session* session = FindSession(scene);
    if (!session || !session->world) return false;
    auto it = session->softBodies.find(static_cast<std::uint32_t>(entity));
    if (it == session->softBodies.end()) return false;

    std::vector<CRXSH::Math::Vec3> positions, normals;
    std::vector<std::uint32_t> indices;
    if (session->world->getSoftBodyRenderMesh(it->second, positions, normals, indices) !=
        CRXSH::ResultStatus::Success) {
        return false;
    }

    out.vertices.clear();
    out.vertices.reserve(positions.size());
    for (usize i = 0; i < positions.size(); ++i) {
        MeshVertex v;
        v.position = CRXSH::EngineBridge::ToEngine(positions[i]);
        v.normal = i < normals.size() ? CRXSH::EngineBridge::ToEngine(normals[i])
                                      : Math::Vec3{0.0f, 1.0f, 0.0f};
        out.vertices.push_back(v);
    }
    out.indices = indices;
    out.sections.clear();
    out.sections.push_back({0, static_cast<u32>(indices.size()), {}});
    return true;
}

std::vector<PhysicsContactEvent> PhysicsSceneSystem::DrainContactEvents(Scene& scene) {
    Session* session = FindSession(scene);
    if (!session || !session->events) return {};
    std::vector<PhysicsContactEvent> out = std::move(session->events->queue);
    session->events->queue.clear();
    return out;
}

bool PhysicsSceneSystem::Raycast(Scene& scene, const Math::Vec3& origin, const Math::Vec3& direction,
                                 f32 maxDistance, PhysicsRayHit& out, u32 layerMask) const {
    out = PhysicsRayHit{};
    const Session* session = FindSession(scene);
    if (!session || !session->world) return false;

    CRXSH::Queries::Ray ray;
    ray.origin = CRXSH::EngineBridge::ToKernel(origin);
    ray.direction = CRXSH::EngineBridge::ToKernel(direction).normalized();
    ray.maxDistance = maxDistance;

    CRXSH::Queries::RaycastHit hit;
    if (!session->world->raycast(ray, hit, layerMask) || !hit.hasHit) return false;

    out.hit = true;
    out.point = CRXSH::EngineBridge::ToEngine(hit.position);
    out.normal = CRXSH::EngineBridge::ToEngine(hit.normal);
    out.distance = hit.distance;
    out.entity = session->events ? session->events->EntityFor(hit.bodyHandle) : kNullEntity;
    return true;
}

bool PhysicsSceneSystem::ApplyImpulse(Scene& scene, Entity entity, const Math::Vec3& impulse) {
    Session* session = FindSession(scene);
    if (!session || !session->world) return false;
    auto it = session->bodies.find(static_cast<std::uint32_t>(entity));
    if (it == session->bodies.end()) return false;
    return session->world->applyCentralImpulse(it->second.handle, CRXSH::EngineBridge::ToKernel(impulse)) ==
           CRXSH::ResultStatus::Success;
}

bool PhysicsSceneSystem::ApplyForce(Scene& scene, Entity entity, const Math::Vec3& force) {
    Session* session = FindSession(scene);
    if (!session || !session->world) return false;
    auto it = session->bodies.find(static_cast<std::uint32_t>(entity));
    if (it == session->bodies.end()) return false;
    return session->world->applyCentralForce(it->second.handle, CRXSH::EngineBridge::ToKernel(force)) ==
           CRXSH::ResultStatus::Success;
}

bool PhysicsSceneSystem::ApplyForceAtPoint(Scene& scene, Entity entity, const Math::Vec3& force,
                                           const Math::Vec3& worldPoint) {
    Session* session = FindSession(scene);
    if (!session || !session->world) return false;
    auto it = session->bodies.find(static_cast<std::uint32_t>(entity));
    if (it == session->bodies.end()) return false;
    return session->world->applyForceAtWorldPoint(
               it->second.handle, CRXSH::EngineBridge::ToKernel(force),
               CRXSH::EngineBridge::ToKernel(worldPoint)) == CRXSH::ResultStatus::Success;
}

bool PhysicsSceneSystem::ApplyTorque(Scene& scene, Entity entity, const Math::Vec3& torque) {
    Session* session = FindSession(scene);
    if (!session || !session->world) return false;
    auto it = session->bodies.find(static_cast<std::uint32_t>(entity));
    if (it == session->bodies.end()) return false;
    return session->world->applyTorque(it->second.handle, CRXSH::EngineBridge::ToKernel(torque)) ==
           CRXSH::ResultStatus::Success;
}

bool PhysicsSceneSystem::SetLinearVelocity(Scene& scene, Entity entity, const Math::Vec3& velocity) {
    Session* session = FindSession(scene);
    if (!session || !session->world) return false;
    auto it = session->bodies.find(static_cast<std::uint32_t>(entity));
    if (it == session->bodies.end()) return false;
    return session->world->setBodyLinearVelocity(it->second.handle,
                                                 CRXSH::EngineBridge::ToKernel(velocity)) ==
           CRXSH::ResultStatus::Success;
}

bool PhysicsSceneSystem::GetLinearVelocity(Scene& scene, Entity entity, Math::Vec3& out) const {
    const Session* session = FindSession(scene);
    if (!session || !session->world) return false;
    auto it = session->bodies.find(static_cast<std::uint32_t>(entity));
    if (it == session->bodies.end()) return false;
    auto v = session->world->getBodyLinearVelocity(it->second.handle);
    if (!v.isSuccess()) return false;
    out = CRXSH::EngineBridge::ToEngine(v.value());
    return true;
}

bool PhysicsSceneSystem::GetAngularVelocity(Scene& scene, Entity entity, Math::Vec3& out) const {
    const Session* session = FindSession(scene);
    if (!session || !session->world) return false;
    auto it = session->bodies.find(static_cast<std::uint32_t>(entity));
    if (it == session->bodies.end()) return false;
    auto v = session->world->getBodyAngularVelocity(it->second.handle);
    if (!v.isSuccess()) return false;
    out = CRXSH::EngineBridge::ToEngine(v.value());
    return true;
}

}  // namespace Luma
