#include "Luma/SceneRender/RuntimeSceneView.h"

#include <algorithm>
#include <cmath>
#include <span>

#include "Luma/Material/MaterialLibrary.h"
#include "Luma/Math/MathUtils.h"
#include "Luma/Scene/Components.h"
#include "Luma/Scene/Scene.h"
#include "Luma/Scene/VolumetricFog.h"

namespace Luma::SceneRender {

using namespace Math;

void BuildRuntimeSceneView(const Scene& scene, MaterialSceneBridge& bridge,
                           SceneRenderer& renderer, Material::MaterialLibrary& library,
                           const AssetRegistry* assets,
                           std::vector<SceneInstance>& instances,
                           std::vector<SceneLight>& lights, SceneView& out) {
    // Residency + instance list (no selection in a running game).
    bridge.Sync(scene, renderer, library, assets);
    instances.clear();
    bridge.BuildInstances(scene, std::span<const Entity>{}, instances);

    // Lights: the first directional light is the sun (drives sky + IBL +
    // shadows and is rendered as the sun disk, not as a punctual light); every
    // other light goes into the punctual list.
    lights.clear();
    bool hasSun = false;
    SceneLight sun;
    auto& reg = scene.Registry();
    auto lightView = reg.view<const TransformComponent, const LightComponent>();
    for (Entity e : lightView) {
        const auto& tf = lightView.get<const TransformComponent>(e);
        const auto& lc = lightView.get<const LightComponent>(e);
        const Mat4 mtx = tf.Matrix();
        SceneLight sl;
        sl.type = static_cast<u32>(lc.type);
        sl.position = tf.position;
        sl.direction = Normalize(Vec3(-mtx.m[8], -mtx.m[9], -mtx.m[10]));
        sl.tubeAxis = Normalize(Vec3(mtx.m[0], mtx.m[1], mtx.m[2]));
        sl.oneSided = lc.oneSided;
        if (lc.type == LightType::Tube) {
            const f32 hx = lc.length * 0.5f, hy = lc.rectWidth * 0.5f, hz = lc.rectHeight * 0.5f;
            sl.range = std::sqrt(hx * hx + hy * hy + hz * hz);
        } else {
            sl.range = lc.attenuationRadius;
        }
        sl.falloffExponent = lc.attenuationPower;
        sl.color = lc.color;
        sl.intensity = lc.intensity;
        sl.cosInner = std::cos(Radians(lc.innerAngleDeg));
        sl.cosOuter = std::cos(Radians(lc.outerAngleDeg));
        sl.sourceLength = lc.length;
        sl.rectWidth = lc.rectWidth;
        sl.rectHeight = lc.rectHeight;
        sl.sourceRadius = (lc.type == LightType::Tube)
                              ? 0.5f * std::min(lc.rectWidth, lc.rectHeight)
                              : lc.sourceRadius;
        sl.castShadows = lc.castShadows;
        sl.shadowBias = lc.shadowBias;
        sl.normalBias = lc.normalBias;
        sl.shadowSoftness = lc.shadowSoftness;
        sl.shadowMapSize = static_cast<u32>(lc.shadowMapSize);
        sl.cascadeCount = static_cast<u32>(lc.cascadeCount);
        sl.shadowDistance = lc.shadowDistance;
        sl.cascadeSplitLambda = lc.cascadeSplitLambda;
        sl.sunDiskSizeDeg = lc.sunDiskSizeDeg;
        sl.sunDiskIntensity = lc.sunDiskIntensity;
        if (lc.type == LightType::Directional && !hasSun) {
            hasSun = true;
            sun = sl;
            continue;
        }
        lights.push_back(sl);
    }

    // Height fog (first enabled VolumetricFogComponent).
    auto fogView = reg.view<const VolumetricFogComponent, const TransformComponent>();
    for (Entity e : fogView) {
        const auto& fog = fogView.get<const VolumetricFogComponent>(e);
        if (!fog.enabled) continue;
        const f32 height = fogView.get<const TransformComponent>(e).position.y;
        out.fog.scatteringColor = fog.scatteringColor;
        out.fog.density = fog.density;
        out.fog.height = height;
        out.fog.falloff = fog.heightFalloff;
        out.fog.anisotropy = fog.anisotropy;
        out.fog.maxDistance = fog.maxDistance;
        out.fog.steps = fog.steps;
        break;
    }

    // Environment: physical sky + analytic sun/IBL (first EnvironmentComponent).
    for (Entity e : reg.view<const EnvironmentComponent>()) {
        const auto& env = reg.get<const EnvironmentComponent>(e);
        out.sky.enabled = env.skyEnabled;
        if (hasSun) {
            out.sky.sunDirection = sun.direction;
            out.sky.sunColor = sun.color;
            out.sky.sunIntensity = sun.intensity;
            out.sky.sunDiskSizeDeg = sun.sunDiskSizeDeg;
            out.sky.sunDiskIntensity = sun.sunDiskIntensity;
        }
        out.sky.rayleighScattering = env.rayleighScattering;
        out.sky.rayleighScaleHeight = env.rayleighScaleHeight;
        out.sky.mieScattering = env.mieScattering;
        out.sky.mieAbsorption = env.mieAbsorption;
        out.sky.mieScaleHeight = env.mieScaleHeight;
        out.sky.mieAnisotropy = env.mieAnisotropy;
        out.sky.ozoneScale = env.ozoneScale;
        out.sky.skyIntensity = env.skyIntensity;
        out.sky.saturation = env.saturation;
        out.sky.exposure = env.exposure;
        out.sky.skyTint = env.skyTint;
        out.sky.groundColor = env.groundColor;
        if (hasSun) {
            out.lighting.sunDirection = sun.direction;
            out.lighting.sunColor = sun.color;
            out.lighting.sunIntensity = sun.intensity;
            out.lighting.sunShadows = sun.castShadows;
            out.lighting.shadowDistance = sun.shadowDistance;
            out.lighting.shadowSoftness = sun.shadowSoftness;
            out.lighting.shadowBias = sun.shadowBias;
            out.lighting.normalBias = sun.normalBias;
            out.lighting.cascadeSplitLambda = sun.cascadeSplitLambda;
            out.lighting.cascadeCount = sun.cascadeCount;
        }
        out.lighting.groundColor = env.groundColor;
        out.lighting.iblIntensity = env.iblIntensity;
        out.lighting.skyZenith = Vec3(0.14f * env.skyTint.x, 0.30f * env.skyTint.y,
                                      0.64f * env.skyTint.z);
        out.lighting.skyHorizon = Vec3(0.58f * env.skyTint.x, 0.66f * env.skyTint.y,
                                       0.80f * env.skyTint.z);
        break;
    }

    // If the scene authored no directional light, keep a usable default sun so
    // the game view is never black (matches the renderer's built-in default).
    out.instances = instances.data();
    out.instanceCount = static_cast<u32>(instances.size());
    out.lights = lights.data();
    out.lightCount = static_cast<u32>(lights.size());
}

}  // namespace Luma::SceneRender
