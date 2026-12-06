#include "Luma/Waterscape/Components/WaterReflection.h"

#include "Luma/Scene/ComponentReflection.h"

namespace Luma {

template <>
struct SerialTraits<Math::Vec2> {
    static SerialValue Write(const Math::Vec2& v) {
        SerialValue a = SerialValue::MakeArray();
        a.PushBack(static_cast<f64>(v.x));
        a.PushBack(static_cast<f64>(v.y));
        return a;
    }
    static void Read(const SerialValue& s, Math::Vec2& v) {
        if (s.IsArray() && s.Size() >= 2) {
            v.x = static_cast<f32>(s.At(0).AsFloat(v.x));
            v.y = static_cast<f32>(s.At(1).AsFloat(v.y));
        }
    }
};

template <>
struct SerialTraits<std::vector<Math::Vec3>> {
    static SerialValue Write(const std::vector<Math::Vec3>& values) {
        SerialValue a = SerialValue::MakeArray();
        for (const auto& v : values) {
            a.PushBack(SerialTraits<Math::Vec3>::Write(v));
        }
        return a;
    }
    static void Read(const SerialValue& s, std::vector<Math::Vec3>& values) {
        if (!s.IsArray()) return;
        values.clear();
        values.reserve(s.Size());
        for (const SerialValue& e : s.Elements()) {
            Math::Vec3 v{};
            SerialTraits<Math::Vec3>::Read(e, v);
            values.push_back(v);
        }
    }
};

template <>
const TypeInfo<Waterscape::WaterBodyComponent>& GetTypeInfo<Waterscape::WaterBodyComponent>() {
    static const TypeInfo<Waterscape::WaterBodyComponent> info = [] {
        TypeBuilder<Waterscape::WaterBodyComponent> b("WaterBody");
        b.Property("kind", &Waterscape::WaterBodyComponent::kind)
            .Category("Water").DisplayName("Body Kind")
            .Enum({"Ocean", "Lake", "River", "Pond", "Custom", "Volume"});
        b.Property("infiniteExtent", &Waterscape::WaterBodyComponent::infiniteExtent).Category("Bounds");
        b.Property("boundsHalfExtents", &Waterscape::WaterBodyComponent::boundsHalfExtents).Category("Bounds");
        b.Property("waterLevel", &Waterscape::WaterBodyComponent::waterLevel).Category("Water");
        b.Property("waterDepth", &Waterscape::WaterBodyComponent::waterDepth).Category("Water").Range(0.1, 1000.0);
        b.Property("density", &Waterscape::WaterBodyComponent::density).Category("Water").Range(100.0, 5000.0);
        b.Property("surfaceMaterial", &Waterscape::WaterBodyComponent::surfaceMaterial).Category("Rendering");
        b.Property("flowDirection", &Waterscape::WaterBodyComponent::flowDirection).Category("Flow");
        b.Property("flowSpeed", &Waterscape::WaterBodyComponent::flowSpeed).Category("Flow").Range(0.0, 50.0);
        b.Property("waveAmplitude", &Waterscape::WaterBodyComponent::waveAmplitude).Category("Waves").Range(0.0, 20.0);
        b.Property("waveFrequency", &Waterscape::WaterBodyComponent::waveFrequency).Category("Waves").Range(0.01, 10.0);
        b.Property("waveDirection", &Waterscape::WaterBodyComponent::waveDirection).Category("Waves");
        b.Property("waveSpeed", &Waterscape::WaterBodyComponent::waveSpeed).Category("Waves").Range(0.0, 20.0);
        b.Property("waveIntensity", &Waterscape::WaterBodyComponent::waveIntensity).Category("Waves").Range(0.0, 5.0);
        b.Property("surfaceTurbulence", &Waterscape::WaterBodyComponent::surfaceTurbulence).Category("Waves").Range(0.0, 1.0);
        b.Property("shorelineFoamDistance", &Waterscape::WaterBodyComponent::shorelineFoamDistance).Category("Shoreline");
        b.Property("shorelineBlendDistance", &Waterscape::WaterBodyComponent::shorelineBlendDistance).Category("Shoreline");
        b.Property("underwaterFogColor", &Waterscape::WaterBodyComponent::underwaterFogColor).Category("Underwater").Color();
        b.Property("underwaterFogDensity", &Waterscape::WaterBodyComponent::underwaterFogDensity).Category("Underwater");
        b.Property("absorption", &Waterscape::WaterBodyComponent::absorption).Category("Optical").Color();
        b.Property("scattering", &Waterscape::WaterBodyComponent::scattering).Category("Optical").Color();
        b.Property("refractionIndex", &Waterscape::WaterBodyComponent::refractionIndex).Category("Optical").Range(1.0, 2.0);
        b.Property("reflectionIntensity", &Waterscape::WaterBodyComponent::reflectionIntensity).Category("Optical").Range(0.0, 2.0);
        b.Property("reflectionRoughness", &Waterscape::WaterBodyComponent::reflectionRoughness).Category("Optical").Range(0.0, 1.0);
        return b.Build();
    }();
    return info;
}

template <>
const TypeInfo<Waterscape::WaterSurfaceComponent>& GetTypeInfo<Waterscape::WaterSurfaceComponent>() {
    static const TypeInfo<Waterscape::WaterSurfaceComponent> info = [] {
        TypeBuilder<Waterscape::WaterSurfaceComponent> b("WaterSurface");
        b.Property("meshResolutionX", &Waterscape::WaterSurfaceComponent::meshResolutionX).Category("Surface");
        b.Property("meshResolutionZ", &Waterscape::WaterSurfaceComponent::meshResolutionZ).Category("Surface");
        b.Property("enableGerstnerWaves", &Waterscape::WaterSurfaceComponent::enableGerstnerWaves).Category("Surface");
        b.Property("surfaceTurbulence", &Waterscape::WaterSurfaceComponent::surfaceTurbulence).Category("Surface");
        b.Property("shorelineFoamWidth", &Waterscape::WaterSurfaceComponent::shorelineFoamWidth).Category("Surface");
        b.Property("refractionScale", &Waterscape::WaterSurfaceComponent::refractionScale).Category("Surface");
        b.Property("reflectionScale", &Waterscape::WaterSurfaceComponent::reflectionScale).Category("Surface");
        return b.Build();
    }();
    return info;
}

template <>
const TypeInfo<Waterscape::WaterSplineComponent>& GetTypeInfo<Waterscape::WaterSplineComponent>() {
    static const TypeInfo<Waterscape::WaterSplineComponent> info = [] {
        TypeBuilder<Waterscape::WaterSplineComponent> b("WaterSpline");
        b.Property("controlPoints", &Waterscape::WaterSplineComponent::controlPoints).Category("Spline");
        b.Property("riverWidth", &Waterscape::WaterSplineComponent::riverWidth).Category("Spline").Range(0.5, 500.0);
        b.Property("riverDepth", &Waterscape::WaterSplineComponent::riverDepth).Category("Spline").Range(0.1, 100.0);
        b.Property("flowSpeed", &Waterscape::WaterSplineComponent::flowSpeed).Category("Spline").Range(0.0, 50.0);
        return b.Build();
    }();
    return info;
}

template <>
const TypeInfo<Waterscape::BuoyancyComponent>& GetTypeInfo<Waterscape::BuoyancyComponent>() {
    static const TypeInfo<Waterscape::BuoyancyComponent> info = [] {
        TypeBuilder<Waterscape::BuoyancyComponent> b("Buoyancy");
        b.Property("enabled", &Waterscape::BuoyancyComponent::enabled).Category("Buoyancy");
        b.Property("useObjectMass", &Waterscape::BuoyancyComponent::useObjectMass).Category("Buoyancy");
        b.Property("fluidDensity", &Waterscape::BuoyancyComponent::fluidDensity).Category("Buoyancy").Range(100.0, 5000.0);
        b.Property("buoyancyMultiplier", &Waterscape::BuoyancyComponent::buoyancyMultiplier).Category("Buoyancy").Range(0.0, 10.0);
        b.Property("linearWaterDrag", &Waterscape::BuoyancyComponent::linearWaterDrag).Category("Drag").Range(0.0, 50.0);
        b.Property("angularWaterDrag", &Waterscape::BuoyancyComponent::angularWaterDrag).Category("Drag").Range(0.0, 50.0);
        b.Property("pontoonPositions", &Waterscape::BuoyancyComponent::pontoonPositions).Category("Pontoons");
        b.Property("pontoonRadii", &Waterscape::BuoyancyComponent::pontoonRadii).Category("Pontoons");
        b.Property("maxBuoyancyForce", &Waterscape::BuoyancyComponent::maxBuoyancyForce).Category("Buoyancy").Range(0.0, 1000000.0);
        b.Property("waveFollowing", &Waterscape::BuoyancyComponent::waveFollowing).Category("Buoyancy");
        b.Property("currentInfluence", &Waterscape::BuoyancyComponent::currentInfluence).Category("Buoyancy").Range(0.0, 5.0);
        b.Property("submersionThreshold", &Waterscape::BuoyancyComponent::submersionThreshold).Category("Buoyancy").Range(0.0, 1.0);
        return b.Build();
    }();
    return info;
}

template <>
const TypeInfo<Waterscape::WaterInteractionComponent>& GetTypeInfo<Waterscape::WaterInteractionComponent>() {
    static const TypeInfo<Waterscape::WaterInteractionComponent> info = [] {
        TypeBuilder<Waterscape::WaterInteractionComponent> b("WaterInteraction");
        b.Property("enabled", &Waterscape::WaterInteractionComponent::enabled).Category("Interaction");
        b.Property("wakeStrength", &Waterscape::WaterInteractionComponent::wakeStrength).Category("Interaction");
        b.Property("rippleRadius", &Waterscape::WaterInteractionComponent::rippleRadius).Category("Interaction");
        b.Property("minVelocityThreshold", &Waterscape::WaterInteractionComponent::minVelocityThreshold).Category("Interaction");
        return b.Build();
    }();
    return info;
}

template <>
const TypeInfo<Waterscape::WaterFlowComponent>& GetTypeInfo<Waterscape::WaterFlowComponent>() {
    static const TypeInfo<Waterscape::WaterFlowComponent> info = [] {
        TypeBuilder<Waterscape::WaterFlowComponent> b("WaterFlow");
        b.Property("flowDirection", &Waterscape::WaterFlowComponent::flowDirection).Category("Flow");
        b.Property("flowSpeed", &Waterscape::WaterFlowComponent::flowSpeed).Category("Flow");
        b.Property("turbulence", &Waterscape::WaterFlowComponent::turbulence).Category("Flow");
        return b.Build();
    }();
    return info;
}

template <>
const TypeInfo<Waterscape::SwimmingComponent>& GetTypeInfo<Waterscape::SwimmingComponent>() {
    static const TypeInfo<Waterscape::SwimmingComponent> info = [] {
        TypeBuilder<Waterscape::SwimmingComponent> b("Swimming");
        b.Property("isSwimming", &Waterscape::SwimmingComponent::isSwimming).Category("Swimming");
        b.Property("swimSpeed", &Waterscape::SwimmingComponent::swimSpeed).Category("Swimming");
        b.Property("verticalSwimSpeed", &Waterscape::SwimmingComponent::verticalSwimSpeed).Category("Swimming");
        b.Property("neutralBuoyancyDepth", &Waterscape::SwimmingComponent::neutralBuoyancyDepth).Category("Swimming");
        return b.Build();
    }();
    return info;
}

template <>
const TypeInfo<Waterscape::UnderwaterEffectsComponent>& GetTypeInfo<Waterscape::UnderwaterEffectsComponent>() {
    static const TypeInfo<Waterscape::UnderwaterEffectsComponent> info = [] {
        TypeBuilder<Waterscape::UnderwaterEffectsComponent> b("UnderwaterEffects");
        b.Property("enabled", &Waterscape::UnderwaterEffectsComponent::enabled)
            .Category("General Underwater Settings").DisplayName("Enable Underwater Rendering");
        b.Property("blendRadius", &Waterscape::UnderwaterEffectsComponent::blendRadius)
            .Category("General Underwater Settings").Range(0.0, 10.0);
        b.Property("transitionHysteresis", &Waterscape::UnderwaterEffectsComponent::transitionHysteresis)
            .Category("General Underwater Settings").Range(0.0, 1.0);

        b.Property("enableDepthFog", &Waterscape::UnderwaterEffectsComponent::enableDepthFog)
            .Category("Depth Fog");
        b.Property("fogColor", &Waterscape::UnderwaterEffectsComponent::fogColor)
            .Category("Depth Fog").Color();
        b.Property("fogStartDistance", &Waterscape::UnderwaterEffectsComponent::fogStartDistance)
            .Category("Depth Fog").Range(0.0, 100.0);
        b.Property("fogEndDistance", &Waterscape::UnderwaterEffectsComponent::fogEndDistance)
            .Category("Depth Fog").Range(0.1, 250.0);
        b.Property("fogFalloff", &Waterscape::UnderwaterEffectsComponent::fogFalloff)
            .Category("Depth Fog").Range(0.05, 5.0);
        b.Property("fogDensity", &Waterscape::UnderwaterEffectsComponent::fogDensity)
            .Category("Depth Fog").Range(0.0, 1.0);

        b.Property("absorption", &Waterscape::UnderwaterEffectsComponent::absorption)
            .Category("Absorption and Scattering").Color();
        b.Property("scattering", &Waterscape::UnderwaterEffectsComponent::scattering)
            .Category("Absorption and Scattering").Color();
        b.Property("opticalDensity", &Waterscape::UnderwaterEffectsComponent::opticalDensity)
            .Category("Absorption and Scattering").Range(0.0, 5.0);
        b.Property("scatteringIntensity", &Waterscape::UnderwaterEffectsComponent::scatteringIntensity)
            .Category("Absorption and Scattering").Range(0.0, 2.0);

        b.Property("enableRippleWarping", &Waterscape::UnderwaterEffectsComponent::enableRippleWarping)
            .Category("Ripple Warping");
        b.Property("rippleStrength", &Waterscape::UnderwaterEffectsComponent::rippleStrength)
            .Category("Ripple Warping").Range(0.0, 0.05);
        b.Property("rippleFrequency", &Waterscape::UnderwaterEffectsComponent::rippleFrequency)
            .Category("Ripple Warping").Range(1.0, 120.0);
        b.Property("rippleSpeed", &Waterscape::UnderwaterEffectsComponent::rippleSpeed)
            .Category("Ripple Warping").Range(0.0, 10.0);
        b.Property("secondaryRippleStrength", &Waterscape::UnderwaterEffectsComponent::secondaryRippleStrength)
            .Category("Ripple Warping").Range(0.0, 0.05);
        b.Property("secondaryRippleFrequency", &Waterscape::UnderwaterEffectsComponent::secondaryRippleFrequency)
            .Category("Ripple Warping").Range(1.0, 150.0);

        b.Property("enableLensDistortion", &Waterscape::UnderwaterEffectsComponent::enableLensDistortion)
            .Category("Lens Distortion");
        b.Property("lensScale", &Waterscape::UnderwaterEffectsComponent::lensScale)
            .Category("Lens Distortion").Range(0.2, 1.5);
        b.Property("lensStrength", &Waterscape::UnderwaterEffectsComponent::lensStrength)
            .Category("Lens Distortion").Range(0.0, 1.0);
        b.Property("edgeFalloff", &Waterscape::UnderwaterEffectsComponent::edgeFalloff)
            .Category("Lens Distortion").Range(0.2, 6.0);

        b.Property("enableEdgeBlur", &Waterscape::UnderwaterEffectsComponent::enableEdgeBlur)
            .Category("Blur");
        b.Property("blurQuality", &Waterscape::UnderwaterEffectsComponent::blurQuality)
            .Category("Blur").Enum({"Disabled", "FiveTap", "NineTap", "DepthAware"});
        b.Property("blurStrength", &Waterscape::UnderwaterEffectsComponent::blurStrength)
            .Category("Blur").Range(0.0, 1.0);
        b.Property("blurRadius", &Waterscape::UnderwaterEffectsComponent::blurRadius)
            .Category("Blur").Range(0.0, 8.0);
        b.Property("blurDepthThreshold", &Waterscape::UnderwaterEffectsComponent::blurDepthThreshold)
            .Category("Blur").Range(0.1, 20.0);

        b.Property("enableCaustics", &Waterscape::UnderwaterEffectsComponent::enableCaustics)
            .Category("Caustics");
        b.Property("causticsIntensity", &Waterscape::UnderwaterEffectsComponent::causticsIntensity)
            .Category("Caustics").Range(0.0, 2.0);
        b.Property("causticsScale", &Waterscape::UnderwaterEffectsComponent::causticsScale)
            .Category("Caustics").Range(0.05, 5.0);
        b.Property("causticsSpeed", &Waterscape::UnderwaterEffectsComponent::causticsSpeed)
            .Category("Caustics").Range(0.0, 5.0);

        b.Property("enableWaterline", &Waterscape::UnderwaterEffectsComponent::enableWaterline)
            .Category("Waterline Transition");
        b.Property("waterlineThickness", &Waterscape::UnderwaterEffectsComponent::waterlineThickness)
            .Category("Waterline Transition").Range(0.01, 0.5);
        return b.Build();
    }();
    return info;
}

template <>
const TypeInfo<Waterscape::WaterExclusionVolumeComponent>& GetTypeInfo<Waterscape::WaterExclusionVolumeComponent>() {
    static const TypeInfo<Waterscape::WaterExclusionVolumeComponent> info = [] {
        TypeBuilder<Waterscape::WaterExclusionVolumeComponent> b("WaterExclusionVolume");
        b.Property("active", &Waterscape::WaterExclusionVolumeComponent::active).Category("Exclusion");
        b.Property("halfExtents", &Waterscape::WaterExclusionVolumeComponent::halfExtents).Category("Exclusion");
        return b.Build();
    }();
    return info;
}

}  // namespace Luma
