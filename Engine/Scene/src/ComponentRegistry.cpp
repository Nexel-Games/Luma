#include "Luma/Scene/ComponentRegistry.h"
#include "Luma/Scene/VolumetricFog.h"
#include "Luma/Scene/Prefab.h"

#include <algorithm>

#include "Luma/Core/Log.h"
#include "Luma/Scene/ComponentReflection.h"

namespace Luma {

namespace {

// Component ids are serialized as JSON object keys and shown in diagnostics;
// keep them to identifier characters so they are unambiguous everywhere.
bool IsValidComponentId(std::string_view id) {
    if (id.empty()) return false;
    for (char c : id) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                        (c >= '0' && c <= '9') || c == '_' || c == '.';
        if (!ok) return false;
    }
    return true;
}

bool Fail(std::string* error, std::string message) {
    LUMA_LOG_ERROR("Components", "{}", message);
    if (error) *error = std::move(message);
    return false;
}

bool Validate(const ComponentDesc& d, std::string* error) {
    if (d.id.empty()) return Fail(error, "component registration rejected: the id is empty");
    if (!IsValidComponentId(d.id)) {
        return Fail(error, "component registration rejected: id '" + d.id +
                               "' may only contain letters, digits, '_' and '.'");
    }
    const std::string who = "component '" + d.id + "'";
    if (d.owner.empty()) {
        return Fail(error, who + " registration rejected: owner is empty (use \"Engine\" or "
                                 "the plugin id)");
    }
    if (!d.add) return Fail(error, who + " registration rejected: missing add callback");
    if (!d.remove) return Fail(error, who + " registration rejected: missing remove callback");
    if (!d.has) return Fail(error, who + " registration rejected: missing has callback");
    if (!d.write) return Fail(error, who + " registration rejected: missing write callback");
    if (!d.read) return Fail(error, who + " registration rejected: missing read callback");
    if (!d.reset) return Fail(error, who + " registration rejected: missing reset callback");
    for (const ComponentVariant& v : d.variants) {
        if (v.displayName.empty() || !v.apply) {
            return Fail(error, who + " registration rejected: every variant needs a display "
                                     "name and an apply callback");
        }
    }
    return true;
}

}  // namespace

ComponentRegistry::ComponentRegistry() : m_alive(std::make_shared<int>(0)) {}

ComponentRegistry::~ComponentRegistry() = default;

RegistrationToken ComponentRegistry::Register(ComponentDesc desc, std::string* error) {
    if (!Validate(desc, error)) return {};
    if (const ComponentDesc* existing = Find(desc.id)) {
        Fail(error, "component '" + desc.id + "' is already registered (by '" +
                        existing->owner + "'); rejected the registration from '" +
                        desc.owner + "'");
        return {};
    }
    if (desc.displayName.empty()) desc.displayName = desc.id;

    const u64 handle = m_nextHandle++;
    Entry entry;
    entry.handle = handle;
    entry.desc = std::make_unique<ComponentDesc>(std::move(desc));
    m_entries.push_back(std::move(entry));
    ++m_revision;
    return RegistrationToken(m_alive, [this, handle] { Unregister(handle); });
}

void ComponentRegistry::Unregister(u64 handle) {
    auto it = std::find_if(m_entries.begin(), m_entries.end(),
                           [handle](const Entry& e) { return e.handle == handle; });
    if (it == m_entries.end()) return;
    m_entries.erase(it);
    ++m_revision;
}

const ComponentDesc* ComponentRegistry::Find(std::string_view id) const {
    for (const Entry& e : m_entries) {
        if (e.desc->id == id) return e.desc.get();
    }
    return nullptr;
}

std::vector<const ComponentDesc*> ComponentRegistry::All() const {
    std::vector<const ComponentDesc*> out;
    out.reserve(m_entries.size());
    for (const Entry& e : m_entries) out.push_back(e.desc.get());
    return out;
}

ComponentRegistry& Components() {
    static ComponentRegistry registry;
    // Constructed after `registry`, so destroyed before it.
    static RegistrationSet builtins = RegisterBuiltinComponents(registry);
    return registry;
}

std::vector<const ComponentDesc*> ComponentsOf(const Scene& scene, Entity entity,
                                               const ComponentRegistry& registry) {
    std::vector<const ComponentDesc*> out;
    if (!scene.IsValid(entity)) return out;
    for (const ComponentDesc* d : registry.All()) {
        if (d->has(scene, entity)) out.push_back(d);
    }
    return out;
}

