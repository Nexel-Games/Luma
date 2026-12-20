#pragma once

#include "Luma/Math/Math.h"
#include "Luma/Scene/Components.h"
#include "Luma/Serialization/Reflection.h"

// Reflection registration for the built-in scene components, plus the SerialTraits
// specialization that lets math vectors serialize as [x, y, z] arrays. This is the
// single place that describes each component's fields (names, categories, ranges),
// and it drives both scene serialization and (later) the data-driven Inspector.

namespace Luma {

// Math::Vec3 <-> JSON array [x, y, z].
template <>
struct SerialTraits<Math::Vec3> {
    static SerialValue Write(const Math::Vec3& v) {
        SerialValue a = SerialValue::MakeArray();
        a.PushBack(static_cast<f64>(v.x));
        a.PushBack(static_cast<f64>(v.y));
        a.PushBack(static_cast<f64>(v.z));
        return a;
    }
    static void Read(const SerialValue& s, Math::Vec3& v) {
        if (s.IsArray() && s.Size() >= 3) {
            v.x = static_cast<f32>(s.At(0).AsFloat(v.x));
            v.y = static_cast<f32>(s.At(1).AsFloat(v.y));
            v.z = static_cast<f32>(s.At(2).AsFloat(v.z));
        }
    }
};

// Math::Vec2 <-> JSON array [x, y].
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

// std::vector<Math::Vec3> <-> JSON array of [x, y, z] (spline points, paths).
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

// std::vector<std::string> <-> JSON array of strings.
template <>
struct SerialTraits<std::vector<std::string>> {
    static SerialValue Write(const std::vector<std::string>& v) {
        SerialValue a = SerialValue::MakeArray();
        for (const std::string& s : v) a.PushBack(SerialValue{s});
        return a;
    }
    static void Read(const SerialValue& s, std::vector<std::string>& v) {
        if (!s.IsArray()) return;
        v.clear();
        for (const SerialValue& e : s.Elements()) v.push_back(e.AsString());
    }
};

template <>
struct SerialTraits<std::vector<f32>> {
    static SerialValue Write(const std::vector<f32>& values) {
        SerialValue a = SerialValue::MakeArray();
        for (f32 value : values) a.PushBack(static_cast<f64>(value));
        return a;
    }
    static void Read(const SerialValue& s, std::vector<f32>& values) {
        if (!s.IsArray()) return;
        values.clear();
        values.reserve(s.Size());
        for (const SerialValue& e : s.Elements()) values.push_back(static_cast<f32>(e.AsFloat()));
    }
};

template <>
struct SerialTraits<std::vector<LandscapeLayer>> {
    static SerialValue Write(const std::vector<LandscapeLayer>& layers) {
        SerialValue a = SerialValue::MakeArray();
        for (const auto& layer : layers) {
            SerialValue o = SerialValue::MakeObject();
            o["name"] = layer.name; o["material"] = layer.material; o["visible"] = layer.visible;
            a.PushBack(std::move(o));
        }
        return a;
    }
    static void Read(const SerialValue& s, std::vector<LandscapeLayer>& layers) {
        if (!s.IsArray()) return;
        layers.clear();
        for (const auto& e : s.Elements()) {
            LandscapeLayer layer;
            if (const auto* v = e.Find("name")) layer.name = v->AsString("Layer");
            if (const auto* v = e.Find("material")) layer.material = v->AsString();
            if (const auto* v = e.Find("visible")) layer.visible = v->AsBool(true);
            layers.push_back(std::move(layer));
        }
    }
};

// Post-process material stack <-> JSON array of {material, weight, enabled}.
template <>
struct SerialTraits<std::vector<PostProcessMaterial>> {
    static SerialValue Write(const std::vector<PostProcessMaterial>& v) {
        SerialValue a = SerialValue::MakeArray();
        for (const PostProcessMaterial& m : v) {
            SerialValue o = SerialValue::MakeObject();
            o["material"] = SerialValue{m.material};
            o["weight"] = SerialValue{static_cast<f64>(m.weight)};
            o["enabled"] = SerialValue{m.enabled};
            a.PushBack(std::move(o));
        }
        return a;
    }
    static void Read(const SerialValue& s, std::vector<PostProcessMaterial>& v) {
        if (!s.IsArray()) return;
        v.clear();
        for (const SerialValue& e : s.Elements()) {
            PostProcessMaterial m;
            if (const SerialValue* p = e.Find("material")) m.material = p->AsString();
            if (const SerialValue* p = e.Find("weight")) m.weight = static_cast<f32>(p->AsFloat(1.0));
            if (const SerialValue* p = e.Find("enabled")) m.enabled = p->AsBool(true);
            v.push_back(std::move(m));
        }
    }
};

// Per-component descriptors (defined in ComponentReflection.cpp).
template <>
const TypeInfo<NameComponent>& GetTypeInfo<NameComponent>();
template <>
const TypeInfo<TransformComponent>& GetTypeInfo<TransformComponent>();
template <>
const TypeInfo<MeshRendererComponent>& GetTypeInfo<MeshRendererComponent>();
template <>
const TypeInfo<LandscapeAssetBlendComponent>& GetTypeInfo<LandscapeAssetBlendComponent>();
template <>
const TypeInfo<LandscapeComponent>& GetTypeInfo<LandscapeComponent>();

// A native editable ProMesh actor (topology stored in the scene).
template <>
const TypeInfo<ProMeshComponent>& GetTypeInfo<ProMeshComponent>();
template <>
const TypeInfo<AnimationPlayerComponent>& GetTypeInfo<AnimationPlayerComponent>();
template <>
const TypeInfo<AnimationBlueprintComponent>& GetTypeInfo<AnimationBlueprintComponent>();
template <>
const TypeInfo<CharacterControllerComponent>& GetTypeInfo<CharacterControllerComponent>();
template <>
const TypeInfo<StartPositionComponent>& GetTypeInfo<StartPositionComponent>();
template <>
const TypeInfo<NavMeshBoundsVolumeComponent>& GetTypeInfo<NavMeshBoundsVolumeComponent>();
template <>
const TypeInfo<NavigationModifierComponent>& GetTypeInfo<NavigationModifierComponent>();
template <>
const TypeInfo<NavigationObstacleComponent>& GetTypeInfo<NavigationObstacleComponent>();
template <>
const TypeInfo<NavigationLinkComponent>& GetTypeInfo<NavigationLinkComponent>();
template <>
const TypeInfo<NavigationAgentComponent>& GetTypeInfo<NavigationAgentComponent>();
template <>
const TypeInfo<PathFollowingComponent>& GetTypeInfo<PathFollowingComponent>();
template <>
const TypeInfo<SkeletonJointComponent>& GetTypeInfo<SkeletonJointComponent>();
template <>
const TypeInfo<CanvasComponent>& GetTypeInfo<CanvasComponent>();
template <>
const TypeInfo<AudioSourceComponent>& GetTypeInfo<AudioSourceComponent>();
template <>
const TypeInfo<AudioListenerComponent>& GetTypeInfo<AudioListenerComponent>();
template <>
const TypeInfo<CameraComponent>& GetTypeInfo<CameraComponent>();
template <>
const TypeInfo<ControllerComponent>& GetTypeInfo<ControllerComponent>();
template <>
const TypeInfo<CameraFollowComponent>& GetTypeInfo<CameraFollowComponent>();
template <>
const TypeInfo<LightComponent>& GetTypeInfo<LightComponent>();
template <>
const TypeInfo<EnvironmentComponent>& GetTypeInfo<EnvironmentComponent>();
template <>
const TypeInfo<PostProcessComponent>& GetTypeInfo<PostProcessComponent>();

}  // namespace Luma
