#include "Luma/Fluid/Ocean/FluidOceanService.h"

#include <algorithm>
#include <cmath>

#include "Luma/CRXSH/Engine/PhysicsComponents.h"
#include "Luma/CRXSH/Engine/PhysicsSceneSystem.h"
#include "Luma/Fluid/Components/FluidComponents.h"
#include "Luma/Scene/Components.h"
#include "Luma/Math/MathUtils.h"

namespace Luma::Fluid {
namespace {
constexpr f32 kGravity = 9.81f;
constexpr f32 kPi = 3.14159265358979f;
}  // namespace

void FluidOceanService::Tick(Scene& scene, f32 seconds, bool simulateBodies) {
    auto& reg = scene.Registry();
    const FluidOceanComponent* ocean = nullptr;
    for (Entity e : reg.view<const FluidOceanComponent, const TransformComponent>()) {
        const auto& oc = reg.get<const FluidOceanComponent>(e);
        if (!oc.enabled) continue;
        ocean = &oc;
        m_waterLevel = reg.get<const TransformComponent>(e).position.y;
        break;
    }
    m_active = ocean != nullptr;
    m_shallow.Sync(scene, seconds);
    if (!ocean && m_shallow.Empty()) {
        ClearContacts();
        return;
    }

    if (ocean) {
        const OceanSpectrumSettings settings = SpectrumSettingsFrom(*ocean);
        const u64 key = OceanSpectrumKey(settings);
        if (key != m_spectrumKey) {
            GenerateOceanSpectrum(settings, m_spectrum);
            m_surface.SetSpectrum(m_spectrum, settings.depth);
            m_spectrumKey = key;
        }
        m_depth = settings.depth;
        m_choppiness = std::clamp(ocean->choppiness, 0.0f, 2.5f);
        m_time = std::fmod(m_time + std::max(seconds, 0.0f) * std::max(ocean->timeScale, 0.0f), 100000.0f);
    }

    if (!simulateBodies) {
        ClearContacts();
        return;
    }
    bool anyBody = false;
    for (Entity e : reg.view<const FluidBuoyancyComponent>()) {
        (void)e;
        anyBody = true;
        break;
    }
    for (Entity e : reg.view<const FluidWaterInteractionComponent>()) {
        (void)e;
        anyBody = true;
        break;
    }
    if (!anyBody) {
        ClearContacts();
        return;
    }
    if (m_active) m_surface.Evaluate(m_time, m_choppiness);
    ++m_stamp;
    m_wakeSources.clear();
    const f32 dt = std::max(seconds, 0.0f);
    for (OceanImpact& impact : m_impacts) impact.age += dt;
    std::erase_if(m_impacts, [](const OceanImpact& i) { return i.age > kImpactLifetime; });
    ApplyBuoyancy(scene, seconds);
    ApplyInteractions(scene, seconds);
    std::erase_if(m_contacts, [this](const auto& kv) { return kv.second.stamp != m_stamp; });
}

void FluidOceanService::ClearContacts() {
    m_wakeSources.clear();
    m_impacts.clear();
    m_contacts.clear();
}

void FluidOceanService::AddContact(Entity e, const Math::Vec3& centre, f32 radius, f32 immersion,
                                   const Math::Vec3* velocity,
                                   const FluidWaterInteractionComponent* tuning, f32 seconds) {
    auto [it, fresh] = m_contacts.try_emplace(e);
    ContactState& state = it->second;
    const bool seenBefore = !fresh && state.stamp + 1 == m_stamp;
    Math::Vec3 v{0.0f, 0.0f, 0.0f};
    if (velocity) v = *velocity;
    else if (seenBefore && seconds > 1e-5f) v = (centre - state.position) * (1.0f / seconds);
    const bool wasInWater = seenBefore && state.immersion > 0.0f;
    state.position = centre;
    state.immersion = immersion;
    state.stamp = m_stamp;
    if (immersion <= 0.0f) return;

    const f32 ripple = tuning ? std::max(tuning->rippleStrength, 0.0f) : 1.0f;
    const f32 wake = tuning ? std::max(tuning->wakeStrength, 0.0f) : 1.0f;
    const f32 foam = tuning ? std::max(tuning->foamStrength, 0.0f) : 1.0f;
    const f32 splash = tuning ? std::max(tuning->splashStrength, 0.0f) : 1.0f;
    // Entry: an object that was above the water a step ago hits it moving
    // down. Strength ~ entry speed (a 1 m drop ~ 4.4 m/s ~ 1).
    constexpr f32 kMinEntrySpeed = 0.8f;
    if (seenBefore && !wasInWater && v.y < -kMinEntrySpeed && splash > 0.0f) {
        const f32 strength = std::clamp((-v.y - 0.5f) / 3.9f, 0.1f, 2.0f) * splash;
        if (m_impacts.size() >= kMaxImpacts) m_impacts.erase(m_impacts.begin());
        f32 waterY = m_waterLevel;
        Math::Vec3 flow{};
        SampleWater(centre.x, centre.z, waterY, flow);
        m_impacts.push_back({{centre.x, waterY, centre.z}, radius, strength, 0.0f});
    }
    // Only an object cutting the surface disturbs it (fully under: nothing).
    if (immersion < 1.0f) m_wakeSources.push_back({centre, radius, v, immersion, ripple, wake, foam});
}

void FluidOceanService::ApplyInteractions(Scene& scene, f32 seconds) {
    auto& reg = scene.Registry();
    for (Entity e : reg.view<FluidWaterInteractionComponent, const TransformComponent>()) {
        auto& interaction = reg.get<FluidWaterInteractionComponent>(e);
        if (!interaction.enabled) {
            interaction.inWater = false;
            continue;
        }
        auto found = m_contacts.find(e);
        if (found != m_contacts.end() && found->second.stamp == m_stamp) {
            interaction.inWater = found->second.immersion > 0.0f;  // floated by buoyancy this step
            continue;
        }
        const auto& tf = reg.get<const TransformComponent>(e);
        const Math::Mat4 m = tf.Matrix();
        // World half extents of the object (from its collider's box).
        f32 halfY = 0.5f, radius = 0.5f;
        auto boxExtents = [&](const Math::Vec3& h) {
            halfY = std::abs(m.m[1]) * h.x + std::abs(m.m[5]) * h.y + std::abs(m.m[9]) * h.z;
            const f32 rx = std::abs(m.m[0]) * h.x + std::abs(m.m[4]) * h.y + std::abs(m.m[8]) * h.z;
            const f32 rz = std::abs(m.m[2]) * h.x + std::abs(m.m[6]) * h.y + std::abs(m.m[10]) * h.z;
            radius = std::max(rx, rz);
        };
        const Math::Vec3 scale{std::abs(tf.scale.x), std::abs(tf.scale.y), std::abs(tf.scale.z)};
        if (const auto* box = reg.try_get<const BoxColliderComponent>(e)) {
            boxExtents(box->halfExtents);
        } else if (const auto* sphere = reg.try_get<const SphereColliderComponent>(e)) {
            radius = halfY = sphere->radius * std::max({scale.x, scale.y, scale.z});
        } else if (const auto* capsule = reg.try_get<const CapsuleColliderComponent>(e)) {
            radius = capsule->radius * std::max(scale.x, scale.z);
            halfY = (capsule->halfHeight + capsule->radius) * scale.y;
        }
        if (interaction.radius > 0.0f) radius = interaction.radius;
        radius = std::max(radius, 0.05f);
        halfY = std::max(halfY, 0.02f);

        const Math::Vec3 centre = tf.position;
        f32 waterY = 0.0f;
        Math::Vec3 flow{};
        const bool wet = SampleWater(centre.x, centre.z, waterY, flow);
        const f32 immersion = wet ? std::clamp((waterY - (centre.y - halfY)) / (2.0f * halfY), 0.0f, 1.0f) : 0.0f;
        interaction.inWater = immersion > 0.0f;

        Math::Vec3 velocity{0.0f, 0.0f, 0.0f};
        bool haveVelocity = false;
        if (const auto* body = reg.try_get<const RigidBodyComponent>(e);
            body && body->motionType == BodyMotionType::Dynamic) {
            if (PhysicsSceneSystem* physics = ActivePhysicsSystem(scene))
                haveVelocity = physics->GetLinearVelocity(scene, e, velocity);
        }
        AddContact(e, centre, radius, immersion, haveVelocity ? &velocity : nullptr, &interaction, seconds);
    }
}

bool FluidOceanService::SampleWater(f32 x, f32 z, f32& outY, Math::Vec3& outVelocity) const {
    // Shallow-water regions (rivers, lakes) take precedence over the ocean.
    if (m_shallow.Sample(x, z, outY, outVelocity)) return true;
    if (!m_active || !m_surface.Valid()) return false;
    outY = m_waterLevel + m_surface.HeightAt(x, z);
    outVelocity = m_surface.VelocityAt(x, z);
    return true;
}

bool FluidOceanService::SampleHeight(f32 x, f32 z, f32& outY) const {
    if (!m_active || !m_surface.Valid()) return false;
    outY = m_waterLevel + m_surface.HeightAt(x, z);
    return true;
}

void FluidOceanService::ApplyBuoyancy(Scene& scene, f32 seconds) {
    PhysicsSceneSystem* physics = ActivePhysicsSystem(scene);
    if (!physics || seconds <= 0.0f) return;
    auto& reg = scene.Registry();
    for (Entity e : reg.view<FluidBuoyancyComponent, const TransformComponent>()) {
        auto& buoy = reg.get<FluidBuoyancyComponent>(e);
        buoy.submergedFraction = 0.0f;
        const auto* body = reg.try_get<const RigidBodyComponent>(e);
        if (!buoy.enabled || !body || body->motionType != BodyMotionType::Dynamic) continue;
        const auto& tf = reg.get<const TransformComponent>(e);
        const Math::Vec3 scale{std::abs(tf.scale.x), std::abs(tf.scale.y), std::abs(tf.scale.z)};

        // Hull: eight octant probes of the collider's box (a sphere uses its
        // bounding cube with the sphere's volume), in collider space.
        Math::Vec3 half{0.5f, 0.5f, 0.5f};
        f32 volume = 0.0f;
        bool local = true;  // probes follow the body's rotation and scale
        if (const auto* box = reg.try_get<const BoxColliderComponent>(e)) {
            half = box->halfExtents;
            volume = 8.0f * half.x * half.y * half.z * scale.x * scale.y * scale.z;
        } else if (const auto* sphere = reg.try_get<const SphereColliderComponent>(e)) {
            half = {sphere->radius, sphere->radius, sphere->radius};
            const f32 r = sphere->radius * std::max({scale.x, scale.y, scale.z});
            volume = 4.0f / 3.0f * kPi * r * r * r;
        } else if (buoy.volumeOverride > 0.0f) {
            local = false;
            const f32 side = std::cbrt(buoy.volumeOverride);
            half = {side * 0.5f, side * 0.5f, side * 0.5f};
        } else {
            continue;  // nothing to measure the hull from
        }
        if (buoy.volumeOverride > 0.0f) volume = buoy.volumeOverride;
        if (volume <= 0.0f) continue;

        const Math::Mat4 m = tf.Matrix();
        auto toWorld = [&](const Math::Vec3& p) -> Math::Vec3 {
            if (!local) return tf.position + p;
            return {m.m[0] * p.x + m.m[4] * p.y + m.m[8] * p.z + m.m[12],
                    m.m[1] * p.x + m.m[5] * p.y + m.m[9] * p.z + m.m[13],
                    m.m[2] * p.x + m.m[6] * p.y + m.m[10] * p.z + m.m[14]};
        };
        // Vertical extent of one probe (octant height), in metres.
        const f32 probeHeight = std::max(half.y * (local ? scale.y : 1.0f), 0.02f);
        const f32 probeVolume = volume / 8.0f;
        const f32 mass = std::max(body->mass, 1e-3f);
        // Density of the water this body displaces. Auto: chosen so the body
        // rests with floatLevel of its hull submerged whatever its mass
        // (a 1 kg default body in 1025 kg/m^3 water would otherwise get
        // ~1000x its weight and bounce off the surface like a solid floor).
        const f32 density = buoy.useMass ? std::max(buoy.waterDensity, 1.0f)
                                         : mass / (volume * std::clamp(buoy.floatLevel, 0.05f, 0.95f));

        Math::Vec3 linear{0.0f, 0.0f, 0.0f}, angular{0.0f, 0.0f, 0.0f};
        physics->GetLinearVelocity(scene, e, linear);
        physics->GetAngularVelocity(scene, e, angular);

        f32 submerged = 0.0f;
        for (int i = 0; i < 8; ++i) {
            const Math::Vec3 offset{(i & 1 ? 0.5f : -0.5f) * half.x, (i & 2 ? 0.5f : -0.5f) * half.y,
                                    (i & 4 ? 0.5f : -0.5f) * half.z};
            const Math::Vec3 p = toWorld(offset);
            f32 waterY = 0.0f;
            Math::Vec3 waterVelocity{};
            if (!SampleWater(p.x, p.z, waterY, waterVelocity)) continue;
            const f32 fraction = std::clamp((waterY - (p.y - probeHeight * 0.5f)) / probeHeight, 0.0f, 1.0f);
            if (fraction <= 0.0f) continue;
            submerged += fraction;
            // Archimedes: weight of the displaced water.
            Math::Vec3 force{0.0f, density * kGravity * probeVolume * fraction * buoy.buoyancy, 0.0f};
            // Water drag against the moving water (wave orbital velocity), so
            // bodies ride the waves: linear (mass-proportional, stable at any
            // mass) + quadratic form drag (Cd ~1 over the probe's face).
            const Math::Vec3 arm = p - tf.position;
            const Math::Vec3 relative = linear + Math::Cross(angular, arm) - waterVelocity;
            const f32 speed = Math::Length(relative);
            const f32 faceArea = std::pow(probeVolume, 2.0f / 3.0f);
            f32 dragPerSpeed = buoy.linearDrag * mass * fraction / 8.0f +
                               0.5f * density * faceArea * speed * fraction;
            // Explicit drag may at most stop the probe's share of the body in
            // one step (no overshoot / sign flip).
            dragPerSpeed = std::min(dragPerSpeed, mass / 8.0f / std::max(seconds, 1e-4f));
            force = force - relative * dragPerSpeed;
            physics->ApplyForceAtPoint(scene, e, force, p);
        }
        buoy.submergedFraction = submerged / 8.0f;
        {
            // Floating bodies disturb the surface automatically; a Water
            // Interaction component on the body tunes (or disables) it.
            const auto* tuning = reg.try_get<const FluidWaterInteractionComponent>(e);
            if (!tuning || tuning->enabled) {
                // Horizontal footprint: the larger horizontal half extent.
                const f32 sx = half.x * (local ? scale.x : 1.0f), sz = half.z * (local ? scale.z : 1.0f);
                const f32 radius = tuning && tuning->radius > 0.0f ? tuning->radius : std::max(sx, sz);
                AddContact(e, tf.position, radius, buoy.submergedFraction, &linear, tuning, seconds);
            }
        }
        if (buoy.submergedFraction > 0.0f) {
            // Rotational drag with the inertia of a solid cube of this volume.
            const f32 side = std::cbrt(volume);
            const f32 inertia = mass * side * side / 6.0f;
            physics->ApplyTorque(scene, e, angular * (-buoy.angularDrag * inertia * buoy.submergedFraction));
        }
    }
}

}  // namespace Luma::Fluid