std::string OutlinerIconFor(const Scene& scene, Entity entity, const ComponentRegistry& registry) {
    std::string icon;
    i32 best = 0;
    bool found = false;
    for (const ComponentDesc* d : ComponentsOf(scene, entity, registry)) {
        if (!d->outlinerIcon) continue;
        std::string candidate = d->outlinerIcon(scene, entity);
        if (candidate.empty()) continue;
        if (!found || d->outlinerPriority > best) {
            icon = std::move(candidate);
            best = d->outlinerPriority;
            found = true;
        }
    }
    return icon;
}

const ComponentDesc* OnePerSceneComponentOf(const Scene& scene, Entity entity,
                                            const ComponentRegistry& registry) {
    for (const ComponentDesc* d : ComponentsOf(scene, entity, registry)) {
        if (d->onePerScene) return d;
    }
    return nullptr;
}

usize ResolveUnresolvedComponents(Scene& scene, const ComponentRegistry& registry) {
    usize resolved = 0;
    entt::registry& reg = scene.Registry();
    std::vector<Entity> emptied;
    for (auto [e, unresolved] : reg.view<UnresolvedComponents>().each()) {
        auto& payloads = unresolved.payloads;
        for (auto it = payloads.begin(); it != payloads.end();) {
            const ComponentDesc* desc = registry.Find(it->id);
            if (!desc) {
                ++it;
                continue;
            }
            desc->read(scene, e, it->payload);
            it = payloads.erase(it);
            ++resolved;
        }
        if (payloads.empty()) emptied.push_back(e);
    }
    for (Entity e : emptied) reg.remove<UnresolvedComponents>(e);
    return resolved;
}

usize UnresolveComponents(Scene& scene, const ComponentDesc& desc) {
    entt::registry& reg = scene.Registry();
    std::vector<Entity> holders;
    for (Entity e : reg.view<entt::entity>()) {
        if (desc.has(scene, e)) holders.push_back(e);
    }
    for (Entity e : holders) {
        UnresolvedComponent preserved;
        preserved.id = desc.id;
        preserved.owner = desc.owner;
        desc.write(scene, e, preserved.payload);
        desc.remove(scene, e);
        auto& unresolved = reg.get_or_emplace<UnresolvedComponents>(e);
        unresolved.Remove(desc.id);
        unresolved.payloads.push_back(std::move(preserved));
    }
    return holders.size();
}

// --- Built-in components ---------------------------------------------------------

namespace {

ComponentDesc EngineComponent(std::string id, std::string displayName, std::string category,
                              std::string icon, std::string tooltip) {
    ComponentDesc d;
    d.id = std::move(id);
    d.displayName = std::move(displayName);
    d.category = std::move(category);
    d.icon = std::move(icon);
    d.tooltip = std::move(tooltip);
    d.owner = "Engine";
    return d;
}

ComponentVariant LightVariant(std::string name, LightType type, std::string tooltip) {
    ComponentVariant v;
    v.displayName = std::move(name);
    v.tooltip = std::move(tooltip);
    v.apply = [type](Scene& scene, Entity e) {
        if (!scene.IsValid(e) || scene.Registry().all_of<LightComponent>(e)) return;
        scene.Registry().emplace<LightComponent>(e).type = type;
    };
    return v;
}

}  // namespace

