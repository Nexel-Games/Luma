#include "Luma/Scene/ComponentReflection.h"
#include "Luma/Scene/VolumetricFog.h"

namespace Luma {

template <>
const TypeInfo<VolumetricFogComponent>& GetTypeInfo<VolumetricFogComponent>() {
    static const auto info = [] {
        TypeBuilder<VolumetricFogComponent> b("VolumetricFog");
        b.Property("enabled", &VolumetricFogComponent::enabled).Category("Fog");
        b.Property("density", &VolumetricFogComponent::density).Category("Fog").Range(0, 1);
        b.Property("heightFalloff", &VolumetricFogComponent::heightFalloff).Category("Fog").Range(0, 2);
        b.Property("scatteringColor", &VolumetricFogComponent::scatteringColor).Category("Scattering").Color();
        b.Property("anisotropy", &VolumetricFogComponent::anisotropy).Category("Scattering").Range(-0.9, 0.9);
        b.Property("maxDistance", &VolumetricFogComponent::maxDistance).Category("Rendering").Range(1, 2000);
        b.Property("steps", &VolumetricFogComponent::steps).Category("Rendering").Range(4, 64);
        return b.Build();
    }();
    return info;
}

template <>
const TypeInfo<NameComponent>& GetTypeInfo<NameComponent>() {
    static const TypeInfo<NameComponent> info = [] {
        TypeBuilder<NameComponent> b("Name");
        b.Property("name", &NameComponent::name).Category("General");
        return b.Build();
    }();
    return info;
}

template <>
const TypeInfo<TransformComponent>& GetTypeInfo<TransformComponent>() {
    static const TypeInfo<TransformComponent> info = [] {
        TypeBuilder<TransformComponent> b("Transform");
        b.Property("position", &TransformComponent::position).Category("Transform");
        b.Property("rotationEuler", &TransformComponent::rotationEuler)
            .Category("Transform")
            .Tooltip("Euler angles in degrees");
        b.Property("scale", &TransformComponent::scale).Category("Transform");
        return b.Build();
    }();
    return info;
}

template <>
const TypeInfo<MeshRendererComponent>& GetTypeInfo<MeshRendererComponent>() {
    static const TypeInfo<MeshRendererComponent> info = [] {
        TypeBuilder<MeshRendererComponent> b("MeshRenderer");
        b.Property("primitive", &MeshRendererComponent::primitive)
            .Category("Mesh")
            .DisplayName("Shape")
            .Enum({"Cube", "Plane", "Sphere", "Cylinder"});
        b.Property("mesh", &MeshRendererComponent::mesh)
            .Category("Mesh")
            .Tooltip("Mesh asset virtual path. Empty draws the primitive shape.");
        b.Property("skeletal", &MeshRendererComponent::skeletal)
            .Category("Mesh")
            .DisplayName("Skeletal Mesh")
            .Tooltip("Enable for a skeletal mesh asset so animation playback and skinning are applied.");
        b.Property("additionalSkeletalMeshes", &MeshRendererComponent::additionalSkeletalMeshes)
            .Category("Mesh")
            .DisplayName("Additional Skeletal Meshes")
            .Tooltip("Other skeletal mesh assets rendered on this actor with the same transform and animation.");
        b.Property("materials", &MeshRendererComponent::materials)
            .Category("Materials")
            .Tooltip("Material overrides, one per mesh section (virtual asset paths; empty = "
                     "the mesh's own material)");
        b.Property("affectGI", &MeshRendererComponent::affectGI)
            .Category("Lumenite GI")
            .DisplayName("Affect GI");
        b.Property("emissiveGIBoost", &MeshRendererComponent::emissiveGIBoost)
            .Category("Lumenite GI")
            .DisplayName("Emissive GI Boost")
            .Range(0.0, 10.0);
        return b.Build();
    }();
    return info;
}

template <>
const TypeInfo<LandscapeAssetBlendComponent>& GetTypeInfo<LandscapeAssetBlendComponent>() {
    static const TypeInfo<LandscapeAssetBlendComponent> info = [] {
        TypeBuilder<LandscapeAssetBlendComponent> b("LandscapeAssetBlend");
        b.Property("distance", &LandscapeAssetBlendComponent::distance)
            .Category("Blend").DisplayName("Blend Distance")
            .Tooltip("Vertical gap (metres) over which the blend fades out above the terrain.");
        b.Property("strength", &LandscapeAssetBlendComponent::strength)
            .Category("Blend").DisplayName("Blend Strength");
        b.Property("falloff", &LandscapeAssetBlendComponent::falloff)
            .Category("Blend").DisplayName("Blend Falloff");
        b.Property("baseColor", &LandscapeAssetBlendComponent::baseColor)
            .Category("Channels").DisplayName("Blend Base Color");
        b.Property("roughness", &LandscapeAssetBlendComponent::roughness)
            .Category("Channels").DisplayName("Blend Roughness");
        b.Property("terrainColor", &LandscapeAssetBlendComponent::terrainColor)
            .Category("Blend").DisplayName("Terrain Color").Color();
        return b.Build();
    }();
    return info;
}

template <>
const TypeInfo<LandscapeComponent>& GetTypeInfo<LandscapeComponent>() {    static const TypeInfo<LandscapeComponent> info = [] {
        TypeBuilder<LandscapeComponent> b("Landscape");
        b.Property("sectionSize", &LandscapeComponent::sectionSize).Category("Landscape").DisplayName("Section Size").Range(7, 255);
        b.Property("componentsX", &LandscapeComponent::componentsX).Category("Landscape").DisplayName("Components X").Range(1, 64);
        b.Property("componentsY", &LandscapeComponent::componentsY).Category("Landscape").DisplayName("Components Y").Range(1, 64);
        b.Property("quadSize", &LandscapeComponent::quadSize).Category("Landscape").DisplayName("Quad Size").Range(0.05, 64.0);
        b.Property("heightScale", &LandscapeComponent::heightScale).Category("Landscape").DisplayName("Height Scale").Range(1.0, 8192.0);
        b.Property("gridSize", &LandscapeComponent::gridSize).Category("World Partition").DisplayName("Grid Size").Range(1, 64);
        b.Property("regionSize", &LandscapeComponent::regionSize).Category("World Partition").DisplayName("Region Size").Range(1, 256);
        b.Property("streamingDistance", &LandscapeComponent::streamingDistance).Category("World Partition").DisplayName("Streaming Distance").Range(16.0, 100000.0);
        b.Property("material", &LandscapeComponent::material).Category("Landscape").DisplayName("Landscape Material");
        b.Property("heightData", &LandscapeComponent::heightData).Category("Height Data");
        b.Property("layers", &LandscapeComponent::layers).Category("Paint Layers");
        return b.Build();
    }();
    return info;
}

template <>
const TypeInfo<ProMeshComponent>& GetTypeInfo<ProMeshComponent>() {
    static const TypeInfo<ProMeshComponent> info = [] {
        TypeBuilder<ProMeshComponent> b("ProMesh");
        b.Property("showWireframe", &ProMeshComponent::showWireframe)
            .Category("ProMesh")
            .DisplayName("Show Wireframe")
            .Tooltip("Draw the editable topology's edges over the shaded mesh.");
        b.Property("showVertices", &ProMeshComponent::showVertices)
            .Category("ProMesh")
            .DisplayName("Show Vertices");
        b.Property("showFaces", &ProMeshComponent::showFaces)
            .Category("ProMesh")
            .DisplayName("Show Faces")
            .Tooltip("Tint the selected faces in the viewport.");
        b.Property("castShadow", &ProMeshComponent::castShadow)
            .Category("Rendering")
            .DisplayName("Cast Shadow");
        b.Property("affectGI", &ProMeshComponent::affectGI)
            .Category("Rendering")
            .DisplayName("Affect GI");
        b.Property("emissiveGIBoost", &ProMeshComponent::emissiveGIBoost)
            .Category("Rendering")
            .DisplayName("Emissive GI Boost")
            .Range(0.0, 100.0);
        b.Property("sourceAsset", &ProMeshComponent::sourceAsset)
            .Category("ProMesh")
            .DisplayName("Source Asset")
            .Tooltip("The static mesh asset this ProMesh was converted from, if any.");
        return b.Build();
    }();
    return info;
}

template <>
const TypeInfo<AnimationPlayerComponent>& GetTypeInfo<AnimationPlayerComponent>() {
    static const TypeInfo<AnimationPlayerComponent> info = [] {
        TypeBuilder<AnimationPlayerComponent> b("AnimationPlayer");
        b.Property("clip", &AnimationPlayerComponent::clip)
            .Category("Animation")
            .Tooltip("Animation clip asset virtual path.");
        b.Property("playing", &AnimationPlayerComponent::playing).Category("Playback");
        b.Property("looping", &AnimationPlayerComponent::looping).Category("Playback");
        b.Property("speed", &AnimationPlayerComponent::speed).Category("Playback").Range(-4.0, 4.0);
        b.Property("timeSeconds", &AnimationPlayerComponent::timeSeconds)
            .Category("Playback")
            .DisplayName("Time (seconds)");
        b.Property("rootMotion", &AnimationPlayerComponent::rootMotion)
            .Category("Root Motion")
            .DisplayName("Root Motion")
            .Enum({"None", "In Place", "Drive Actor"})
            .Tooltip("How the clip's hips locomotion is handled. None plays it as "
                     "authored (a walk clip slides forward in place). In Place strips the "
                     "travel so it animates on the spot. Drive Actor moves the character by it.");
        return b.Build();
    }();
    return info;
}

template <>
const TypeInfo<AnimationBlueprintComponent>& GetTypeInfo<AnimationBlueprintComponent>() {
    static const TypeInfo<AnimationBlueprintComponent> info = [] {
        TypeBuilder<AnimationBlueprintComponent> b("AnimationBlueprint");
        b.Property("blueprint", &AnimationBlueprintComponent::blueprint)
            .Category("Animation")
            .DisplayName("Animation Blueprint")
            .Tooltip("Animation Blueprint asset virtual path.");
        b.Property("playing", &AnimationBlueprintComponent::playing).Category("Playback");
        b.Property("speed", &AnimationBlueprintComponent::speed).Category("Playback").Range(-4.0, 4.0);
        return b.Build();
    }();
    return info;
}

template <>
const TypeInfo<CharacterControllerComponent>& GetTypeInfo<CharacterControllerComponent>() {
    static const TypeInfo<CharacterControllerComponent> info = [] {
        TypeBuilder<CharacterControllerComponent> b("CharacterController");
        b.Property("playerControlled", &CharacterControllerComponent::playerControlled)
            .Category("Input").DisplayName("Player Controlled");
        b.Property("moveSpeed", &CharacterControllerComponent::moveSpeed)
            .Category("Movement").DisplayName("Move Speed").Range(0.0, 30.0);
        b.Property("speedParameter", &CharacterControllerComponent::speedParameter)
            .Category("Animation").DisplayName("Speed Parameter");
        b.Property("movingParameter", &CharacterControllerComponent::movingParameter)
            .Category("Animation").DisplayName("Moving Parameter");
        b.Property("usePhysics", &CharacterControllerComponent::usePhysics)
            .Category("Physics").DisplayName("Use Physics");
        b.Property("capsuleHeight", &CharacterControllerComponent::capsuleHeight)
            .Category("Physics").DisplayName("Capsule Height").Range(0.1, 5.0);
        b.Property("capsuleRadius", &CharacterControllerComponent::capsuleRadius)
            .Category("Physics").DisplayName("Capsule Radius").Range(0.05, 2.0);
        b.Property("capsuleOffset", &CharacterControllerComponent::capsuleOffset)
            .Category("Physics").DisplayName("Capsule Offset");
        b.Property("stepOffset", &CharacterControllerComponent::stepOffset)
            .Category("Physics").DisplayName("Step Offset").Range(0.0, 2.0);
        b.Property("slopeLimitDeg", &CharacterControllerComponent::slopeLimitDeg)
            .Category("Physics").DisplayName("Slope Limit").Range(0.0, 89.0);
        b.Property("jumpSpeed", &CharacterControllerComponent::jumpSpeed)
            .Category("Physics").DisplayName("Jump Speed").Range(0.0, 20.0);
        b.Property("airControl", &CharacterControllerComponent::airControl)
            .Category("Physics").DisplayName("Air Control").Range(0.0, 1.0);
        return b.Build();
    }();
    return info;
}

template <>
const TypeInfo<StartPositionComponent>& GetTypeInfo<StartPositionComponent>() {
    static const TypeInfo<StartPositionComponent> info = [] {
        TypeBuilder<StartPositionComponent> b("StartPosition");
        b.Property("characterMesh", &StartPositionComponent::characterMesh)
            .Category("Character").DisplayName("Character Mesh");
        b.Property("animationBlueprint", &StartPositionComponent::animationBlueprint)
            .Category("Character").DisplayName("Animation Blueprint");
        b.Property("controllerGraph", &StartPositionComponent::controllerGraph)
            .Category("Character").DisplayName("Controller Graph");
        b.Property("inputAsset", &StartPositionComponent::inputAsset)
            .Category("Character").DisplayName("Input Actions");
        b.Property("defaultActionMap", &StartPositionComponent::defaultActionMap)
            .Category("Character").DisplayName("Default Action Map");
        b.Property("moveSpeed", &StartPositionComponent::moveSpeed)
            .Category("Character").DisplayName("Move Speed").Range(0.0, 30.0);
        b.Property("spawnOnPlay", &StartPositionComponent::spawnOnPlay)
            .Category("Character").DisplayName("Spawn On Play");
        return b.Build();
    }();
    return info;
}

template <>
const TypeInfo<NavMeshBoundsVolumeComponent>& GetTypeInfo<NavMeshBoundsVolumeComponent>() {
    static const TypeInfo<NavMeshBoundsVolumeComponent> info = [] {
        TypeBuilder<NavMeshBoundsVolumeComponent> b("NavMeshBoundsVolume");
        b.Property("boundsExtent", &NavMeshBoundsVolumeComponent::boundsExtent).Category("Navigation").DisplayName("Bounds Extent");
        b.Property("enabled", &NavMeshBoundsVolumeComponent::enabled).Category("Navigation");
        b.Property("buildOnLoad", &NavMeshBoundsVolumeComponent::buildOnLoad).Category("Generation").DisplayName("Build On Load");
        b.Property("autoRebuild", &NavMeshBoundsVolumeComponent::autoRebuild).Category("Generation").DisplayName("Auto Rebuild");
        b.Property("cellSize", &NavMeshBoundsVolumeComponent::cellSize).Category("Generation").Range(0.05, 10.0);
        b.Property("agentRadius", &NavMeshBoundsVolumeComponent::agentRadius).Category("Agent").Range(0.01, 10.0);
        b.Property("agentHeight", &NavMeshBoundsVolumeComponent::agentHeight).Category("Agent").Range(0.01, 20.0);
        b.Property("maxStepHeight", &NavMeshBoundsVolumeComponent::maxStepHeight).Category("Agent").DisplayName("Max Step Height").Range(0.0, 5.0);
        b.Property("maxWalkableSlopeDegrees", &NavMeshBoundsVolumeComponent::maxWalkableSlopeDegrees).Category("Agent").Range(0.0, 89.0);
        b.Property("showBounds", &NavMeshBoundsVolumeComponent::showBounds).Category("Debug");
        b.Property("showNavigationMesh", &NavMeshBoundsVolumeComponent::showNavigationMesh).Category("Debug");
        return b.Build();
    }(); return info;
}

template <>
const TypeInfo<NavigationModifierComponent>& GetTypeInfo<NavigationModifierComponent>() {
    static const TypeInfo<NavigationModifierComponent> info = [] { TypeBuilder<NavigationModifierComponent> b("NavigationModifier");
        b.Property("boundsExtent", &NavigationModifierComponent::boundsExtent).Category("Navigation").DisplayName("Bounds Extent");
        b.Property("enabled", &NavigationModifierComponent::enabled).Category("Navigation");
        b.Property("excludeFromNavigation", &NavigationModifierComponent::excludeFromNavigation).Category("Navigation").DisplayName("Exclude From Navigation");
        b.Property("traversalCostMultiplier", &NavigationModifierComponent::traversalCostMultiplier).Category("Cost").Range(0.01, 100.0);
        b.Property("enteringCost", &NavigationModifierComponent::enteringCost).Category("Cost").Range(0.0, 10000.0); return b.Build(); }(); return info;
}

template <>
const TypeInfo<NavigationObstacleComponent>& GetTypeInfo<NavigationObstacleComponent>() {
    static const TypeInfo<NavigationObstacleComponent> info = [] { TypeBuilder<NavigationObstacleComponent> b("NavigationObstacle");
        b.Property("boundsExtent", &NavigationObstacleComponent::boundsExtent).Category("Obstacle").DisplayName("Bounds Extent");
        b.Property("enabled", &NavigationObstacleComponent::enabled).Category("Obstacle");
        b.Property("dynamicObstacle", &NavigationObstacleComponent::dynamicObstacle).Category("Runtime").DisplayName("Dynamic Obstacle");
        b.Property("carveNavigation", &NavigationObstacleComponent::carveNavigation).Category("Runtime").DisplayName("Carve Navigation");
        b.Property("updateInterval", &NavigationObstacleComponent::updateInterval).Category("Runtime").Range(0.01, 60.0); return b.Build(); }(); return info;
}

template <>
const TypeInfo<NavigationLinkComponent>& GetTypeInfo<NavigationLinkComponent>() {
    static const TypeInfo<NavigationLinkComponent> info = [] { TypeBuilder<NavigationLinkComponent> b("NavigationLink");
        b.Property("startOffset", &NavigationLinkComponent::startOffset).Category("Link").DisplayName("Start Offset");
        b.Property("endOffset", &NavigationLinkComponent::endOffset).Category("Link").DisplayName("End Offset");
        b.Property("enabled", &NavigationLinkComponent::enabled).Category("Link");
        b.Property("bidirectional", &NavigationLinkComponent::bidirectional).Category("Link").DisplayName("Bidirectional");
        b.Property("traversalCost", &NavigationLinkComponent::traversalCost).Category("Link").Range(0.001, 100000.0); return b.Build(); }(); return info;
}

template <>
const TypeInfo<NavigationAgentComponent>& GetTypeInfo<NavigationAgentComponent>() {
    static const TypeInfo<NavigationAgentComponent> info = [] { TypeBuilder<NavigationAgentComponent> b("NavigationAgent");
        b.Property("agentRadius", &NavigationAgentComponent::agentRadius).Category("Agent").Range(0.01, 10.0);
        b.Property("agentHeight", &NavigationAgentComponent::agentHeight).Category("Agent").Range(0.01, 20.0);
        b.Property("maxStepHeight", &NavigationAgentComponent::maxStepHeight).Category("Agent").Range(0.0, 5.0);
        b.Property("maxWalkableSlopeDegrees", &NavigationAgentComponent::maxWalkableSlopeDegrees).Category("Agent").Range(0.0, 89.0);
        b.Property("maxMovementSpeed", &NavigationAgentComponent::maxMovementSpeed).Category("Movement").Range(0.0, 100.0);
        b.Property("acceleration", &NavigationAgentComponent::acceleration).Category("Movement").Range(0.0, 1000.0);
        b.Property("deceleration", &NavigationAgentComponent::deceleration).Category("Movement").Range(0.0, 1000.0);
        b.Property("turnSpeed", &NavigationAgentComponent::turnSpeed).Category("Movement").Range(0.0, 3600.0);
        b.Property("acceptanceRadius", &NavigationAgentComponent::acceptanceRadius).Category("Movement").Range(0.0, 10.0);
        b.Property("allowPartialPath", &NavigationAgentComponent::allowPartialPath).Category("Movement").DisplayName("Allow Partial Path");
        b.Property("autoRepath", &NavigationAgentComponent::autoRepath).Category("Movement").DisplayName("Auto Repath");
        b.Property("repathInterval", &NavigationAgentComponent::repathInterval).Category("Movement").Range(0.01, 60.0);
        b.Property("enableAvoidance", &NavigationAgentComponent::enableAvoidance).Category("Avoidance");
        b.Property("avoidanceRadius", &NavigationAgentComponent::avoidanceRadius).Category("Avoidance").Range(0.0, 20.0);
        b.Property("avoidancePriority", &NavigationAgentComponent::avoidancePriority).Category("Avoidance").Range(0.0, 1.0); return b.Build(); }(); return info;
}

template <>
const TypeInfo<PathFollowingComponent>& GetTypeInfo<PathFollowingComponent>() {
    static const TypeInfo<PathFollowingComponent> info = [] { TypeBuilder<PathFollowingComponent> b("PathFollowing");
        b.Property("paused", &PathFollowingComponent::paused).Category("Path Following");
        b.Property("stuckTimeout", &PathFollowingComponent::stuckTimeout).Category("Path Following").Range(0.1, 120.0); return b.Build(); }(); return info;
}

template <>
const TypeInfo<SkeletonJointComponent>& GetTypeInfo<SkeletonJointComponent>() {
    static const TypeInfo<SkeletonJointComponent> info = [] {
        TypeBuilder<SkeletonJointComponent> b("SkeletonJoint");
        b.Property("skeletonAsset", &SkeletonJointComponent::skeletonAsset)
            .Category("Skeleton")
            .DisplayName("Skeleton Asset");
        b.Property("jointIndex", &SkeletonJointComponent::jointIndex)
            .Category("Skeleton")
            .DisplayName("Joint Index");
        b.Property("overrideAnimation", &SkeletonJointComponent::overrideAnimation)
            .Category("Skeleton")
            .DisplayName("Override Animation")
            .Tooltip("Use this joint's Transform instead of its sampled animation pose.");
        return b.Build();
    }();
    return info;
}

template <>
const TypeInfo<CanvasComponent>& GetTypeInfo<CanvasComponent>() {
    static const TypeInfo<CanvasComponent> info = [] {
        TypeBuilder<CanvasComponent> b("Canvas");
        b.Property("asset", &CanvasComponent::asset)
            .Category("Canvas")
            .DisplayName("Canvas Asset")
            .Tooltip("Virtual path to the .lcanvas asset. Empty keeps an unsaved authoring document.");
        b.Property("renderMode", &CanvasComponent::renderMode)
            .Category("Rendering")
            .DisplayName("Render Mode")
            .Enum({"Screen Space Overlay", "Screen Space Camera", "World Space"});
        b.Property("targetCamera", &CanvasComponent::targetCamera)
            .Category("Rendering")
            .DisplayName("Target Camera");
        b.Property("scaleMode", &CanvasComponent::scaleMode)
            .Category("Rendering")
            .DisplayName("Scale Mode")
            .Enum({"Constant Pixel Size", "Scale With Screen Size", "Constant Physical Size"});
        b.Property("sortOrder", &CanvasComponent::sortOrder).Category("Rendering");
        b.Property("pixelsPerUnit", &CanvasComponent::pixelsPerUnit)
            .Category("Rendering").DisplayName("Pixels Per Unit").Range(0.01, 10000.0);
        b.Property("lifetime", &CanvasComponent::lifetime)
            .Category("Lifecycle")
            .Enum({"Scene", "Owner", "Persistent"});
        b.Property("instantiateOnStart", &CanvasComponent::instantiateOnStart).Category("Lifecycle");
        b.Property("visibleOnStart", &CanvasComponent::visibleOnStart).Category("Lifecycle");
        b.Property("updateWhilePaused", &CanvasComponent::updateWhilePaused).Category("Lifecycle");
        b.Property("inputPolicy", &CanvasComponent::inputPolicy)
            .Category("Input")
            .Enum({"Pass Through", "Receive", "Block Gameplay"});
        return b.Build();
    }();
    return info;
}

template <>
const TypeInfo<XGraphComponent>& GetTypeInfo<XGraphComponent>() {
    static const TypeInfo<XGraphComponent> info = [] {
        TypeBuilder<XGraphComponent> b("XGraph");
        b.Property("graph", &XGraphComponent::graph)
            .Category("Script")
            .DisplayName("XGraph Blueprint")
            .Tooltip("XGraph Blueprint asset virtual path. Empty runs nothing.");
        b.Property("enabled", &XGraphComponent::enabled).Category("Execution");
        b.Property("runOnBeginPlay", &XGraphComponent::runOnBeginPlay)
            .Category("Execution")
            .DisplayName("Run On Begin Play")
            .Tooltip("Fire the graph's BeginPlay entry points when play starts.");
        b.Property("runOnTick", &XGraphComponent::runOnTick)
            .Category("Execution")
            .DisplayName("Run On Tick")
            .Tooltip("Fire the graph's Tick entry points every simulated frame.");
        return b.Build();
    }();
    return info;
}

template <>
const TypeInfo<AudioSourceComponent>& GetTypeInfo<AudioSourceComponent>() {
    static const TypeInfo<AudioSourceComponent> info = [] {
        TypeBuilder<AudioSourceComponent> b("AudioSource");
        b.Property("sound", &AudioSourceComponent::sound)
            .Category("Sound")
            .Tooltip("Sound asset virtual path. Drag a sound here or pick one. Empty = silent.");
        b.Property("bus", &AudioSourceComponent::bus)
            .Category("Sound")
            .DisplayName("Output Bus")
            .Tooltip("Mixer bus this source routes through (Music, SFX, Voice, ...).");
        b.Property("volume", &AudioSourceComponent::volume)
            .Category("Sound")
            .DisplayName("Volume")
            .Range(0.0, 2.0);
        b.Property("pitch", &AudioSourceComponent::pitch).Category("Sound").Range(0.1, 4.0);
        b.Property("loop", &AudioSourceComponent::loop).Category("Sound").DisplayName("Loop");
        b.Property("playOnWake", &AudioSourceComponent::playOnWake)
            .Category("Sound")
            .DisplayName("Play On Wake")
            .Tooltip("Start this sound automatically when play begins.");
        b.Property("stream", &AudioSourceComponent::stream)
            .Category("Sound")
            .DisplayName("Stream From Disk")
            .Tooltip("Stream long files (music/ambience) instead of decoding them into memory.");
        b.Property("fadeInSeconds", &AudioSourceComponent::fadeInSeconds)
            .Category("Sound")
            .DisplayName("Fade In")
            .Range(0.0, 30.0);
        b.Property("priority", &AudioSourceComponent::priority)
            .Category("Sound")
            .Range(-128.0, 127.0)
            .Tooltip("Higher-priority sources survive when the voice limit is reached.");
        b.Property("spatialization", &AudioSourceComponent::spatialization)
            .Category("Spatialization")
            .DisplayName("Mode")
            .Enum({"2D", "3D"});
        b.Property("pan", &AudioSourceComponent::pan)
            .Category("Spatialization")
            .DisplayName("2D Pan")
            .Range(-1.0, 1.0);
        b.Property("attenuationModel", &AudioSourceComponent::attenuationModel)
            .Category("Attenuation")
            .DisplayName("Model")
            .Enum({"None", "Inverse", "Linear", "Exponential"});
        b.Property("minDistance", &AudioSourceComponent::minDistance)
            .Category("Attenuation")
            .DisplayName("Min Distance")
            .Range(0.0, 10000.0);
        b.Property("maxDistance", &AudioSourceComponent::maxDistance)
            .Category("Attenuation")
            .DisplayName("Max Distance")
            .Range(0.0, 100000.0);
        b.Property("attenuationRolloff", &AudioSourceComponent::attenuationRolloff)
            .Category("Attenuation")
            .DisplayName("Rolloff")
            .Range(0.0, 10.0);
        b.Property("dopplerFactor", &AudioSourceComponent::dopplerFactor)
            .Category("Attenuation")
            .DisplayName("Doppler")
            .Range(0.0, 10.0);
        return b.Build();
    }();
    return info;
}

template <>
const TypeInfo<AudioListenerComponent>& GetTypeInfo<AudioListenerComponent>() {
    static const TypeInfo<AudioListenerComponent> info = [] {
        TypeBuilder<AudioListenerComponent> b("AudioListener");
        b.Property("active", &AudioListenerComponent::active)
            .Category("Listener")
            .Tooltip("The point 3D sounds are heard from. Usually on the Camera.");
        return b.Build();
    }();
    return info;
}

template <>
const TypeInfo<CameraComponent>& GetTypeInfo<CameraComponent>() {
    static const TypeInfo<CameraComponent> info = [] {
        TypeBuilder<CameraComponent> b("Camera");
        b.Property("projection", &CameraComponent::projection)
            .Category("Camera")
            .Enum({"Perspective", "Orthographic"});
        b.Property("fovYDegrees", &CameraComponent::fovYDegrees)
            .Category("Camera")
            .Range(10.0, 170.0);
        b.Property("orthoHeight", &CameraComponent::orthoHeight).Category("Camera");
        b.Property("nearZ", &CameraComponent::nearZ).Category("Camera");
        b.Property("farZ", &CameraComponent::farZ).Category("Camera");
        b.Property("primary", &CameraComponent::primary).Category("Camera");
        return b.Build();
    }();
    return info;
}

template <>
const TypeInfo<ControllerComponent>& GetTypeInfo<ControllerComponent>() {
    static const TypeInfo<ControllerComponent> info = [] {
        TypeBuilder<ControllerComponent> b("Controller");
        b.Property("enabled", &ControllerComponent::enabled).Category("Controller");
        b.Property("moveSpeed", &ControllerComponent::moveSpeed)
            .Category("Controller")
            .DisplayName("Move Speed")
            .Range(0.0, 100.0)
            .Tooltip("Movement speed in metres per second.");
        b.Property("sprintMultiplier", &ControllerComponent::sprintMultiplier)
            .Category("Controller")
            .DisplayName("Sprint Multiplier")
            .Range(1.0, 20.0)
            .Tooltip("Speed scale while the Sprint action (Shift) is held.");
        b.Property("lookSensitivity", &ControllerComponent::lookSensitivity)
            .Category("Controller")
            .DisplayName("Look Sensitivity")
            .Range(0.0, 2.0)
            .Tooltip("Degrees of rotation per pixel of mouse motion.");
        b.Property("holdRightMouseToLook", &ControllerComponent::holdRightMouseToLook)
            .Category("Controller")
            .DisplayName("Hold RMB To Look");
        b.Property("invertY", &ControllerComponent::invertY)
            .Category("Controller")
            .DisplayName("Invert Y");
        b.Property("moveOnGroundPlane", &ControllerComponent::moveOnGroundPlane)
            .Category("Controller")
            .DisplayName("Move On Ground Plane")
            .Tooltip("Keep forward/back motion horizontal (ignore pitch).");
        return b.Build();
    }();
    return info;
}

template <>
const TypeInfo<CameraFollowComponent>& GetTypeInfo<CameraFollowComponent>() {
    static const TypeInfo<CameraFollowComponent> info = [] {
        TypeBuilder<CameraFollowComponent> b("CameraFollow");
        b.Property("enabled", &CameraFollowComponent::enabled).Category("Follow");
        b.Property("targetName", &CameraFollowComponent::targetName)
            .Category("Follow")
            .DisplayName("Target Name")
            .Tooltip("The Name of the entity this camera follows.");
        b.Property("offset", &CameraFollowComponent::offset)
            .Category("Follow")
            .DisplayName("Offset")
            .Tooltip("Camera position relative to the target, in metres.");
        b.Property("offsetInTargetSpace", &CameraFollowComponent::offsetInTargetSpace)
            .Category("Follow")
            .DisplayName("Offset In Target Space")
            .Tooltip("Rotate the offset with the target's yaw (stay behind as it turns).");
        b.Property("lookAtTarget", &CameraFollowComponent::lookAtTarget)
            .Category("Follow")
            .DisplayName("Look At Target");
        b.Property("lookAtOffset", &CameraFollowComponent::lookAtOffset)
            .Category("Follow")
            .DisplayName("Look-At Offset")
            .Tooltip("Aim point above the target's origin, in metres.");
        b.Property("positionSmoothing", &CameraFollowComponent::positionSmoothing)
            .Category("Follow")
            .DisplayName("Position Smoothing")
            .Range(0.0, 60.0)
            .Tooltip("Approach rate per second; 0 snaps instantly.");
        return b.Build();
    }();
    return info;
}

template <>
const TypeInfo<LightComponent>& GetTypeInfo<LightComponent>() {
    static const TypeInfo<LightComponent> info = [] {
        TypeBuilder<LightComponent> b("Light");
        b.Property("type", &LightComponent::type)
            .Category("Light")
            .Enum({"Directional", "Point", "Spot", "Tube", "Rect"});
        b.Property("color", &LightComponent::color).Category("Light").Color();
        b.Property("intensity", &LightComponent::intensity)
            .Category("Light")
            .Range(0.0, 100.0);
        b.Property("range", &LightComponent::range).Category("Light");
        b.Property("innerAngleDeg", &LightComponent::innerAngleDeg)
            .Category("Spot")
            .Range(0.0, 90.0);
        b.Property("outerAngleDeg", &LightComponent::outerAngleDeg)
            .Category("Spot")
            .Range(0.0, 90.0);
        // Sun disk (directional)
        b.Property("sunDiskSizeDeg", &LightComponent::sunDiskSizeDeg)
            .Category("Sun")
            .Range(0.1, 15.0);
        b.Property("sunDiskIntensity", &LightComponent::sunDiskIntensity)
            .Category("Sun")
            .Range(0.0, 10.0);
        // Attenuation (point/spot/tube)
        b.Property("attenuationRadius", &LightComponent::attenuationRadius)
            .Category("Attenuation");
        b.Property("attenuationPower", &LightComponent::attenuationPower)
            .Category("Attenuation")
            .Range(0.5, 4.0);
        b.Property("length", &LightComponent::length)
            .Category("Attenuation")
            .Range(0.1, 20.0);
        // Area / Shape (LTC area lights)
        b.Property("sourceRadius", &LightComponent::sourceRadius)
            .Category("Area / Shape")
            .Range(0.0, 10.0);
        b.Property("rectWidth", &LightComponent::rectWidth)
            .Category("Area / Shape")
            .Range(0.0, 50.0);
        b.Property("rectHeight", &LightComponent::rectHeight)
            .Category("Area / Shape")
            .Range(0.0, 50.0);
        b.Property("oneSided", &LightComponent::oneSided).Category("Area / Shape");
        // Shadows
        b.Property("castShadows", &LightComponent::castShadows).Category("Shadows");
        b.Property("shadowMapSize", &LightComponent::shadowMapSize)
            .Category("Shadows")
            .Range(256, 4096);
        b.Property("shadowBias", &LightComponent::shadowBias)
            .Category("Shadows")
            .Range(0.0, 0.05);
        b.Property("normalBias", &LightComponent::normalBias)
            .Category("Shadows")
            .Range(0.0, 1.0);
        b.Property("shadowSoftness", &LightComponent::shadowSoftness)
            .Category("Shadows")
            .Range(0.0, 8.0);
        // Cascaded shadow maps (directional)
        b.Property("cascadeCount", &LightComponent::cascadeCount)
            .Category("Shadows")
            .Range(1, 4);
        b.Property("shadowDistance", &LightComponent::shadowDistance)
            .Category("Shadows");
        b.Property("cascadeSplitLambda", &LightComponent::cascadeSplitLambda)
            .Category("Shadows")
            .Range(0.0, 1.0);
        // Lumenite GI
        b.Property("affectGI", &LightComponent::affectGI)
            .Category("Lumenite GI")
            .DisplayName("Affect GI");
        b.Property("indirectLightingIntensity", &LightComponent::indirectLightingIntensity)
            .Category("Lumenite GI")
            .DisplayName("Indirect Intensity")
            .Range(0.0, 10.0);
        return b.Build();
    }();
    return info;
}

template <>
const TypeInfo<EnvironmentComponent>& GetTypeInfo<EnvironmentComponent>() {
    static const TypeInfo<EnvironmentComponent> info = [] {
        TypeBuilder<EnvironmentComponent> b("Environment");
        // Atmosphere
        b.Property("skyEnabled", &EnvironmentComponent::skyEnabled).Category("Atmosphere");
        b.Property("rayleighScattering", &EnvironmentComponent::rayleighScattering)
            .Category("Atmosphere");
        b.Property("rayleighScaleHeight", &EnvironmentComponent::rayleighScaleHeight)
            .Category("Atmosphere");
        b.Property("mieScattering", &EnvironmentComponent::mieScattering).Category("Atmosphere");
        b.Property("mieAbsorption", &EnvironmentComponent::mieAbsorption).Category("Atmosphere");
        b.Property("mieScaleHeight", &EnvironmentComponent::mieScaleHeight).Category("Atmosphere");
        b.Property("mieAnisotropy", &EnvironmentComponent::mieAnisotropy)
            .Category("Atmosphere")
            .Range(0.0, 1.0);
        b.Property("ozoneScale", &EnvironmentComponent::ozoneScale).Category("Atmosphere");
        // Sky
        b.Property("skyIntensity", &EnvironmentComponent::skyIntensity).Category("Sky");
        b.Property("saturation", &EnvironmentComponent::saturation).Category("Sky");
        b.Property("exposure", &EnvironmentComponent::exposure).Category("Sky");
        b.Property("skyTint", &EnvironmentComponent::skyTint).Category("Sky").Color();
        // Ground & Ambient
        b.Property("groundColor", &EnvironmentComponent::groundColor).Category("Ground").Color();
        b.Property("iblIntensity", &EnvironmentComponent::iblIntensity).Category("Ambient");
        return b.Build();
    }();
    return info;
}

template <>
const TypeInfo<PostProcessComponent>& GetTypeInfo<PostProcessComponent>() {
    static const TypeInfo<PostProcessComponent> info = [] {
        TypeBuilder<PostProcessComponent> b("PostProcess");
        b.Property("enabled", &PostProcessComponent::enabled).Category("General");
        b.Property("priority", &PostProcessComponent::priority).Category("General");
        b.Property("blendRadius", &PostProcessComponent::blendRadius).Category("General");
        b.Property("blendWeight", &PostProcessComponent::blendWeight)
            .Category("General").Range(0.0, 1.0);
        b.Property("materials", &PostProcessComponent::materials).Category("Post Process Materials");
        // Bloom
        b.Property("bloomEnabled", &PostProcessComponent::bloomEnabled).Category("Bloom");
        b.Property("bloomIntensity", &PostProcessComponent::bloomIntensity)
            .Category("Bloom").Range(0.0, 10.0);
        b.Property("bloomThreshold", &PostProcessComponent::bloomThreshold)
            .Category("Bloom").Range(0.0, 10.0);
        b.Property("bloomSoftThreshold", &PostProcessComponent::bloomSoftThreshold)
            .Category("Bloom").Range(0.0, 2.0);
        b.Property("bloomPasses", &PostProcessComponent::bloomPasses)
            .Category("Bloom").Range(3, 7);
        b.Property("bloomTint", &PostProcessComponent::bloomTint).Category("Bloom").Color();
        // Tone Mapping
        b.Property("toneMapper", &PostProcessComponent::toneMapper)
            .Category("ToneMapping")
            .Enum({"ACES", "Reinhard", "AgX", "Linear"});
        b.Property("exposure", &PostProcessComponent::exposure)
            .Category("ToneMapping").Range(0.01, 10.0);
        b.Property("autoExposure", &PostProcessComponent::autoExposure).Category("ToneMapping");
        b.Property("autoExposureSpeed", &PostProcessComponent::autoExposureSpeed)
            .Category("ToneMapping").Range(0.1, 10.0);
        b.Property("whitePoint", &PostProcessComponent::whitePoint)
            .Category("ToneMapping").Range(1.0, 100.0);
        // SSAO
        b.Property("ssaoEnabled", &PostProcessComponent::ssaoEnabled).Category("SSAO");
        b.Property("ssaoRadius", &PostProcessComponent::ssaoRadius)
            .Category("SSAO").Range(1.0, 200.0);
        b.Property("ssaoIntensity", &PostProcessComponent::ssaoIntensity)
            .Category("SSAO").Range(0.0, 5.0);
        b.Property("ssaoSamples", &PostProcessComponent::ssaoSamples)
            .Category("SSAO").Range(4, 64);
        // SSR
        b.Property("ssrEnabled", &PostProcessComponent::ssrEnabled).Category("SSR");
        b.Property("ssrIntensity", &PostProcessComponent::ssrIntensity)
            .Category("SSR").Range(0.0, 2.0);
        b.Property("ssrMaxDistance", &PostProcessComponent::ssrMaxDistance)
            .Category("SSR").Range(10.0, 1000.0);
        // Motion Blur
        b.Property("motionBlurEnabled", &PostProcessComponent::motionBlurEnabled)
            .Category("MotionBlur");
        b.Property("motionBlurAmount", &PostProcessComponent::motionBlurAmount)
            .Category("MotionBlur").Range(0.0, 2.0);
        // DOF
        b.Property("dofMethod", &PostProcessComponent::dofMethod)
            .Category("DOF")
            .Enum({"Off", "Gaussian", "Circle Bokeh"});
        b.Property("dofFocalDistance", &PostProcessComponent::dofFocalDistance)
            .Category("DOF").Range(0.1, 10000.0);
        b.Property("dofScale", &PostProcessComponent::dofScale)
            .Category("DOF").Range(0.0, 5.0);
        // Color Grading
        b.Property("colorGradingEnabled", &PostProcessComponent::colorGradingEnabled)
            .Category("ColorGrading");
        b.Property("colorGradingSaturation", &PostProcessComponent::colorGradingSaturation)
            .Category("ColorGrading").Range(0.0, 3.0);
        b.Property("colorGradingContrast", &PostProcessComponent::colorGradingContrast)
            .Category("ColorGrading").Range(0.0, 3.0);
        b.Property("colorGradingGamma", &PostProcessComponent::colorGradingGamma)
            .Category("ColorGrading").Range(0.1, 5.0);
        b.Property("colorGradingTint", &PostProcessComponent::colorGradingTint)
            .Category("ColorGrading").Color();
        // Vignette
        b.Property("vignetteEnabled", &PostProcessComponent::vignetteEnabled)
            .Category("Vignette");
        b.Property("vignetteIntensity", &PostProcessComponent::vignetteIntensity)
            .Category("Vignette").Range(0.0, 2.0);
        b.Property("vignetteRadius", &PostProcessComponent::vignetteRadius)
            .Category("Vignette").Range(0.0, 1.0);
        // Film Grain
        b.Property("filmGrainEnabled", &PostProcessComponent::filmGrainEnabled)
            .Category("FilmGrain");
        b.Property("filmGrainIntensity", &PostProcessComponent::filmGrainIntensity)
            .Category("FilmGrain").Range(0.0, 2.0);
        // Lumenite GI
        b.Property("lumeniteGIEnabled", &PostProcessComponent::lumeniteGIEnabled)
            .Category("Lumenite GI")
            .DisplayName("Lumenite GI Enabled");
        b.Property("lumeniteIndirectIntensity", &PostProcessComponent::lumeniteIndirectIntensity)
            .Category("Lumenite GI")
            .DisplayName("Indirect Intensity")
            .Range(0.0, 10.0);
        return b.Build();
    }();
    return info;
}

}  // namespace Luma