RegistrationSet RegisterProMeshComponents(ComponentRegistry& registry) {
    RegistrationSet set;
    ComponentDesc proMesh = EngineComponent(
        "ProMesh", "ProMesh", "Rendering", "ActorMesh",
        "A native editable polygon mesh authored with the ProMesh modelling tools.");
    proMesh.owner = "ProMesh";
    proMesh.outlinerPriority = 36;
    proMesh.outlinerIcon = [](const Scene&, Entity) { return "ActorMesh"; };
    proMesh.write = [](const Scene& scene, Entity e, SerialValue& out) {
        const auto& c = scene.Registry().get<ProMeshComponent>(e);
        out = SerialValue::MakeObject();
        out["mesh"] = ProMesh::SerializeEditableMesh(c.mesh);
        if (c.parametric) {
            out["parametric"] = true;
            out["primitiveKind"] = static_cast<i64>(c.primitiveKind);
            out["primitiveParams"] = ProMesh::SerializePrimitiveParams(c.primitiveParams);
        }
        out["showWireframe"] = c.showWireframe;
        out["showVertices"] = c.showVertices;
        out["showFaces"] = c.showFaces;
        out["castShadow"] = c.castShadow;
        out["affectGI"] = c.affectGI;
        out["emissiveGIBoost"] = static_cast<f64>(c.emissiveGIBoost);
        out["sourceAsset"] = c.sourceAsset;
    };
    proMesh.read = [](Scene& scene, Entity e, const SerialValue& in) {
        ProMeshComponent c;
        if (const SerialValue* mesh = in.Find("mesh")) {
            std::string error;
            if (!ProMesh::DeserializeEditableMesh(*mesh, c.mesh, &error)) {
                LUMA_LOG_ERROR("Components", "ProMesh on entity {} could not be read: {}",
                               static_cast<u32>(e), error);
            }
        }
        if (const SerialValue* v = in.Find("parametric")) c.parametric = v->AsBool(false);
        if (const SerialValue* v = in.Find("primitiveKind")) {
            const i64 k = v->AsInt(static_cast<i64>(ProMesh::PrimitiveKind::Empty));
            if (k >= 0 && k < static_cast<i64>(ProMesh::PrimitiveKind::Count))
                c.primitiveKind = static_cast<ProMesh::PrimitiveKind>(k);
        }
        if (const SerialValue* v = in.Find("primitiveParams"))
            ProMesh::DeserializePrimitiveParams(*v, c.primitiveParams);
        if (const SerialValue* v = in.Find("showWireframe")) c.showWireframe = v->AsBool(true);
        if (const SerialValue* v = in.Find("showVertices")) c.showVertices = v->AsBool(true);
        if (const SerialValue* v = in.Find("showFaces")) c.showFaces = v->AsBool(false);
        if (const SerialValue* v = in.Find("castShadow")) c.castShadow = v->AsBool(true);
        if (const SerialValue* v = in.Find("affectGI")) c.affectGI = v->AsBool(true);
        if (const SerialValue* v = in.Find("emissiveGIBoost")) c.emissiveGIBoost = static_cast<f32>(v->AsFloat(1.0));
        if (const SerialValue* v = in.Find("sourceAsset")) c.sourceAsset = v->AsString();
        scene.Registry().emplace_or_replace<ProMeshComponent>(e, std::move(c));
    };
    proMesh.reset = [](Scene& scene, Entity e) {
        if (scene.Registry().all_of<ProMeshComponent>(e)) {
            scene.Registry().replace<ProMeshComponent>(e, ProMeshComponent{});
        }
    };
    set.Add(registry.Register<ProMeshComponent>(std::move(proMesh)));
    return set;
}

RegistrationSet RegisterBuiltinComponents(ComponentRegistry& registry) {
    RegistrationSet set;

    ComponentDesc name = EngineComponent("Name", "Name", "General", "",
                                         "The object's display name in the World Outliner.");
    name.userAddable = false;
    set.Add(registry.Register<NameComponent>(std::move(name)));

    ComponentDesc transform = EngineComponent(
        "Transform", "Transform", "General", "", "Position, rotation and scale in the world.");
    transform.userAddable = false;
    set.Add(registry.Register<TransformComponent>(std::move(transform)));

    ComponentDesc mesh = EngineComponent("MeshRenderer", "Mesh Renderer", "Rendering", "Cube",
                                         "Draws a primitive or mesh asset with a PBR material.");
    mesh.outlinerPriority = 30;
    mesh.outlinerIcon = [](const Scene& scene, Entity e) -> std::string {
        const auto& mr = scene.Registry().get<MeshRendererComponent>(e);
        if (mr.UsesMeshAsset()) return "ActorMesh";
        switch (mr.primitive) {
            case MeshPrimitive::Plane: return "ActorPlane";
            case MeshPrimitive::Sphere: return "ActorSphere";
            case MeshPrimitive::Cylinder: return "ActorCylinder";
            default: return "ActorCube";
        }
    };
    set.Add(registry.Register<MeshRendererComponent>(std::move(mesh)));

    ComponentDesc assetBlend = EngineComponent(
        "LandscapeAssetBlend", "Landscape Asset Blend", "Rendering", "ActorPlane",
        "Blends this mesh into the landscape where it meets the ground (add to a mesh on terrain).");
    set.Add(registry.Register<LandscapeAssetBlendComponent>(std::move(assetBlend)));

    ComponentDesc landscape = EngineComponent(
        "Landscape", "Landscape", "Rendering", "ActorPlane",
        "Editable height-field terrain with sculpting and material layers.");
    landscape.outlinerPriority = 35;
    landscape.outlinerIcon = [](const Scene&, Entity) { return "ActorPlane"; };
    landscape.onePerScene = true;
    set.Add(registry.Register<LandscapeComponent>(std::move(landscape)));

    // ProMesh is registered by the ProMesh plugin (off by default), not here.
    // See RegisterProMeshComponents.

    ComponentDesc animation;
    animation.id = "AnimationPlayer";
    animation.displayName = "Animation Player";
    animation.category = "Rendering";
    animation.tooltip = "Plays a skeletal animation clip on this entity's skeletal mesh.";
    animation.icon = "File";
    animation.owner = "Engine";
    set.Add(registry.Register<AnimationPlayerComponent>(std::move(animation)));

    ComponentDesc animationBlueprint;
    animationBlueprint.id = "AnimationBlueprint";
    animationBlueprint.displayName = "Animation Blueprint";
    animationBlueprint.category = "Animation";
    animationBlueprint.tooltip = "Evaluates an Animation Blueprint on this entity's skeletal mesh.";
    animationBlueprint.icon = "AnimationGraph";
    animationBlueprint.owner = "Engine";
    set.Add(registry.Register<AnimationBlueprintComponent>(std::move(animationBlueprint)));

    ComponentDesc characterController = EngineComponent(
        "CharacterController", "Character Controller", "Animation", "CharacterController",
        "Moves a player-controlled actor and supplies Speed / IsMoving values to its Animation Blueprint.");
    set.Add(registry.Register<CharacterControllerComponent>(std::move(characterController)));

    ComponentDesc startPosition = EngineComponent(
        "StartPosition", "Start Position", "Gameplay", "Skeleton",
        "Spawns the player character (mesh + Animation Blueprint + controller graph + input) "
        "at this actor's transform when Play begins.");
    set.Add(registry.Register<StartPositionComponent>(std::move(startPosition)));

    ComponentDesc navBounds = EngineComponent(
        "NavMeshBoundsVolume", "Nav Mesh Bounds Volume", "Navigation", "Navigation",
        "Defines the world region used to generate navigation data.");
    navBounds.onePerScene = false;
    set.Add(registry.Register<NavMeshBoundsVolumeComponent>(std::move(navBounds)));
    set.Add(registry.Register<NavigationModifierComponent>(EngineComponent(
        "NavigationModifier", "Navigation Modifier", "Navigation", "Navigation",
        "Changes walkability and traversal cost inside this actor's bounds.")));
    set.Add(registry.Register<NavigationObstacleComponent>(EngineComponent(
        "NavigationObstacle", "Navigation Obstacle", "Navigation", "Navigation",
        "Carves an obstacle from generated navigation data.")));
    set.Add(registry.Register<NavigationLinkComponent>(EngineComponent(
        "NavigationLink", "Navigation Link", "Navigation", "Navigation",
        "Connects separated navigation regions for special traversal.")));
    set.Add(registry.Register<NavigationAgentComponent>(EngineComponent(
        "NavigationAgent", "Navigation Agent", "Navigation", "NavAgent",
        "Configures autonomous path queries and movement for this actor.")));
    set.Add(registry.Register<PathFollowingComponent>(EngineComponent(
        "PathFollowing", "Path Following", "Navigation", "Pathfinding",
        "Executes a navigation path through the actor movement system.")));

    ComponentDesc skeletonJoint = EngineComponent(
        "SkeletonJoint", "Skeleton Joint", "Animation", "BoneRig",
        "An imported bind-pose joint. Its Outliner parent relationship mirrors the source rig; playback is driven by the actor's Animation Player.");
    skeletonJoint.userAddable = false;
    skeletonJoint.outlinerPriority = 40;
    skeletonJoint.outlinerIcon = [](const Scene&, Entity) { return "ActorBone"; };
    set.Add(registry.Register<SkeletonJointComponent>(std::move(skeletonJoint)));

    ComponentDesc canvas = EngineComponent(
        "Canvas", "Canvas", "User Interface", "Image",
        "Hosts a Canvas Asset and controls its runtime rendering, input and lifetime.");
    canvas.outlinerPriority = 35;
    canvas.outlinerIcon = [](const Scene&, Entity) { return "Image"; };
    set.Add(registry.Register<CanvasComponent>(std::move(canvas)));

    ComponentDesc xgraph = EngineComponent(
        "XGraph", "XGraph Blueprint", "Scripting", "Script",
        "Runs an XGraph Blueprint (.lxgraph) on this actor: its BeginPlay, Tick and "
        "EndPlay entry points fire while the scene plays.");
    xgraph.outlinerPriority = 25;
    xgraph.outlinerIcon = [](const Scene&, Entity) { return "Script"; };
    set.Add(registry.Register<XGraphComponent>(std::move(xgraph)));

    set.Add(registry.Register<CameraComponent>(
        EngineComponent("Camera", "Camera", "Rendering", "Camera",
                        "A view into the scene. The primary camera drives the game view.")));

    ComponentDesc audioSource = EngineComponent(
        "AudioSource", "Audio Source", "Audio", "Sound",
        "Plays a sound asset from this actor: pick the sound and bus, set volume/pitch/loop, "
        "and whether it plays on wake. 3D sources attenuate with distance from the listener.");
    audioSource.outlinerPriority = 22;
    audioSource.outlinerIcon = [](const Scene&, Entity) { return "Sound"; };
    set.Add(registry.Register<AudioSourceComponent>(std::move(audioSource)));

    ComponentDesc audioListener = EngineComponent(
        "AudioListener", "Audio Listener", "Audio", "Sound",
        "The point 3D sounds are heard from (the world's ears). Usually added to the Camera; "
        "with none present the primary camera is used automatically.");
    audioListener.onePerScene = true;
    set.Add(registry.Register<AudioListenerComponent>(std::move(audioListener)));

    set.Add(registry.Register<ControllerComponent>(EngineComponent(
        "Controller", "Player Controller", "Gameplay", "Camera",
        "Moves this entity from player input during Play (WASD/QE to move, hold "
        "right mouse to look). Attach to a Camera for a first-person view.")));

    set.Add(registry.Register<CameraFollowComponent>(EngineComponent(
        "CameraFollow", "Camera Follow", "Gameplay", "Camera",
        "Makes this Camera follow a target entity by name during Play, with an "
        "offset and optional look-at. Use for third-person and top-down views.")));

    ComponentDesc light = EngineComponent("Light", "Light", "Lighting", "Light",
                                          "A light source: directional, point, spot or tube.");
    light.variants = {
        LightVariant("Directional Light", LightType::Directional,
                     "Infinitely distant sun light; drives the sky and casts cascaded "
                     "shadows."),
        LightVariant("Point Light", LightType::Point,
                     "Emits in all directions with physical inverse-square falloff."),
        LightVariant("Spot Light", LightType::Spot,
                     "A cone of light with inner and outer angles."),
        LightVariant("Tube Light", LightType::Tube, "A linear emitter of a given length."),
    };
    light.outlinerPriority = 20;
    light.outlinerIcon = [](const Scene& scene, Entity e) -> std::string {
        switch (scene.Registry().get<LightComponent>(e).type) {
            case LightType::Point: return "ActorPointLight";
            case LightType::Spot: return "ActorSpotLight";
            case LightType::Tube: return "ActorPointLight";  // no tube glyph in the pack
            default: return "ActorDirLight";
        }
    };
    // Reset keeps the light's type (the type is its identity).
    light.reset = [](Scene& scene, Entity e) {
        if (!scene.Registry().all_of<LightComponent>(e)) return;
        LightComponent fresh;
        fresh.type = scene.Registry().get<LightComponent>(e).type;
        scene.Registry().replace<LightComponent>(e, fresh);
    };
    set.Add(registry.Register<LightComponent>(std::move(light)));

    auto fog = EngineComponent("VolumetricFog", "Volumetric Fog", "Environment", "CategoryEnvironment",
                               "Height fog with shadowed directional light scattering.");
    fog.onePerScene = true;
    set.Add(registry.Register<VolumetricFogComponent>(std::move(fog)));

    ComponentDesc env = EngineComponent(
        "Environment", "Sky & Environment", "Environment", "Sphere",
        "Physically based sky atmosphere and ambient (sky) lighting.");
    env.onePerScene = true;
    env.outlinerPriority = 10;
    env.outlinerIcon = [](const Scene&, Entity) -> std::string { return "CategoryEnvironment"; };
    set.Add(registry.Register<EnvironmentComponent>(std::move(env)));

    set.Add(registry.Register<PostProcessComponent>(
        EngineComponent("PostProcess", "Post Process Volume", "Volumes", "Eye",
                        "Bloom, exposure, tone mapping and other camera effects.")));

    // Prefab instance link (serialized with the scene; not user-addable).
    set.Add(RegisterPrefabLinkComponent(registry));

    return set;
}

}  // namespace Luma
