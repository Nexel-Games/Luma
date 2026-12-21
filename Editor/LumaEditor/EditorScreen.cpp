#include "Luma/XGraph/Graph/XGraphSerializer.h"
#include "Luma/XGraph/Runtime/XGraphSceneSystem.h"
#include "Luma/Asset/AssetTypeRegistry.h"
#include "Luma/Scene/VolumetricFog.h"
#include "Luma/AssetImport/Factories/FactoryCommon.h"
#include "Luma/AssetImport/TranslatorRegistry.h"
#include "EditorScreen.h"

#include "ProMeshPlugin.h"
#include "Luma/AssetImport/ImportMetadata.h"
#include "Luma/Profiling/Profiler.h"
#include "Luma/Serialization/Json.h"
#include "Luma/Material/GraphAssets.h"
#include "Luma/Input/Engine/InputAssetType.h"
#include "Luma/Input/Engine/InputComponent.h"
#include "Luma/Input/Engine/InputSceneSystem.h"
#include "Luma/Input/Asset/InputAssetTemplates.h"
#include "Luma/Input/Serialization/InputAssetSerializer.h"

#include <atomic>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <limits>
#include <map>
#include <memory>
#include <sstream>
#include <utility>

#ifdef _WIN32
#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>
#endif

#include "Luma/AssetImport/ImportSession.h"
#include "Luma/AssetImport/TranslatorRegistry.h"
#include "Luma/AssetImport/SourceWatch.h"
#include "Luma/Jobs/JobSystem.h"
#include "Luma/Tasks/TaskManager.h"
#include "Luma/Asset/LumaMesh.h"
#include "Luma/Asset/LumaMeshFormat.h"
#include "Luma/ProMesh/Picking.h"
#include "Luma/ProMesh/Primitives.h"
#include "Luma/ProMesh/RenderMesh.h"
#include "Luma/Asset/LumaAnimation.h"
#include "Luma/Asset/LumaSkeletalMesh.h"
#include "Luma/Rig/Retarget.h"
#include "Luma/Terrain/TerrainData.h"
#include "Luma/Terrain/TerrainMesh.h"
#include "Luma/Terrain/TerrainBrush.h"
#include "RigRetarget.h"
#include "Luma/Scene/AnimationSystem.h"
#include "Luma/Asset/ThumbnailRenderer.h"
#include "Luma/Mesh/MeshConversion.h"
#include "Luma/RHI/MaterialGpuDesc.h"
#include "Luma/RHI/SceneRenderer.h"
#include "Luma/Audio/AudioPreview.h"
#include "Luma/Audio/AudioApi.h"
#include "Luma/Core/Log.h"
#include "Luma/Input/Runtime/InputState.h"
#include "Luma/Input/Runtime/KeyActionMap.h"
#include "Luma/Math/MathUtils.h"
#include "Luma/CRXSH/Engine/PhysicsFluidColliders.h"
#include "Luma/Platform/Process.h"
#include "Luma/Plugins/PluginManager.h"
#include "Luma/Editor/EditorIcons.h"
#include "Luma/Editor/InspectorDrawers.h"
#include "Luma/Editor/MenuRegistry.h"
#include "Luma/Editor/PanelRegistry.h"
#include "Luma/Editor/SettingsPageRegistry.h"
#include "Luma/Serialization/Json.h"
#include "Luma/Scene/AssetReferences.h"
#include "Luma/Scene/Components.h"
#include "Luma/Scene/AnimationGraph.h"
#include "Luma/Scene/Hierarchy.h"
#include "Luma/Math/Transform.h"
#include "Luma/Editor/Panels/MaterialSlots.h"
#include "Luma/Editor/Panels/StaticMeshSlot.h"
#include "Luma/Material/MaterialFromTextures.h"
#include "Luma/Scene/MaterialMigration.h"
#include "Luma/Scene/Prefab.h"
#include "Luma/Scene/SceneSerializer.h"
#include "Luma/Scene/ComponentRegistry.h"
#include "Luma/Scene/SceneSystems.h"
#include "Luma/Scene/EntityTemplates.h"
#include "Luma/CRXSH/Engine/PhysicsRegistration.h"
#include "Luma/CRXSH/Engine/PhysicsComponents.h"
#include "Luma/CRXSH/Engine/PhysicsDebugDraw.h"
#include "Luma/Waterscape/Actors/WaterActors.h"
#include "Luma/Waterscape/Components/WaterReflection.h"
#include "Luma/Waterscape/System/WaterscapeSystem.h"
#include "Luma/Fluid/Components/FluidReflection.h"
#include "Luma/Fluid/Actors/FluidActors.h"
#include "Luma/Fluid/System/FluidSceneSystem.h"
#include "Luma/Fluid/Plugin/WaterscapePlugin.h"
#include "Luma/Fluid/ShallowWater/ShallowWaterService.h"
#include "Luma/Spline/Spline.h"
#include "Luma/LumeX/Runtime/LumeXRenderGeometry.h"
#include "Luma/Lumenite/Actors/LumeniteActors.h"
#include "Luma/Lumenite/Components/LumeniteReflection.h"
#include "Luma/LumeX/Actors/LumeXActors.h"
#include "Luma/LumeX/Assets/LumeXAssetLoader.h"
#include "Luma/LumeX/Components/LumeXReflection.h"
#include "Luma/LumeX/Settings/LumeXProjectSettings.h"
#include "Luma/LumeX/System/LumeXSceneSystem.h"
#include "Luma/Scene/NavigationSceneSystem.h"
#include "Luma/VFS/VFS.h"
#include "Luma/Packaging/Packaging.h"
#include "Luma/Renderer/DeferredSceneView.h"
#include "Luma/Rendering/Vulkan/VulkanDeferredRenderer.h"
#pragma push_macro("RGB")
#undef RGB  // windows.h macro: Icons.h uses Color::RGB
#include "Luma/Slate/Icons.h"
#pragma pop_macro("RGB")
#include "Luma/Slate/Image.h"
#include "Luma/Asset/ImageDecode.h"
#include "Luma/Asset/LumaTextureFormat.h"
#ifdef LoadImage
#undef LoadImage  // windows.h macro (LoadImageA/W) would rename Slate::LoadImage
#endif

#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable: 4505)
#endif
#include "stb_image_write.h"
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

namespace Luma {
using Slate::Align;
using Slate::Color;
using Slate::Rect;
using Slate::Vec2;

namespace {
// Fluid emitters (inlets) and drains inside a domain, as flow-region
// FluidColliders (kinds Inlet / Drain) for the GPU solver: running water.
void AppendFluidFlowRegions(const Scene& scene, const Math::Vec3& lo, const Math::Vec3& hi,
                            std::vector<FluidCollider>& out) {
    const auto& reg = scene.Registry();
    auto region = [&](Entity e, const Math::Vec3& half, FluidCollider::Kind kind,
                      const Math::Vec3& velocity, f32 rate) {
        const auto& tf = reg.get<const TransformComponent>(e);
        const Math::Vec3& p = tf.position;
        if (p.x < lo.x || p.y < lo.y || p.z < lo.z || p.x > hi.x || p.y > hi.y || p.z > hi.z) return;
        const Math::Mat4 m = tf.Matrix();
        auto axis = [&](int c) {
            return Math::Normalize(Math::Vec3{m.m[c * 4 + 0], m.m[c * 4 + 1], m.m[c * 4 + 2]});
        };
        const Math::Vec3 ax = axis(0), ay = axis(1), az = axis(2);
        FluidCollider c;
        c.centerKind = {p.x, p.y, p.z, static_cast<f32>(kind)};
        c.axisX = {ax.x, ax.y, ax.z, half.x * std::abs(tf.scale.x)};
        c.axisY = {ay.x, ay.y, ay.z, half.y * std::abs(tf.scale.y)};
        c.axisZ = {az.x, az.y, az.z, half.z * std::abs(tf.scale.z)};
        // Inlet velocity is local to the source: it turns with the actor.
        const Math::Vec3 v = ax * velocity.x + ay * velocity.y + az * velocity.z;
        c.velocityRadius = {v.x, v.y, v.z, rate};  // inlet: w = particles/s added
        out.push_back(c);
    };
    for (Entity e : reg.view<const Fluid::FluidEmitterComponent, const TransformComponent>()) {
        const auto& em = reg.get<const Fluid::FluidEmitterComponent>(e);
        if (em.enabled)
            region(e, {em.radius, em.radius, em.radius}, FluidCollider::Inlet, em.initialVelocity,
                   em.emissionRate);
    }
    for (Entity e : reg.view<const Fluid::FluidDrainComponent, const TransformComponent>()) {
        const auto& dr = reg.get<const Fluid::FluidDrainComponent>(e);
        if (dr.enabled) region(e, dr.halfExtents, FluidCollider::Drain, {}, 0.0f);
    }
}

// A component's water-material path member (inspector asset slot).
template <typename T>
struct WaterMaterialMember {
    using Component = T;
    std::string T::*pointer;
};

struct WaterMaterialExtras {
    f32 contactFoamWidth = 0.25f;
    f32 contactFoamStrength = 0.35f;
};

FluidWaterOptics ReadFluidWaterOptics(Material::MaterialLibrary& library, std::string_view path,
                                      WaterMaterialExtras* extras = nullptr) {
    FluidWaterOptics optics;
    if (path.empty()) return optics;
    const Material::GraphMaterial* graph = library.GetGraphMaterial(path);
    const Material::GraphMaterialInstance* instance = nullptr;
    if (!graph) {
        instance = library.GetGraphInstance(path);
        if (instance) graph = library.GetGraphMaterial(instance->parent);
    }
    auto scalar = [&optics, extras](std::string_view name, f32 value) {
        if (extras && name == "Contact Foam Width") extras->contactFoamWidth = std::max(value, 0.0f);
        else if (extras && name == "Contact Foam Strength") extras->contactFoamStrength = std::max(value, 0.0f);
        else if (name == "Shallow Opacity") optics.shallowColor.w = value;
        else if (name == "Deep Opacity") optics.deepColor.w = value;
        else if (name == "Index Of Refraction") optics.absorptionIOR.w = value;
        else if (name == "Water Roughness") optics.scatteringRoughness.w = value;
        else if (name == "Depth Fade Distance") optics.misc.x = value;
        else if (name == "Specular") optics.misc.y = value;
        else if (name == "Grazing Opacity") optics.misc.z = value;
    };
    auto vector = [&optics](std::string_view name, Math::Vec4 value) {
        if (name == "Shallow Color") {
            optics.shallowColor.x = value.x; optics.shallowColor.y = value.y; optics.shallowColor.z = value.z;
        } else if (name == "Deep Color") {
            optics.deepColor.x = value.x; optics.deepColor.y = value.y; optics.deepColor.z = value.z;
        } else if (name == "Absorption") {  // 1/m per channel (Beer-Lambert)
            optics.absorptionIOR.x = std::max(value.x, 0.0f);
            optics.absorptionIOR.y = std::max(value.y, 0.0f);
            optics.absorptionIOR.z = std::max(value.z, 0.0f);
        }
    };
    if (graph) for (const auto& node : graph->graph.Nodes()) {
        if (node.type != "ScalarParameter" && node.type != "VectorParameter") continue;
        const auto name = node.properties.find("name");
        const auto value = node.properties.find("default");
        if (name == node.properties.end() || value == node.properties.end()) continue;
        if (node.type == "ScalarParameter") scalar(name->second.AsString(), static_cast<f32>(value->second.AsFloat()));
        else vector(name->second.AsString(), value->second.AsVec4());
    }
    if (instance) for (const auto& override : instance->overrides) {
        if (override.kind == Material::ParameterOverride::Kind::Scalar) scalar(override.name, override.scalar);
        else if (override.kind == Material::ParameterOverride::Kind::Vector) vector(override.name, override.vector);
    }
    optics.shallowColor.w = std::clamp(optics.shallowColor.w, 0.0f, 1.0f);
    optics.deepColor.w = std::clamp(optics.deepColor.w, 0.0f, 1.0f);
    optics.absorptionIOR.w = std::clamp(optics.absorptionIOR.w, 1.0f, 1.6f);
    optics.scatteringRoughness.w = std::clamp(optics.scatteringRoughness.w, 0.02f, 1.0f);
    return optics;
}

// Engine content (/Engine/...): the mounted Content root's Engine folder,
// else the copy staged next to the executable.
std::filesystem::path EngineContentRoot() {
    auto& vfs = VFS::VFS::Global();
    if (vfs.IsMounted(VFS::Root::Content)) {
        if (auto real = vfs.TryResolve(VFS::Path(VFS::Root::Content, "Engine"))) {
            std::error_code ec;
            if (std::filesystem::is_directory(*real, ec)) return *real;
        }
    }
    return std::filesystem::current_path() / "Content" / "Engine";
}

// Files whose external edits the editor reacts to.
bool IsWatchedAssetFile(const std::filesystem::path& p) {
    static const char* kExtensions[] = {".lmat", ".lmatinst", ".lmesh", ".lskmesh", ".lskeleton",
                                        ".lanim", ".labg", ".lxgraph", ".lprefab", ".png", ".jpg", ".jpeg",
                                        ".tga", ".bmp", ".psd", ".gif"};
    std::string ext = p.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    for (const char* e : kExtensions) {
        if (ext == e) return true;
    }
    return false;
}

}  // namespace

EditorScreen::EditorScreen(const std::filesystem::path& projectFile)
    : m_preferences(m_viewportPanel.Settings(), m_gizmo.Snap(), Editor::Panels::PreferencesPanel::UserFile()) {
    m_panelHost = std::make_unique<Editor::EditorPanelHost>(
        Editor::EditorPanels(), m_dock, [this] { return BuildPanelContext(); });
    m_panelHost->onStateChanged = [this] { SavePanelLayout(); };
    RegisterEditorUi();
    m_inputAssetRegistration = Input::RegisterInputAssetType(
        AssetTypes(), [this](const std::filesystem::path& file) {
            OpenInputMappingEditor(file);
        });
    // Register the Input component so scenes that author it deserialize it.
    m_inputComponentRegistration = Input::RegisterInputComponent(Components());
    std::string err;
    m_project = Project::Load(projectFile, &err);
    if (m_project) {
        m_title = m_project->Name() + " - Luma Editor";
        LUMA_USER_INFO("Project", "Opened project '{}'", m_project->Name());
    } else {
        m_title = "Luma Editor";
        LUMA_USER_ERROR("Project", "Could not open project: {}", err);
    }
    if (m_project) m_assetPaths.SetGameRoot(m_project->AssetsDir());
    m_assetPaths.SetEngineRoot(EngineContentRoot());
    m_materials = std::make_unique<Material::MaterialLibrary>(m_assetPaths);

    LoadPanelLayout();
    if (m_project) {
        // Project Settings pages read their Config/ sections before anything
        // uses them (e.g. Maps & Modes picks the scene to open).
        m_settingsStore = std::make_unique<Editor::Panels::ProjectSettingsStore>(
            Editor::SettingsPages(), m_project->ConfigDir());
        m_settingsStore->LoadAll();
        m_projectSettings.SetStore(m_settingsStore.get());
        m_scenePath = Editor::Panels::EditorStartupScenePath(*m_project, m_mapsAndModes);
    }

    {
        std::vector<std::filesystem::path> pluginRoots;
        auto& vfs = VFS::VFS::Global();
        if (vfs.IsMounted(VFS::Root::Engine)) {
            pluginRoots.push_back(vfs.RootPath(VFS::Root::Engine).parent_path() / "Plugins");
        }
        if (m_project) pluginRoots.push_back(m_project->RootDir() / "Plugins");
        // CRXSH Physics: register its components and the play-mode scene system
        // into the global registries before plugins load (re-assigning releases
        // any previous registration, so this is safe if init runs again). The
        // mesh resolver lets mesh colliders load imported static meshes (.lmesh)
        // by virtual path, for convex-hull and concave triangle-mesh collision.
        auto meshColliderResolver = [this](const std::string& virtualPath,
                                           std::vector<Math::Vec3>& outPositions,
                                           std::vector<u32>& outIndices) -> bool {
            const auto file = m_assetPaths.ToFile(virtualPath, {"lmesh"});
            if (!file) return false;
            std::optional<LumaMeshData> md = LumaMeshIO::ReadMesh(*file);
            if (!md || md->vertices.empty() || md->indices.empty()) return false;
            outPositions.clear();
            outPositions.reserve(md->vertices.size());
            for (const LumaVertex& v : md->vertices) outPositions.push_back(v.position);
            outIndices = md->indices;
            return true;
        };
        m_physicsRegistrations =
            RegisterCrxshPhysics(Math::Vec3{0.0f, -9.81f, 0.0f}, std::move(meshColliderResolver));
        // Spline actors: the component plus its Inspector drawer (place / edit
        // points; the points themselves are dragged in the viewport).
        m_splineRegistrations = Spline::RegisterSplineComponents(Components());
        {
            Editor::InspectorDrawer drawer;
            drawer.componentId = "Spline";
            drawer.owner = "Engine";
            drawer.draw = [this](Editor::InspectorRows& rows) {
                auto* spline = rows.scene.Registry().try_get<Spline::SplineComponent>(rows.entity);
                if (!spline) return;
                const bool placing = m_splinePlacement == rows.entity;
                rows.Note(placing ? "Click in the viewport to add points; Enter or Esc to finish."
                                  : std::to_string(spline->points.size()) + " points. Drag them in the viewport (Ctrl: up / down).",
                          Slate::Color{170, 196, 222, 255});
                const f32 bw = std::max(60.0f, (rows.w - 8.0f) * 0.5f);
                bool changed = false;
                if (placing) {
                    if (rows.ui.Button(rows.Id("insp.Spline.finish"), {rows.x, rows.y + 2.0f, bw, 22.0f}, "Finish"))
                        EndSplinePlacement();
                } else if (rows.ui.Button(rows.Id("insp.Spline.place"), {rows.x, rows.y + 2.0f, bw, 22.0f},
                                          "Place Points")) {
                    BeginSplinePlacement(rows.entity, false);
                }
                if (!spline->points.empty() &&
                    rows.ui.Button(rows.Id("insp.Spline.pop"), {rows.x + bw + 8.0f, rows.y + 2.0f, bw, 22.0f},
                                   "Remove Last Point")) {
                    spline->points.pop_back();
                    changed = true;
                }
                rows.Space(Editor::InspectorRows::kRowStep);
                for (usize i = 0; i < spline->points.size(); ++i)
                    rows.Vec3("Point " + std::to_string(i), "insp.Spline.pt" + std::to_string(i), spline->points[i]);
                if (const auto* desc = Components().Find("Spline")) Editor::DrawReflectedComponent(rows, *desc);
                if (changed && rows.panel.propertyEdit) rows.panel.propertyEdit->changed = true;
            };
            m_splineRegistrations.Add(Editor::InspectorDrawers().Register(std::move(drawer)));
        }
        m_waterscapeRegistrations = Waterscape::RegisterWaterComponents(Components());
        m_waterscapeActorRegistrations = Waterscape::RegisterWaterActorTemplates(EntityTemplates());
        {
            Editor::InspectorDrawer waterDrawer;
            waterDrawer.componentId = "WaterBody";
            waterDrawer.owner = "WaterSystem";
            waterDrawer.draw = [](Editor::InspectorRows& rows) {
                auto* wb = rows.scene.Registry().try_get<Waterscape::WaterBodyComponent>(rows.entity);
                if (!wb) return;
                rows.SubHeading("Rendering");
                Editor::Panels::DrawMaterialAssetSlot(
                    rows, "Surface Material", "insp.water.mat", wb->surfaceMaterial,
                    [scene = &rows.scene, entity = rows.entity](const std::string& path) {
                        if (!scene->IsValid(entity)) return;
                        if (auto* body = scene->Registry().try_get<Waterscape::WaterBodyComponent>(entity)) {
                            body->surfaceMaterial = path;
                        }
                    });
                if (const auto* desc = Components().Find("WaterBody")) {
                    Editor::DrawReflectedComponent(rows, *desc, "surfaceMaterial");
                }
            };
            m_waterscapeRegistrations.Add(Editor::InspectorDrawers().Register(std::move(waterDrawer)));
        }
        m_waterscapeRegistrations.Add(Waterscape::RegisterWaterscapeSystem(SceneSystems()));
        // ProMesh (native polygon modelling) is a compiled-in plugin, off by
        // default; its ProMeshComponent registers and its Tools-menu entry
        // appears only when the project enables it (m_plugins.StartAll below).
        Editor::RegisterProMeshPlugin([this](Plugins::PluginContext& ctx) {
            if (!ctx.Editor()) return;
            Editor::MenuEntryDesc e;
            e.id = "Tools.OpenProMesh";
            e.menu = "Tools";
            e.section = "Modelling";
            e.label = "ProMesh Modelling";
            e.icon = "Cube";
            e.tooltip = "Open the ProMesh polygon modelling workspace.";
            e.shortcut = "Shift+3";
            e.order = 0;
            e.owner = std::string(Editor::kProMeshPluginId);
            e.execute = [this] { OpenProMeshWindow(); };
            e.isEnabled = [this] { return m_project.has_value() && !m_runner.PlayScene(); };
            ctx.Track(Editor::Menus().RegisterEntry(std::move(e)));
        });
        // Waterscape (advanced water: fluid ocean, particle fluid, buoyancy,
        // water interaction) is a compiled-in plugin, off by default; its
        // components, actors, scene system and inspector drawers register
        // when the project enables it (m_plugins.StartAll below).
        Fluid::RegisterWaterscapePlugin([this](Plugins::PluginContext& ctx) {
        // Water material slots (asset picker) for the ocean and fluid domains.
        auto waterMaterialDrawer = [](std::string componentId, auto member) {
            Editor::InspectorDrawer drawer;
            drawer.componentId = componentId;
            drawer.owner = std::string(Fluid::kWaterscapePluginId);
            drawer.draw = [componentId, member](Editor::InspectorRows& rows) {
                using Component = typename decltype(member)::Component;
                auto* c = rows.scene.Registry().try_get<Component>(rows.entity);
                if (!c) return;
                rows.SubHeading("Water");
                Editor::Panels::DrawMaterialAssetSlot(
                    rows, "Water Material", "insp." + componentId + ".mat", c->*(member.pointer),
                    [scene = &rows.scene, entity = rows.entity, member](const std::string& path) {
                        if (!scene->IsValid(entity)) return;
                        if (auto* comp = scene->Registry().try_get<Component>(entity)) comp->*(member.pointer) = path;
                    });
                if (const auto* desc = Components().Find(componentId))
                    Editor::DrawReflectedComponent(rows, *desc, "surfaceMaterial");
            };
            return drawer;
        };
        ctx.Track(Editor::InspectorDrawers().Register(waterMaterialDrawer(
            "FluidOcean", WaterMaterialMember<Fluid::FluidOceanComponent>{&Fluid::FluidOceanComponent::surfaceMaterial})));
        ctx.Track(Editor::InspectorDrawers().Register(waterMaterialDrawer(
            "FluidDomain", WaterMaterialMember<Fluid::FluidDomainComponent>{&Fluid::FluidDomainComponent::surfaceMaterial})));
        // Shallow water: water material, then for a river / lake the spline
        // workflow (Create New River / Lake Body -> click points in the
        // viewport -> Generate Water Body), then the reflected settings.
        {
            Editor::InspectorDrawer drawer;
            drawer.componentId = "FluidShallowWater";
            drawer.owner = std::string(Fluid::kWaterscapePluginId);
            drawer.draw = [this](Editor::InspectorRows& rows) {
                using Fluid::FluidShallowWaterComponent;
                using Fluid::ShallowWaterShape;
                auto& reg = rows.scene.Registry();
                auto* c = reg.try_get<FluidShallowWaterComponent>(rows.entity);
                if (!c) return;
                rows.SubHeading("Water");
                Editor::Panels::DrawMaterialAssetSlot(
                    rows, "Water Material", "insp.FluidShallowWater.mat", c->surfaceMaterial,
                    [scene = &rows.scene, entity = rows.entity](const std::string& path) {
                        if (!scene->IsValid(entity)) return;
                        if (auto* comp = scene->Registry().try_get<FluidShallowWaterComponent>(entity))
                            comp->surfaceMaterial = path;
                    });
                const auto shape = static_cast<ShallowWaterShape>(c->shape);
                if (shape != ShallowWaterShape::Rectangle) {
                    const bool lake = shape == ShallowWaterShape::Lake;
                    const usize minPoints = lake ? 3u : 2u;
                    auto* spline = reg.try_get<Spline::SplineComponent>(rows.entity);
                    const usize count = spline ? spline->points.size() : 0u;
                    const bool placing = m_splinePlacement == rows.entity;
                    rows.SubHeading(lake ? "Lake Body" : "River Body");
                    // Guidance text, wrapped to the panel width.
                    auto note = [&rows](const std::string& text) {
                        const usize perLine = std::max<usize>(24, static_cast<usize>(rows.w / 6.6f));
                        std::string line, word;
                        auto flush = [&] {
                            if (!line.empty()) rows.Note(line, Slate::Color{170, 196, 222, 255});
                            line.clear();
                        };
                        for (usize i = 0; i <= text.size(); ++i) {
                            if (i < text.size() && text[i] != ' ') { word += text[i]; continue; }
                            if (!line.empty() && line.size() + 1 + word.size() > perLine) flush();
                            if (!word.empty()) line += (line.empty() ? "" : " ") + word;
                            word.clear();
                        }
                        flush();
                    };
                    if (placing) {
                        note("Click in the viewport to place " + std::string(lake ? "shoreline" : "river") +
                                      " points (" + std::to_string(count) +
                                      " placed). Enter or Esc to finish, Backspace removes the last point.");
                    } else if (count < minPoints) {
                        note(lake ? "No shoreline yet: Create New Lake Body, then click at least 3 points around the lake."
                                       : "No river yet: Create New River Body, then click points along the river, upstream first.");
                    } else if (!c->generated) {
                        note("Spline ready (" + std::to_string(count) + " points): Generate Water Body.");
                    } else {
                        note("Water body generated (" + std::to_string(count) +
                                      " points). Drag the points in the viewport to reshape it" +
                                      std::string(c->affectLandscape ? " and the landscape." : "."));
                    }
                    bool changed = false;
                    const f32 bw = std::max(60.0f, (rows.w - 8.0f) * 0.5f);
                    auto button = [&](const char* id, f32 column, const char* label) {
                        return rows.ui.Button(rows.Id(id), {rows.x + column * (bw + 8.0f), rows.y + 2.0f, bw, 22.0f},
                                              label);
                    };
                    if (placing) {
                        if (button("insp.FluidShallowWater.finish", 0.0f, "Finish Spline")) EndSplinePlacement();
                        if (count > 0 && button("insp.FluidShallowWater.undoPt", 1.0f, "Remove Last Point")) {
                            spline->points.pop_back();
                            changed = true;
                        }
                    } else {
                        if (button("insp.FluidShallowWater.create", 0.0f,
                                   lake ? "Create New Lake Body" : "Create New River Body")) {
                            c->generated = false;  // the old shape (and its landscape edit) goes away
                            BeginSplinePlacement(rows.entity, true);
                            if (auto* sp = reg.try_get<Spline::SplineComponent>(rows.entity)) sp->closed = lake;
                            changed = true;
                        }
                        if (count > 0 && button("insp.FluidShallowWater.addPts", 1.0f, "Add Points"))
                            BeginSplinePlacement(rows.entity, false);
                    }
                    rows.Space(Editor::InspectorRows::kRowStep);
                    c = reg.try_get<FluidShallowWaterComponent>(rows.entity);
                    spline = reg.try_get<Spline::SplineComponent>(rows.entity);
                    const usize now = spline ? spline->points.size() : 0u;
                    if (c && !placing && now >= minPoints) {
                        if (!c->generated) {
                            if (button("insp.FluidShallowWater.generate", 0.0f, "Generate Water Body")) {
                                c->generated = true;
                                changed = true;
                                LUMA_USER_INFO("Waterscape", "Generated the {} water body", lake ? "lake" : "river");
                            }
                        } else if (button("insp.FluidShallowWater.remove", 0.0f, "Remove Water Body")) {
                            c->generated = false;  // also restores the landscape it shaped
                            changed = true;
                        }
                        if (!lake && button("insp.FluidShallowWater.reverse", 1.0f, "Reverse Flow")) {
                            std::reverse(spline->points.begin(), spline->points.end());
                            changed = true;
                        }
                        rows.Space(Editor::InspectorRows::kRowStep);
                        if (c->generated && button("insp.FluidShallowWater.regen", 0.0f, "Regenerate Water")) {
                            ++c->regenerate;  // the river runs again from its source
                            changed = true;
                        }
                        if (c->generated) rows.Space(Editor::InspectorRows::kRowStep);
                    }
                    if (changed && rows.panel.propertyEdit) rows.panel.propertyEdit->changed = true;
                }
                if (const auto* desc = Components().Find("FluidShallowWater"))
                    Editor::DrawReflectedComponent(rows, *desc, "surfaceMaterial");
            };
            ctx.Track(Editor::InspectorDrawers().Register(std::move(drawer)));
        }
        });
        m_lumeniteRegistrations = Lumenite::RegisterLumeniteComponents(Components());
        m_lumeniteActorRegistrations = Lumenite::RegisterLumeniteActorTemplates(EntityTemplates());
        m_lumeniteRegistrations.Add(Lumenite::RegisterLumeniteSystem(SceneSystems()));
        m_lumeXRegistrations = LumeX::RegisterLumeXComponents(Components());
        m_lumeXActorRegistrations = LumeX::RegisterLumeXActorTemplates(EntityTemplates());
        m_lumeXRegistrations.Add(LumeX::RegisterLumeXSystem(SceneSystems()));
        // Components reference effects by virtual path ("/Game/VFX/FX_Fire.lumex").
        LumeX::SetLumeXAssetResolver([this](std::string_view reference)
                                         -> std::optional<std::filesystem::path> {
            std::string_view v = reference;
            for (std::string_view ext : {std::string_view{".lumex"}, std::string_view{".lmuex"}})
                if (v.size() > ext.size() && v.substr(v.size() - ext.size()) == ext)
                    v.remove_suffix(ext.size());
            return m_assetPaths.ToFile(v, {"lumex", "lmuex"});
        });

        // XGraph: play-mode host that loads, compiles and drives every actor's
        // XGraph Blueprint (BeginPlay / Tick / EndPlay entry points).
        {
            XGraph::XGraphSystemServices xgraphServices;
            xgraphServices.resolveGraph = [this](std::string_view virtualPath) {
                return m_assetPaths.ToFile(virtualPath, {"lxgraph"});
            };
            xgraphServices.configureApi = [this](API::ApiContext& api) {
                api.SetAssetRegistry(&m_assetRegistry);
                api.SetProject(m_project ? &*m_project : nullptr);
                if (m_materials) api.SetMaterialLibrary(m_materials.get());
                if (m_jobs) api.SetJobSystem(m_jobs);
            };
            m_xgraphRegistrations.Add(
                XGraph::RegisterXGraphSystem(SceneSystems(), std::move(xgraphServices)));
        }

        // Animation Blueprint: the engine-side ISceneSystem that compiles each
        // actor's ABP, feeds Speed/IsMoving from its CharacterController, and
        // writes the pose override — the same code a standalone build runs. The
        // editor registers it for Play and keeps an identically-wired instance
        // for the editing-time viewport preview (UpdateAnimationBlueprintPreviews).
        {
            auto makeServices = [this] {
                AnimationBlueprintSystemServices s;
                s.resolveSkeletalMesh = [this](std::string_view p) { return m_assetPaths.ToFile(p, {"lskmesh"}); };
                s.resolveBlueprint = [this](std::string_view p) { return m_assetPaths.ToFile(p, {"labg"}); };
                s.resolveAnimation = [this](std::string_view p) { return m_assetPaths.ToFile(p, {"lanim"}); };
                s.resolveSkeletonAsset =
                    [this](const AssetId& id) -> std::optional<std::filesystem::path> {
                    const AssetData* asset = m_assetRegistry.LookupByMetadataGuid(id);
                    if (asset == nullptr) asset = m_assetRegistry.Lookup(id);
                    if (asset == nullptr) return std::nullopt;
                    return asset->packagePath;
                };
                return s;
            };
            m_animationBlueprintRegistrations.Add(
                RegisterAnimationBlueprintSystem(SceneSystems(), makeServices()));
            m_animationBlueprintPreview = std::make_unique<AnimationBlueprintSystem>(makeServices());
        }

        // Native Input play-mode system: loads each entity's .linput, evaluates it
        // from the real devices during Play, and publishes actions for the XGraph
        // input nodes — the same engine code the standalone runtime uses.
        {
            Input::InputSceneSystemServices inputServices;
            inputServices.resolveInputAsset = [this](std::string_view p) {
                return m_assetPaths.ToFile(p, {"linput"});
            };
            m_inputRegistrations.Add(
                Input::RegisterInputSceneSystem(SceneSystems(), std::move(inputServices)));
        }

        // Native Audio play-mode system: starts Play-On-Wake AudioSources, follows
        // source/listener transforms for 3D spatialization + doppler, applies the
        // project mixer, and stops every voice on Stop — the same engine code the
        // standalone runtime uses. The engine degrades gracefully with no device.
        {
            Audio::AudioSceneSystemServices audioServices;
            audioServices.engine = EnsureAudioEngine();
            audioServices.resolveSound = [this](std::string_view p)
                -> std::optional<std::filesystem::path> {
                return m_assetPaths.ToFile(p, {"wav", "ogg", "mp3", "flac", "laudio"});
            };
            audioServices.resolveMixer = [this](std::string_view p)
                -> std::optional<std::filesystem::path> {
                return m_assetPaths.ToFile(p, {"lmix"});
            };
            m_audioRegistrations.Add(
                Audio::RegisterAudioSceneSystem(SceneSystems(), std::move(audioServices)));
        }

        Plugins::PluginHostServices host;
        host.components = &Components();
        host.sceneSystems = &SceneSystems();
        host.assetTypes = &AssetTypes();
        host.assetFactories = &Import::AssetFactories();
        host.translators = &Import::Translators();
        host.hasEditor = true;
        host.editor.menus = &Editor::Menus();
        host.editor.panels = &Editor::EditorPanels();
        host.editor.settingsPages = &Editor::SettingsPages();
        host.editor.inspectorDrawers = &Editor::InspectorDrawers();
        host.editor.images = &Editor::EditorImages();
        host.editor.openPanel = [this](std::string_view id) {
            if (m_panelHost) m_panelHost->Open(std::string(id));
        };
        host.editor.openWindow = [this](std::string_view id) {
            if (id == "rigbuilder") OpenRigBuilder();
        };
        m_plugins.SetHostServices(host);
        m_plugins.Discover(pluginRoots);
        m_plugins.ApplyProject(m_project ? &*m_project : nullptr);
        std::filesystem::path templates;
        std::filesystem::path enginePlugins;
        if (vfs.IsMounted(VFS::Root::Engine)) {
            templates = vfs.RootPath(VFS::Root::Engine) / "Plugins" / "Templates";
            enginePlugins = vfs.RootPath(VFS::Root::Engine).parent_path() / "Plugins";
        }
        std::filesystem::path projectPlugins;
        if (m_project) projectPlugins = m_project->RootDir() / "Plugins";
        m_pluginsWindow.SetFolders(std::move(templates), std::move(enginePlugins),
                                   std::move(projectPlugins));
        m_plugins.MountContentAndConfig(&m_assetPaths, nullptr);
        m_plugins.StartAll(Plugins::PluginHostKind::Editor);
        m_modules.SetHostServices(host);
        m_modules.SetTarget(Plugins::PluginTarget::Editor);
        m_modules.SetActivePlugins(m_plugins.LoadableDescriptors());
        m_modules.LoadAllPhases();
        m_plugins.ApplyModuleStatuses(m_modules);
        if (m_settingsStore) {
            for (const auto& status : m_plugins.Statuses()) {
                if (const SerialValue* defaults = m_plugins.PluginDefaultConfig(status.manifest.id)) {
                    m_settingsStore->SetPluginDefaultConfig(status.manifest.id, *defaults);
                }
            }
            m_settingsStore->LoadNewPages();
        }
        for (const auto& status : m_plugins.Statuses()) {
            LUMA_LOG_INFO("Plugins", "{}: {} (compiledIn={}, enabled={})",
                          status.manifest.id, Plugins::ToString(status.state),
                          status.compiledIn, status.enabledInProject);
        }
    }

    if (!LoadScene()) {
        EnsureAutoCreatedEntities(ActiveScene());
        // New projects already declare a startup scene path. Materialize the
        // default environment scene on first open so the editor and runtime
        // operate on the same persisted scene instead of an in-memory fallback.
        SaveScene();
    }
    // Navigation preview data is derived, never serialized. Build it after the
    // authoring scene has finished loading so Viewport > Show > Navigation can
    // render immediately without requiring a Play session.
    BuildNavigationPreview(m_authoringScene);
    // Track the scene opened at startup so it appears under File > Open Recent.
    if (m_project && !m_scenePath.empty()) RegisterRecentScene(m_scenePath);

    // Wire the content browser to an asset registry rooted at the project's
    // Assets/ folder (source assets live directly at the project root, not in
    // a Content/ subdirectory). The panel reads from this; the registry is
    // owned here so we can call Scan() on file-watcher events.
    if (m_project) {
        auto contentRoot = m_project->AssetsDir();
        std::error_code ec;
        if (std::filesystem::exists(contentRoot, ec)) {
            m_assetRegistry.AddRoot(contentRoot);
        }
        m_plugins.MountContentAndConfig(&m_assetPaths, &m_assetRegistry);
        if (!m_assetRegistry.Roots().empty()) {
            m_assetRegistry.Scan();
            LUMA_LOG_INFO("Editor", "content roots: {} ({} entries)",
                          m_assetRegistry.Roots().size(), m_assetRegistry.Size());
        }
        m_contentBrowser.SetRegistry(&m_assetRegistry);

        // Route the thumbnail cache to <project>/Intermediate/Thumbnails so
        // thumbnails live in the project's scratch area, not inside Assets/.
        ThumbnailManager::Get().SetProjectRoot(m_project->RootDir());
        ThumbnailManager::Get().SetRegistry(&m_assetRegistry);
        RefreshAssetWatches();
    }
}

EditorScreen::~EditorScreen() {
    LumeX::SetLumeXAssetResolver({});
    m_canvasFonts.reset();
    if (m_renderer)
        for (const auto& entry : m_canvasTextures)
            if (entry.second) m_renderer->DestroyTexture(entry.second);
    StopPlay();
    // EnTT pools may own deleters instantiated inside a plugin DLL. Emptying
    // the entities leaves the pools alive, so release the registry itself.
    m_authoringScene.Registry() = entt::registry{};
    m_modules.ShutdownAll();
    m_plugins.ShutdownAll();
    m_preferences.SaveChanges();
    // Unsaved Project Settings edits are written on the way out.
    if (m_projectSettings.IsOpen()) m_projectSettings.Close();
    if (m_settingsStore) m_settingsStore->SaveAll();
    // Unregister before the members the registrations point at go away.
    m_inputAssetRegistration.Reset();
    m_uiRegistrations.Reset();
    // The thumbnail manager outlives the editor; drop the callback into it.
    ThumbnailManager::Get().SetRenderCallback({});
}

void EditorScreen::SetRenderer(Luma::Renderer* renderer) {
    if (m_renderer != renderer) {
        m_canvasFonts.reset();
        if (m_renderer)
            for (const auto& entry : m_canvasTextures)
                if (entry.second) m_renderer->DestroyTexture(entry.second);
        m_canvasTextures.clear();
    }
    m_renderer = renderer;
    auto* sceneRenderer = renderer ? static_cast<Rendering::VulkanDeferredRenderer*>(
                                         renderer->GetVulkanDeferredRenderer()) : nullptr;
    Lumenite::LumeniteSystem::SetHardwareRayTracingSupported(
        sceneRenderer && sceneRenderer->HardwareRayTracingAvailable(),
        sceneRenderer ? sceneRenderer->HardwareRayTracingStatus() : std::string{});
    m_contentBrowser.SetRenderer(renderer);
    auto* previewRenderer = renderer ? static_cast<Rendering::VulkanDeferredRenderer*>(
                                           renderer->GetVulkanMaterialDeferredRenderer())
                                     : nullptr;
    if (!previewRenderer) {
        m_preview.reset();
        m_characterPreview.reset();
        ThumbnailManager::Get().SetRenderCallback({});
        return;
    }
    m_preview = std::make_unique<MaterialPreview>(*previewRenderer, *m_materials);
    m_preview->SetAssetRegistry(&m_assetRegistry);
    // The Rig Builder renders into its own preview scene (its own actor + render
    // state), keyed separately, so it is a distinct viewport from the one above.
    m_characterPreview = std::make_unique<MaterialPreview>(*previewRenderer, *m_materials);
    m_characterPreview->SetAssetRegistry(&m_assetRegistry);
    // Material and mesh thumbnails render on the GPU through the preview
    // scene, so they match the viewport (square captures).
    ThumbnailManager::Get().SetRenderCallback(
        [this](AssetType type, const std::filesystem::path& path, u32 width, u32 height,
               std::vector<u8>& rgba) {
            if (!m_preview || width != height) return false;
            LUMA_PROFILE_SCOPE("Thumbnail GPU Render");
            if (type == AssetType::Material) {
                const auto virtualPath = m_assetPaths.ToVirtual(path);
                return virtualPath && m_preview->CaptureMaterial(*virtualPath, width, rgba);
            }
            if (type == AssetType::Mesh) {
                const auto virtualPath = m_assetPaths.ToVirtual(path);
                return virtualPath && m_preview->CaptureMesh(*virtualPath, width, rgba);
            }
            if (type == AssetType::SkeletalMesh) {
                const auto virtualPath = m_assetPaths.ToVirtual(path);
                return virtualPath && m_preview->CaptureMesh(*virtualPath, width, rgba);
            }
            if (type == AssetType::Skeleton) {
                const AssetData* skeleton = m_assetRegistry.LookupByPath(path);
                if (!skeleton) return false;
                if (!m_skeletonPreviewMeshIndexBuilt) RebuildSkeletonPreviewMeshIndex();
                const auto matches = m_skeletonPreviewMeshesByAsset.find(ToString(skeleton->id));
                return matches != m_skeletonPreviewMeshesByAsset.end() && !matches->second.empty() &&
                       m_preview->CaptureSkeleton(matches->second.front(), path, width, rgba);
            }
            return false;
        });
}

void EditorScreen::RebuildSkeletonPreviewMeshIndex() {
    m_skeletonPreviewMeshesByAsset.clear();
    for (const AssetData* mesh : m_assetRegistry.FilterByType(AssetType::SkeletalMesh)) {
        if (!mesh) continue;
        const auto skinned = LumaSkinnedMeshIO::ReadSkinnedMesh(mesh->packagePath);
        const auto meshPath = m_assetPaths.ToVirtual(mesh->packagePath);
        const AssetData* skeleton = skinned
            ? m_assetRegistry.LookupByMetadataGuid(skinned->skin.skeletonAsset)
            : nullptr;
        if (!skeleton && skinned)
            skeleton = m_assetRegistry.Lookup(skinned->skin.skeletonAsset);
        if (skeleton && meshPath)
            m_skeletonPreviewMeshesByAsset[ToString(skeleton->id)].push_back(*meshPath);
    }
    m_skeletonPreviewMeshIndexBuilt = true;
}

bool EditorScreen::LoadScene() {
    if (!m_project) return false;
    const std::filesystem::path path = m_scenePath;
    std::error_code ec;
    if (path.empty() || !std::filesystem::exists(path, ec)) return false;
    std::string err;
    LegacyMaterialList legacy;
    if (!SceneSerializer::LoadFromFile(ActiveScene(), path, &err, &legacy)) {
        LUMA_USER_ERROR("Scene", "Failed to load scene '{}': {}", ProjectRelative(path),
                       err);
        return false;
    }
    m_selected = kNullEntity;
    m_selection.clear();
    m_waterLandscape.clear();  // keyed by entity: belongs to the old scene
    m_splinePlacement = kNullEntity;
    m_history.Clear();  // closures captured entities/heights of the old scene
    m_landscapeEditCapturing = false;
    ShowAllActors();
    m_outlinerPanel.ClearSelection();
    m_inspectorPanel.ClosePopups();
    // Scene setup: every auto-created template (e.g. the sky) the scene lacks.
    EnsureAutoCreatedEntities(ActiveScene());
    // Landscapes made before the Terrain Collider existed get one, so objects
    // collide with every landscape (disable it on the component if unwanted).
    for (Entity e : ActiveScene().Registry().view<LandscapeComponent>())
        if (!ActiveScene().Registry().all_of<TerrainColliderComponent>(e))
            ActiveScene().Registry().emplace<TerrainColliderComponent>(e);
    LUMA_USER_INFO("Scene", "Loaded scene '{}'", ProjectRelative(path));
    ReportMissingComponentPlugins();
    // Version-1 scenes carried a color per mesh; move those onto material
    // assets (in memory until the scene is saved).
    if (!legacy.empty()) MigrateLegacyMaterials(ActiveScene(), legacy, *m_materials);
    SyncScenePrefabs();
    if (!m_runner.PlayScene()) BuildNavigationPreview(m_authoringScene);
    return true;
}

bool EditorScreen::SaveMaterialAssets() {
    bool ok = true;
    for (const auto& editor : m_inputEditors) {
        if (!editor->IsDirty()) continue;
        std::string error;
        if (!editor->Save(&error)) {
            LUMA_USER_ERROR("Input", "Failed to save '{}': {}", editor->AssetPath().string(), error);
            ok = false;
        }
    }
    for (const auto& editor : m_canvasEditors) {
        if (!editor->IsDirty()) continue;
        std::string error;
        if (!editor->Save(&error)) {
            LUMA_USER_ERROR("Canvas", "Failed to save '{}': {}", editor->AssetPath().string(), error);
            ok = false;
        }
    }
    for (const auto& editor : m_animationBlueprintEditors) {
        if (!editor->IsDirty()) continue;
        std::string err;
        if (!editor->Save(&err)) {
            LUMA_USER_ERROR("Animation", "Failed to save '{}': {}", editor->AssetPath(), err);
            ok = false;
        }
    }
    for (const std::string& path : m_materials->DirtyAssets()) {
        std::string err;
        if (m_materials->Save(path, &err)) {
            LUMA_USER_INFO("Materials", "Saved '{}'", path);
        } else {
            LUMA_USER_ERROR("Materials", "Failed to save '{}': {}", path, err);
            ok = false;
        }
    }
    return ok;
}

bool EditorScreen::CapturePreview(const std::string& materialPath,
                                  const std::filesystem::path& png, u32 size) {
    return m_preview && m_preview->Capture(materialPath, png, size);
}

bool EditorScreen::SelectEntityByName(const std::string& name) {
    auto view = ActiveScene().Registry().view<const NameComponent>();
    for (Entity e : view) {
        if (view.get<const NameComponent>(e).name == name) {
            SelectOnly(e);
            return true;
        }
    }
    return false;
}

std::vector<std::string> EditorScreen::UnsavedAssets() const {
    std::vector<std::string> unsaved = m_materials ? m_materials->DirtyAssets() : std::vector<std::string>{};
    for (const auto& editor : m_inputEditors)
        if (editor->IsDirty()) unsaved.push_back(editor->AssetPath().string());
    for (const auto& editor : m_animationBlueprintEditors)
        if (editor->IsDirty()) unsaved.push_back(editor->AssetPath());
    for (const auto& editor : m_canvasEditors)
        if (editor->IsDirty()) unsaved.push_back(editor->AssetPath().string());
    return unsaved;
}

void EditorScreen::RequestRelaunch() {
    m_relaunch = true;
    RequestClose();
}

void EditorScreen::RequestClose() {
    StopPlay();
    if (UnsavedAssets().empty()) {
        m_closeConfirmed = true;
    } else {
        m_closeRequested = true;
    }
}

void EditorScreen::DrawClosePrompt(Slate::Context& ui) {
    if (!m_closeRequested) return;
    const std::vector<std::string> unsaved = UnsavedAssets();
    if (unsaved.empty()) {
        m_closeRequested = false;
        m_closeConfirmed = true;
        return;
    }
    const u64 id = Slate::Context::ID("editor.unsaved");
    Slate::Theme& t = ui.theme();
    constexpr usize kListed = 6;
    const usize listed = std::min(unsaved.size(), kListed);
    const f32 lineH = 20.0f;
    const f32 height = 150.0f + lineH * static_cast<f32>(listed + (unsaved.size() > kListed));
    const Rect content = ui.BeginModal(id, "Unsaved Changes", {520.0f, height});
    f32 y = content.y;
    ui.Label({content.x, y}, "These assets have unsaved changes:", Color::RGBA(255, 255, 255, 255));
    y += lineH + 6.0f;
    for (usize i = 0; i < listed; ++i) {
        ui.Label({content.x + 12.0f, y}, unsaved[i], t.textDim);
        y += lineH;
    }
    if (unsaved.size() > kListed) {
        ui.Label({content.x + 12.0f, y},
                 "and " + std::to_string(unsaved.size() - kListed) + " more", t.textDim);
    }
    const f32 bw = 104.0f, bh = Slate::Context::kModalButtonH, gap = 8.0f;
    const f32 by = content.Bottom() + t.space.lg + (Slate::Context::kModalFooterH - bh) * 0.5f;
    const Rect saveRect{content.Right() - bw, by, bw, bh};
    const Rect discardRect{saveRect.x - bw - gap, by, bw, bh};
    const Rect cancelRect{discardRect.x - bw - gap, by, bw, bh};
    if (ui.PrimaryButton(id ^ 0x5A5Eull, saveRect, "Save All")) {
        m_closeRequested = false;
        // Stay open when something failed to save (the errors are logged).
        m_closeConfirmed = SaveMaterialAssets();
        ui.CloseModal();
    } else if (ui.Button(id ^ 0xD15Cull, discardRect, "Don't Save")) {
        m_closeRequested = false;
        m_closeConfirmed = true;
        ui.CloseModal();
    } else if (ui.Button(id ^ 0xCA9Cull, cancelRect, "Cancel") || ui.ModalDismissed(id)) {
        m_closeRequested = false;
        m_relaunch = false;
        ui.CloseModal();
    }
    ui.EndModal();
}

void EditorScreen::LoadPackagingDefaults() {
    // Defaults; overlaid by Config/Packaging.json -> "Project.Packaging" when the
    // Project Settings "Packaging" page has written it. Best-effort.
    m_packageConfig = "Development";
    m_packageCookAllScenes = true;
    m_packageIncludedScenes.clear();
    if (!m_project) return;

    const std::filesystem::path file = m_project->ConfigDir() / "Packaging.json";
    std::ifstream in(file, std::ios::binary);
    if (!in) return;
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    auto doc = ParseJson(text);
    if (!doc) return;
    const SerialValue* section = doc->Find("Project.Packaging");
    if (!section) return;
    if (const SerialValue* v = section->Find("outputDir")) {
        std::string dir = v->AsString();
        if (!dir.empty()) m_packageOutputDir = dir;
    }
    if (const SerialValue* v = section->Find("configName")) {
        std::string cfg = v->AsString();
        if (!cfg.empty()) m_packageConfig = cfg;
    }
    if (const SerialValue* v = section->Find("cookAllScenes")) m_packageCookAllScenes = v->AsBool(true);
    if (const SerialValue* v = section->Find("includedScenes"); v && v->IsArray()) {
        for (const SerialValue& s : v->Elements())
            if (s.IsString()) m_packageIncludedScenes.push_back(s.AsString());
    }
}

void EditorScreen::PackageProjectNow() {
    if (!m_project) {
        m_packageStatus = "No project is open.";
        m_packageOk = false;
        return;
    }
    if (m_packageOutputDir.empty()) {
        m_packageStatus = "Choose an output folder first.";
        m_packageOk = false;
        return;
    }

    Packaging::PackageOptions opts;
    opts.projectFile = m_project->ProjectFile();
    opts.outputDir = std::filesystem::path(m_packageOutputDir);
    opts.configName = m_packageConfig;
    opts.cookAllScenes = m_packageCookAllScenes;
    opts.includedScenes = m_packageIncludedScenes;
    opts.runtimeExe = Luma::ExecutablePath().parent_path() / "LumaEngine.exe";
    opts.engineRoot = VFS::DetectEngineRoot();
    opts.enabledPlugins = m_plugins.LoadableDescriptors();

    std::string err;
    Packaging::PackageResult result;
    if (Packaging::PackageProject(*m_project, opts, &result, &err)) {
        m_packageOk = true;
        m_packageStatus = "Packaged " + std::to_string(result.fileCount) + " files (" +
                          std::to_string(result.totalBytes / 1024) + " KiB) to " +
                          result.outputDir.string();
        LUMA_USER_INFO("Package", "{}", m_packageStatus);
    } else {
        m_packageOk = false;
        m_packageStatus = "Failed: " + err;
        LUMA_USER_ERROR("Package", "packaging failed: {}", err);
    }
}

void EditorScreen::DrawPackagePrompt(Slate::Context& ui) {
    if (!m_packageRequested) return;
    const u64 id = Slate::Context::ID("editor.package");
    Slate::Theme& t = ui.theme();
    const Rect content = ui.BeginModal(id, "Package Project", {600.0f, 240.0f});

    f32 y = content.y;
    ui.Label({content.x, y},
             "Cook \"" + (m_project ? m_project->Name() : std::string("project")) +
                 "\" into a standalone, runnable build.",
             Color::RGBA(255, 255, 255, 255));
    y += 30.0f;

    ui.Label({content.x, y + 4.0f}, "Output folder", t.textDim);
    y += 24.0f;
    const Rect dirRect{content.x, y, content.Right() - content.x, 26.0f};
    ui.TextField(id ^ 0x0D15ull, dirRect, m_packageOutputDir);
    y += 40.0f;

    ui.Label({content.x, y + 4.0f}, "Configuration", t.textDim);
    const f32 cbw = 130.0f, cbh = 26.0f, cgap = 8.0f;
    const Rect devRect{content.x + 120.0f, y, cbw, cbh};
    const Rect shipRect{devRect.Right() + cgap, y, cbw, cbh};
    const bool devSel = m_packageConfig != "Shipping";
    if (devSel ? ui.PrimaryButton(id ^ 0xDE11ull, devRect, "Development")
               : ui.Button(id ^ 0xDE11ull, devRect, "Development")) {
        m_packageConfig = "Development";
    }
    if (!devSel ? ui.PrimaryButton(id ^ 0x5417ull, shipRect, "Shipping")
                : ui.Button(id ^ 0x5417ull, shipRect, "Shipping")) {
        m_packageConfig = "Shipping";
    }
    y += 40.0f;

    if (!m_packageStatus.empty()) {
        ui.Label({content.x, y}, m_packageStatus,
                 m_packageOk ? t.textDim : Color::RGBA(230, 120, 120, 255));
    }

    const f32 bw = 120.0f, bh = Slate::Context::kModalButtonH, gap = 8.0f;
    const f32 by = content.Bottom() + t.space.lg + (Slate::Context::kModalFooterH - bh) * 0.5f;
    const Rect packRect{content.Right() - bw, by, bw, bh};
    const Rect closeRect{packRect.x - bw - gap, by, bw, bh};
    if (ui.PrimaryButton(id ^ 0x9AC5ull, packRect, m_packageOk ? "Package Again" : "Package")) {
        PackageProjectNow();
    } else if (ui.Button(id ^ 0xC105ull, closeRect, m_packageOk ? "Done" : "Cancel") ||
               ui.ModalDismissed(id)) {
        m_packageRequested = false;
        ui.CloseModal();
    }
    ui.EndModal();
}

void EditorScreen::OpenMaterialEditor(const std::string& assetPath) {
    if (m_assetPaths.ToFile(assetPath, {"labg"}).has_value()) {
        OpenAnimationBlueprintEditor(assetPath);
        return;
    }
    if (OpenGraphMaterialEditor(assetPath)) return;  // node-graph editors
    const std::string id = "mated:" + assetPath;
    if (m_dock.HasPanel(id)) {
        m_dock.FocusPanel(id);
        return;
    }
    if (!m_materials->Exists(assetPath)) {
        LUMA_USER_ERROR("Materials", "Cannot open '{}': not a material", assetPath);
        return;
    }
    auto panel = std::make_unique<Editor::Panels::MaterialEditorPanel>(assetPath);
    panel->Bind(*m_materials);
    Editor::Panels::MaterialEditorPanel* raw = panel.get();
    m_materialEditors.push_back(std::move(panel));
    DockMaterialEditor(raw);
    LUMA_USER_INFO("Materials", "Opened '{}' in the Material Editor", assetPath);
}

void EditorScreen::DockMaterialEditor(Editor::Panels::MaterialEditorPanel* raw) {
    const std::string assetPath = raw->AssetPath();
    const std::string id = "mated:" + assetPath;
    m_dock.AddPanel(id, raw->Title(),
                    [this, raw](Slate::Context& c, const Rect& r) {
                        auto ctx = BuildPanelContext();
                        raw->Draw(c, r, ctx);
                    },
                    m_icons.tabDetails);
    // Asset editors open as tabs beside the viewport (the dock root panel).
    m_dock.DockWith(id, "viewport", Slate::DockDir::Center, 0.5f);
    m_dock.SetCloseHandler(id, [this, assetPath, raw] {
        if (raw->IsDirty() && m_runner.PlayScene()) {
            LUMA_USER_WARN("Materials", "Stop play before closing a modified material");
            return false;
        }
        if (raw->IsDirty()) {
            m_closingEditor = assetPath;  // ask Save / Don't Save / Cancel
            return false;
        }
        raw->ClosePopups();
        m_editorsToDelete.push_back("mated:" + assetPath);
        return true;
    });
}

void EditorScreen::LoadMaterialEditorAssets() {
    if (m_materialEditorAssetsLoaded || !m_renderer) return;
    m_materialEditorAssetsLoaded = true;
    // Content/Editor sits above Fonts/<family>/<file> (staged next to the exe).
    std::filesystem::path editorRoot = std::filesystem::path(m_uiFontPath).parent_path().parent_path().parent_path();
    std::error_code ec;
    if (!std::filesystem::exists(editorRoot / "MaterialEditor", ec)) editorRoot = "Content/Editor";
    // Icons: amber -> deep orange gradient (the editor's icon theme).
    m_materialEditorIcons.Load(*m_renderer, editorRoot, Slate::Color{255, 196, 64, 255},
                               Slate::Color{232, 88, 12, 255});  // (RGB is a Windows macro here)
    // Small sizes of the UI font so zoomed-out graph nodes stay legible.
    if (!m_uiFontPath.empty()) {
        for (f32 px : {6.0f, 7.5f, 9.0f, 10.5f, 12.0f, 14.0f}) {
            auto f = std::make_unique<Slate::Font>();
            if (f->LoadFromFile(*m_renderer, m_uiFontPath, px)) m_materialGraphFonts.push_back(std::move(f));
        }
    }
}

MaterialEditors::MaterialEditorServices EditorScreen::MakeMaterialEditorServices() {
    LoadMaterialEditorAssets();
    MaterialEditors::MaterialEditorServices s;
    s.renderPreview = [this](const MaterialEditors::PreviewRequest& q) -> TextureHandle {
        if (!m_preview) return 0;
        const int shape = std::min(static_cast<int>(q.shape), 3);
        return m_preview->Render(q.materialPath, static_cast<PreviewShape>(shape), q.yaw, q.pitch, q.width, q.height,
                                 q.sky, q.floor, q.key);
    };
    s.releasePreview = [this](u64 key) {
        if (m_preview) m_preview->Release(key);
    };
    auto listOf = [this](std::initializer_list<AssetType> types) {
        std::vector<std::string> out;
        for (AssetType type : types)
            for (const AssetData* a : m_assetRegistry.FilterByType(type))
                if (auto path = m_assetPaths.ToVirtual(a->packagePath)) out.push_back(*path);
        std::sort(out.begin(), out.end());
        return out;
    };
    s.listMaterials = [listOf] { return listOf({AssetType::Material, AssetType::MaterialInstance}); };
    s.listMeshes = [listOf] { return listOf({AssetType::Mesh, AssetType::SkeletalMesh}); };
    s.listTextures = [listOf] { return listOf({AssetType::Texture}); };
    s.browseToAsset = [this](const std::string& path) {
        auto ctx = BuildPanelContext();
        if (ctx.onBrowseToAsset) ctx.onBrowseToAsset(path);
    };
    s.openAsset = [this](const std::string& path) { OpenMaterialEditor(path); };
    s.compileErrors = [this](std::string_view path) { return std::string(m_bridge.Errors(path)); };
    s.pendingCompiles = [this] { return m_bridge.PendingCompiles(); };
    s.thumbnail = [this](const std::string& path) { return AssetThumbnail(path); };
    s.icons = &m_materialEditorIcons;
    s.watermarkFont = BrandFont();  // the one shared "LUMA ___" brand face
    for (const auto& f : m_materialGraphFonts) s.graphFonts.push_back(f.get());
    return s;
}

bool EditorScreen::IsGraphEditor(const std::string& assetPath) const {
    return std::any_of(m_graphEditors.begin(), m_graphEditors.end(),
                       [&](const auto& e) { return e->AssetPath() == assetPath; }) ||
           std::any_of(m_animationBlueprintEditors.begin(), m_animationBlueprintEditors.end(),
                       [&](const auto& e) { return e->AssetPath() == assetPath; }) ||
           std::any_of(m_instanceEditors.begin(), m_instanceEditors.end(),
                       [&](const auto& e) { return e->AssetPath() == assetPath; }) ||
           (m_xgraphEditor && m_xgraphEditor->AssetPath() == assetPath);
}

bool EditorScreen::SaveGraphEditor(const std::string& assetPath, std::string* error) {
    for (const auto& e : m_graphEditors)
        if (e->AssetPath() == assetPath) return e->Save(error);
    for (const auto& e : m_animationBlueprintEditors)
        if (e->AssetPath() == assetPath) return e->Save(error);
    for (const auto& e : m_instanceEditors)
        if (e->AssetPath() == assetPath) return e->Save(error);
    for (const auto& e : m_canvasEditors)
        if (e->AssetPath().generic_string() == assetPath) return e->Save(error);
    if (m_xgraphEditor && m_xgraphEditor->AssetPath() == assetPath) {
        if (m_xgraphEditor->SaveFile()) return true;
        if (error) *error = "The XGraph asset could not be saved.";
        return false;
    }
    return false;
}

bool EditorScreen::SaveInputMappingEditor(const std::filesystem::path& file, std::string* error) {
    for (const auto& editor : m_inputEditors)
        if (editor->AssetPath() == file) return editor->Save(error);
    if (error) *error = "The Input Mapping Editor is no longer open.";
    return false;
}

bool EditorScreen::OpenInputMappingEditor(const std::filesystem::path& file) {
    std::error_code canonicalError;
    const auto canonical = std::filesystem::weakly_canonical(file, canonicalError);
    if (canonicalError) {
        LUMA_USER_ERROR("Input", "Cannot resolve '{}': {}", file.string(), canonicalError.message());
        return false;
    }
    const std::string path = canonical.generic_string();
    const std::string id = "input:" + path;
    if (m_windows.Has(id)) {
        m_windows.Focus(id);
        return true;
    }

    std::string error;
    auto editor = InputEditor::InputMappingEditor::Open(canonical, &error);
    if (!editor) {
        LUMA_USER_ERROR("Input", "Cannot open '{}': {}", canonical.string(), error);
        return false;
    }
    auto* raw = editor.get();
    std::filesystem::path inputIconRoot = std::filesystem::path(m_uiFontPath).parent_path().parent_path().parent_path();
    if (!std::filesystem::exists(inputIconRoot / "Luma_Input_Icon_Pack")) inputIconRoot = "Content/Editor";
    auto loadInputIcon = [this, inputIconRoot](const char* name) -> TextureHandle {
        if (!m_renderer) return 0;
        return Slate::LoadImage(*m_renderer,
            (inputIconRoot / "Luma_Input_Icon_Pack/PNG/default/24" /
             (std::string(name) + ".png")).string()).texture;
    };
    raw->SetIcons(loadInputIcon("action_map"), loadInputIcon("action_button"),
                  loadInputIcon("binding"), loadInputIcon("binding_composite"));
    for (const char* icon : {"action_button", "action_value", "action_pass_through", "action_move",
             "action_look", "action_jump", "action_sprint", "action_attack", "binding", "binding_composite",
             "keyboard_key", "mouse", "mouse_delta", "mouse_left_button", "mouse_right_button",
             "mouse_middle_button", "mouse_scroll", "gamepad_button", "gamepad_button_a", "gamepad_button_b",
             "gamepad_button_x", "gamepad_button_y", "left_stick", "right_stick", "left_stick_click",
             "right_stick_click", "left_bumper", "right_bumper", "joystick", "joystick_button", "xr_controller"})
        raw->SetIcon(icon, loadInputIcon(icon));
    auto loadToolbarIcon = [this, inputIconRoot](const char* relative) -> TextureHandle {
        if (!m_renderer) return 0;
        return Slate::LoadImage(*m_renderer, (inputIconRoot / relative).string()).texture;
    };
    raw->SetToolbarIcons(
        m_icons.save ? m_icons.save
                     : loadToolbarIcon("Luma_Icons/PNG/32x32/01_Main_Editor_Toolbar/004_save.png"),
        loadToolbarIcon("Luma_Icons/PNG/32x32/01_Main_Editor_Toolbar/010_undo.png"),
        loadToolbarIcon("Luma_Icons/PNG/32x32/01_Main_Editor_Toolbar/011_redo.png"));
    const std::weak_ptr<Input::InputActionAsset> asset = raw->AssetHandle();
    raw->SetEditHandler([this, asset](std::string label, Input::InputActionAsset before,
                                     Input::InputActionAsset after) {
        m_history.Push(std::move(label),
            [asset, before = std::move(before)] {
                if (const auto shared = asset.lock()) *shared = before;
            },
            [asset, after = std::move(after)] {
                if (const auto shared = asset.lock()) *shared = after;
            });
    });
    raw->SetHistoryActions([this] { PerformUndo(); }, [this] { PerformRedo(); });
    m_inputEditors.push_back(std::move(editor));

    Editor::AssetWindowDesc desc;
    desc.id = id;
    desc.dragDropScope = Slate::Context::ID("asset-window-drag." + id);
    desc.title = raw->Title();
    desc.icon = loadInputIcon("input_editor_tab");
    desc.draw = [raw](Slate::Context& ui, const Rect& rect) { raw->Draw(ui, rect); };
    desc.liveTitle = [raw] { return raw->Title(); };
    desc.requestClose = [this, raw, id, canonical] {
        if (raw->IsDirty()) {
            m_closingEditor = canonical.string();
            m_closingWindow = id;
            return false;
        }
        return true;
    };
    desc.onClosed = [this, path] { m_editorsToDelete.push_back("input:" + path); };
    m_windows.Open(std::move(desc), m_windowWorkArea);
    m_windows.Dock(id);
    LUMA_USER_INFO("Input", "Opened '{}' in the Input Mapping Editor", canonical.string());
    return true;
}

void EditorScreen::CreateInputAsset(const std::filesystem::path& folder) {
    if (folder.empty()) {
        LUMA_USER_ERROR("Input", "Choose a project content folder before creating an Input Action Asset");
        return;
    }
    std::filesystem::path file = folder / "NewInputActions.linput";
    for (u32 suffix = 1; std::filesystem::exists(file); ++suffix)
        file = folder / ("NewInputActions_" + std::to_string(suffix) + ".linput");

    std::string error;
    if (!Input::CreateInputAssetFile(file, Input::InputTemplate::BasicPlayer, &error)) {
        LUMA_USER_ERROR("Input", "Could not create '{}': {}", file.string(), error);
        return;
    }
    m_assetRegistry.Scan();
    LUMA_USER_INFO("Input", "Created '{}'", file.string());
    OpenInputMappingEditor(file);
}

bool EditorScreen::OpenCanvasEditor(const std::filesystem::path& file) {
    std::error_code canonicalError;
    const auto canonical = std::filesystem::weakly_canonical(file, canonicalError);
    if (canonicalError) {
        LUMA_USER_ERROR("Canvas", "Cannot resolve '{}': {}", file.string(), canonicalError.message());
        return false;
    }
    const std::string path = canonical.generic_string();
    const std::string id = "canvas:" + path;
    if (m_windows.Has(id)) { m_windows.Focus(id); return true; }
    std::string error;
    CanvasEditor::CanvasEditorServices services;
    services.watermarkFont = BrandFont();  // the shared "LUMA ___" brand face
    services.cameras = [this] {
        std::vector<CanvasEditor::CanvasEditorServices::Camera> cameras;
        const auto& registry = ActiveScene().Registry();
        for (const Entity entity : registry.view<const CameraComponent, const TransformComponent>()) {
            const auto* name = registry.try_get<NameComponent>(entity);
            cameras.push_back({static_cast<u32>(entity), name ? name->name : "Camera"});
        }
        std::sort(cameras.begin(), cameras.end(), [](const auto& a, const auto& b) {
            return std::tie(a.name, a.id) < std::tie(b.name, b.id);
        });
        return cameras;
    };
    services.texture = [this](std::string_view asset) { return CanvasPreviewTexture(asset); };
    services.fonts = [this]() -> const UI::FontProvider* {
        if (!m_canvasFonts && m_renderer) {
            m_canvasFonts = std::make_unique<UI::RuntimeFontProvider>(*m_renderer,
                [this](std::string_view asset) -> std::filesystem::path {
                    if (asset.empty()) {
                        const auto& vfs = VFS::VFS::Global();
                        return vfs.TryResolve(VFS::Path(VFS::Root::Content,
                            "Editor/Fonts/RedHatDisplay/RedHatDisplay-VariableFont_wght.ttf"))
                            .value_or(std::filesystem::path{});
                    }
                    return m_assetPaths.ToFile(asset, {"ttf", "otf"}).value_or(std::filesystem::path{});
                });
        }
        return m_canvasFonts.get();
    };
    services.resources = [this](bool font) {
        std::vector<CanvasEditor::CanvasEditorServices::Resource> results;
        for (const auto* data : m_assetRegistry.FilterByType(font ? AssetType::Font : AssetType::Texture))
            if (const auto asset = m_assetPaths.ToVirtual(data->packagePath))
                results.push_back({*asset, data->assetName});
        std::sort(results.begin(), results.end(), [](const auto& a, const auto& b) {
            return std::tie(a.name, a.path) < std::tie(b.name, b.path);
        });
        return results;
    };
    services.thumbnail = [this](std::string_view asset) { return AssetThumbnail(std::string(asset)); };
    auto editor = CanvasEditor::CanvasEditor::Open(canonical, std::move(services), &error);
    if (!editor) {
        LUMA_USER_ERROR("Canvas", "Cannot open '{}': {}", path, error);
        return false;
    }
    auto* raw = editor.get();
    m_canvasEditors.push_back(std::move(editor));
    Editor::AssetWindowDesc desc;
    desc.id = id;
    desc.dragDropScope = Slate::Context::ID("asset-window-drag." + id);
    desc.title = raw->Title();
    desc.icon = m_icons.tabDetails;
    desc.draw = [raw](Slate::Context& ui, const Rect& r) { raw->Draw(ui, r); };
    desc.drawFloating = [raw](Slate::Context& ui) { raw->DrawFloating(ui); };
    desc.liveTitle = [raw] { return raw->Title(); };
    desc.requestClose = [this, path, id, raw] {
        if (raw->IsDirty()) { m_closingEditor = path; m_closingWindow = id; return false; }
        return true;
    };
    desc.onClosed = [this, path] { m_editorsToDelete.push_back("canvas:" + path); };
    m_windows.Open(std::move(desc), m_windowWorkArea);
    m_windows.Dock(id);
    LUMA_USER_INFO("Canvas", "Opened '{}' in the Canvas Editor", path);
    return true;
}

TextureHandle EditorScreen::CanvasPreviewTexture(std::string_view path) {
    if (!m_renderer || path.empty()) return 0;
    const auto file = m_assetPaths.ToFile(path, {"ltex", "png", "jpg", "jpeg", "tga", "bmp", "webp"});
    if (!file) return 0;
    const auto key = file->generic_string();
    if (auto found = m_canvasTextures.find(key); found != m_canvasTextures.end()) return found->second;
    TextureHandle texture = 0;
    if (file->extension() == ".ltex") {
        std::ifstream stream(*file, std::ios::binary);
        LumaTextureHeader header{};
        if (stream.read(reinterpret_cast<char*>(&header), sizeof(header)) &&
            std::string_view(header.magic, sizeof(header.magic)) == "LTEX" &&
            header.version == 1 && header.flags == 0 && header.arraySize == 1 && header.depth == 1 &&
            header.width > 0 && header.height > 0 && header.width <= 8192 && header.height <= 8192) {
            const auto format = static_cast<TextureFormat>(header.format);
            const auto bytes = static_cast<usize>(header.width) * header.height * 4;
            if ((format == TextureFormat::RGBA8 || format == TextureFormat::SRGBA8) && bytes <= header.totalSize) {
                std::vector<u8> pixels(bytes);
                if (stream.read(reinterpret_cast<char*>(pixels.data()), static_cast<std::streamsize>(bytes)))
                    texture = m_renderer->CreateTexture(header.width, header.height, pixels.data());
            }
        }
    } else {
        const auto decoded = Import::DecodeImageFile(*file, nullptr);
        if (decoded && !decoded->isFloat)
            texture = m_renderer->CreateTexture(decoded->width, decoded->height, decoded->pixels8.data());
    }
    m_canvasTextures.emplace(key, texture);
    return texture;
}

bool EditorScreen::CreateCanvasAsset(const std::filesystem::path& folder, Entity assignTo,
                                     std::string name) {
    if (folder.empty() || m_assetPaths.GameRoot().empty()) return false;
    const auto virtualFolder = m_assetPaths.ToVirtual(folder / "Canvas.lcanvas");
    if (!virtualFolder || !virtualFolder->starts_with(AssetPathResolver::kGamePrefix)) {
        LUMA_USER_ERROR("Canvas", "Canvas assets must be created in the project's Assets folder");
        return false;
    }
    if (assignTo != kNullEntity &&
        (m_runner.PlayScene() || !ActiveScene().IsValid(assignTo) ||
         !ActiveScene().Registry().all_of<CanvasComponent>(assignTo))) {
        LUMA_USER_ERROR("Canvas", "The originating Canvas actor is no longer editable");
        return false;
    }
    if (name.empty() || std::any_of(name.begin(), name.end(), [](unsigned char c) {
            return !std::isalnum(c) && c != '_';
        })) {
        LUMA_USER_ERROR("Canvas", "Canvas names may contain only letters, numbers, and underscores");
        return false;
    }
    std::error_code ec;
    std::filesystem::create_directories(folder, ec);
    if (ec) {
        LUMA_USER_ERROR("Canvas", "Could not create folder '{}': {}", folder.string(), ec.message());
        return false;
    }
    std::filesystem::path file = folder / (name + ".lcanvas");
    for (int n = 1; std::filesystem::exists(file, ec); ++n)
        file = folder / (name + std::to_string(n) + ".lcanvas");
    if (ec) {
        LUMA_USER_ERROR("Canvas", "Could not check '{}': {}", file.string(), ec.message());
        return false;
    }
    const auto virtualPath = m_assetPaths.ToVirtual(file);
    if (!virtualPath) return false;
    auto asset = UI::CanvasAsset::CreateDefault(file.stem().string());
    std::string error;
    if (!UI::CanvasSerializer::SaveToFile(asset, file, &error)) {
        LUMA_USER_ERROR("Canvas", "Could not create '{}': {}", file.string(), error);
        return false;
    }
    m_assetRegistry.RefreshPath(file);
    if (assignTo != kNullEntity && ActiveScene().IsValid(assignTo)) {
        if (auto* canvas = ActiveScene().Registry().try_get<CanvasComponent>(assignTo)) {
            // Canvas references retain their explicit native extension by contract.
            canvas->asset = *virtualPath + ".lcanvas";
        }
    }
    LUMA_USER_INFO("Canvas", "Created Canvas Asset '{}'", ProjectRelative(file));
    return OpenCanvasEditor(file);
}

bool EditorScreen::CreateLumeXAsset(const std::filesystem::path& requestedFolder, std::string name) {
    // The Content Browser reports an empty folder while it shows the project
    // root; new effects then go to the project's Assets folder.
    std::filesystem::path folder = requestedFolder;
    if (folder.empty() && m_project) folder = m_project->AssetsDir();
    if (folder.empty()) {
        LUMA_USER_ERROR("LumeX", "Open a project before creating a LumeX Effect");
        return false;
    }
    std::error_code ec;
    std::filesystem::create_directories(folder, ec);
    if (ec) {
        LUMA_USER_ERROR("LumeX", "Could not create folder '{}': {}", folder.string(), ec.message());
        return false;
    }
    if (name.empty()) name = "FX_NewEffect";
    std::filesystem::path file = folder / (name + ".lumex");
    for (int n = 1; std::filesystem::exists(file, ec); ++n) {
        file = folder / (name + std::to_string(n) + ".lumex");
    }
    // Niagara "Empty System": one default emitter, nothing pre-authored. The
    // effect is built up in the LumeX editor from emitters and modules.
    LumeX::LumeXSystemAsset asset;
    asset.name = file.stem().string();
    LumeX::LumeXEmitterAsset emitter;
    emitter.id = "Emitter_0";
    emitter.name = "Emitter";
    asset.emitters.push_back(std::move(emitter));
    const std::string json = WriteJson(asset.Serialize(), true);
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    if (!out) {
        LUMA_USER_ERROR("LumeX", "Could not write '{}'", file.string());
        return false;
    }
    out.write(json.data(), static_cast<std::streamsize>(json.size()));
    out.close();
    m_assetRegistry.RefreshPath(file);
    LUMA_USER_INFO("LumeX", "Created LumeX Effect '{}'", ProjectRelative(file));
    return OpenLumeXEditor(file);
}

bool EditorScreen::OpenLumeXEditor(const std::filesystem::path& file) {
    std::error_code canonicalError;
    const auto canonical = std::filesystem::weakly_canonical(file, canonicalError);
    if (canonicalError) {
        LUMA_USER_ERROR("LumeX", "Cannot resolve '{}': {}", file.string(), canonicalError.message());
        return false;
    }
    const std::string path = canonical.generic_string();
    const std::string id = "lumex:" + path;
    if (m_windows.Has(id)) {
        m_windows.Focus(id);
        return true;
    }

    LumeXEditorServices services;
    services.contentRoot = m_project ? m_project->AssetsDir() : std::filesystem::path{};
    services.listMaterials = [this] { return ListAssets(true); };
    services.listTextures = [this] { return ListAssets(false); };
    services.assetThumbnail = [this](const std::string& asset) { return AssetThumbnail(asset); };
    services.renderPreviewFloor = [this](u32 width, u32 height, const Math::Vec3& eye,
                                         const Math::Vec3& target) -> TextureHandle {
        if (!m_preview) return 0;
        // Same resolved GridBox material and GPU preview scene as the animation viewport.
        constexpr u64 kLumeXPreviewFloorKey = 0x4C55'4D45'5846'4C4Full;
        return m_preview->RenderFloor("/Engine/Materials/M_GridBox", 120.0f, eye, target, width, height,
                                      kLumeXPreviewFloorKey);
    };
    services.renderPreviewScene = [this](std::span<const LumeX::RenderParticleSprite> particles,
                                         u32 width, u32 height, const Math::Vec3& eye,
                                         const Math::Vec3& target, bool showFloor) -> TextureHandle {
        if (!m_preview) return 0;
        constexpr u64 kLumeXPreviewSceneKey = 0x4C55'4D45'5853'434Eull;
        return m_preview->RenderLumeXScene(particles, m_assetPaths, eye, target, width, height,
                                           showFloor, kLumeXPreviewSceneKey);
    };
    services.openAsset = [this](const std::filesystem::path& asset) { OpenLumeXEditor(asset); };
    services.log = [](std::string_view level, std::string_view message) {
        if (level == "Error") LUMA_USER_ERROR("LumeX", "{}", message);
        else if (level == "Warning") LUMA_USER_WARN("LumeX", "{}", message);
        else LUMA_USER_INFO("LumeX", "{}", message);
    };

    auto editor = std::make_unique<LumeXEditor>(std::move(services));
    if (!editor->OpenFile(canonical)) {
        LUMA_USER_ERROR("LumeX", "Cannot open LumeX Effect '{}'", path);
        return false;
    }
    auto* raw = editor.get();
    m_lumexEditors.push_back(std::move(editor));

    Editor::AssetWindowDesc desc;
    desc.id = id;
    desc.dragDropScope = Slate::Context::ID("asset-window-drag." + id);
    desc.title = raw->Title();
    desc.icon = m_icons.tabDetails;
    desc.draw = [raw](Slate::Context& ui, const Rect& r) { raw->Draw(ui, r); };
    desc.drawFloating = [raw](Slate::Context& ui) { raw->DrawFloating(ui); };
    desc.liveTitle = [raw] { return raw->Title(); };
    desc.requestClose = [this, path, id, raw] {
        if (raw->IsDirty()) {
            m_closingEditor = path;
            m_closingWindow = id;
            return false;
        }
        return true;
    };
    desc.onClosed = [this, path] { m_editorsToDelete.push_back("lumex:" + path); };
    m_windows.Open(std::move(desc), m_windowWorkArea);
    m_windows.Dock(id);
    LUMA_USER_INFO("LumeX", "Opened '{}' in the LumeX Editor", path);
    return true;
}

LumeXEditor* EditorScreen::ActiveLumeXEditor() {
    const std::string& tab = m_windows.ActiveTab();
    if (tab.rfind("lumex:", 0) != 0) return nullptr;
    const std::string path = tab.substr(6);
    for (auto& editor : m_lumexEditors) {
        if (editor->AssetPath().generic_string() == path) return editor.get();
    }
    return nullptr;
}

Audio::AudioEngine* EditorScreen::EnsureAudioEngine() {
    if (!m_audioEngineTried) {
        m_audioEngineTried = true;
        m_audioEngine = std::make_unique<Audio::AudioEngine>();
        std::string err;
        if (!m_audioEngine->Init(Audio::AudioEngineConfig{}, &err)) {
            // No device (headless CI, no audio hardware): keep the engine object so
            // the scene system has a stable, inert target (every op no-ops).
            LUMA_USER_WARN("Audio", "Runtime audio engine unavailable: {}", err);
        }
    }
    return m_audioEngine.get();
}

bool EditorScreen::CreateAudioMixerAsset(const std::filesystem::path& requestedFolder,
                                         std::string name) {
    std::filesystem::path folder = requestedFolder;
    if (folder.empty() && m_project) folder = m_project->AssetsDir();
    if (folder.empty()) {
        LUMA_USER_ERROR("Audio", "Open a project before creating an Audio Mixer");
        return false;
    }
    std::error_code ec;
    std::filesystem::create_directories(folder, ec);
    if (ec) {
        LUMA_USER_ERROR("Audio", "Could not create folder '{}': {}", folder.string(), ec.message());
        return false;
    }
    if (name.empty()) name = "MIX_NewMixer";
    std::filesystem::path file = folder / (name + ".lmix");
    for (int n = 1; std::filesystem::exists(file, ec); ++n) {
        file = folder / (name + std::to_string(n) + ".lmix");
    }
    // The default submix console (Master + Music/SFX/Voice/Ambience/UI).
    if (!Audio::SaveMixerToFile(Audio::AudioMixerAsset::Default(), file)) {
        LUMA_USER_ERROR("Audio", "Could not write '{}'", file.string());
        return false;
    }
    m_assetRegistry.RefreshPath(file);
    LUMA_USER_INFO("Audio", "Created Audio Mixer '{}'", ProjectRelative(file));
    return OpenMixerEditor(file);
}

bool EditorScreen::OpenMixerEditor(const std::filesystem::path& fileIn) {
    std::error_code canonicalError;
    const auto canonical = std::filesystem::weakly_canonical(fileIn, canonicalError);
    const std::filesystem::path file = canonicalError ? fileIn : canonical;
    const std::string path = file.generic_string();
    const std::string id = "mixer:" + path;
    if (m_windows.Has(id)) {
        m_windows.Focus(id);
        return true;
    }

    MixerEditorServices services;
    services.log = [](std::string_view level, std::string_view message) {
        if (level == "Error") LUMA_USER_ERROR("Audio", "{}", message);
        else if (level == "Warning") LUMA_USER_WARN("Audio", "{}", message);
        else LUMA_USER_INFO("Audio", "{}", message);
    };
    services.meter = [this](const std::string& bus) -> f32 {
        if (!m_audioEngine) return -1.0f;
        return bus == Audio::kMasterBusName ? m_audioEngine->MasterPeak()
                                            : m_audioEngine->BusPeak(bus);
    };
    services.applyLive = [this](const Audio::AudioMixerAsset& mixer) {
        // Hear edits immediately while play-in-editor is running.
        if (m_audioEngine && m_runner.PlayScene()) m_audioEngine->ApplyMixer(mixer);
    };

    auto editor = std::make_unique<MixerEditor>(std::move(services));
    if (!editor->OpenFile(file)) {
        LUMA_USER_ERROR("Audio", "Cannot open Audio Mixer '{}'", path);
        return false;
    }
    auto* raw = editor.get();
    m_mixerEditors.push_back(std::move(editor));

    Editor::AssetWindowDesc desc;
    desc.id = id;
    desc.dragDropScope = Slate::Context::ID("asset-window-drag." + id);
    desc.title = raw->Title();
    desc.icon = m_icons.tabDetails;
    desc.draw = [raw](Slate::Context& ui, const Rect& r) { raw->Draw(ui, r); };
    desc.drawFloating = [raw](Slate::Context& ui) { raw->DrawFloating(ui); };
    desc.liveTitle = [raw] { return raw->Title(); };
    desc.requestClose = [this, path, id, raw] {
        if (raw->IsDirty()) {
            m_closingEditor = path;
            m_closingWindow = id;
            return false;
        }
        return true;
    };
    desc.onClosed = [this, path] { m_editorsToDelete.push_back("mixer:" + path); };
    m_windows.Open(std::move(desc), m_windowWorkArea);
    m_windows.Dock(id);
    LUMA_USER_INFO("Audio", "Opened '{}' in the Audio Mixer", path);
    return true;
}

MixerEditor* EditorScreen::VisibleMixerEditor() {
    const std::string& tab = m_windows.ActiveTab();
    if (tab.rfind("mixer:", 0) != 0) return nullptr;
    const std::string path = tab.substr(6);
    for (auto& editor : m_mixerEditors) {
        if (editor->AssetPath().generic_string() == path) return editor.get();
    }
    return nullptr;
}

void EditorScreen::OpenCanvasActor(Entity entity) {
    if (!ActiveScene().IsValid(entity)) return;
    auto* canvas = ActiveScene().Registry().try_get<CanvasComponent>(entity);
    if (!canvas) return;
    if (!canvas->asset.empty()) {
        std::string virtualPath = canvas->asset;
        if (virtualPath.ends_with(".lcanvas")) virtualPath.resize(virtualPath.size() - 8);
        if (const auto file = m_assetPaths.ToFile(virtualPath, {"lcanvas"})) {
            OpenCanvasEditor(*file);
            return;
        }
        LUMA_USER_ERROR("Canvas", "Canvas actor references missing asset '{}'", canvas->asset);
        return;
    }
    if (m_runner.PlayScene()) {
        LUMA_USER_WARN("Canvas", "Stop play to create an asset for this Canvas actor");
        return;
    }
    m_canvasCreationEntity = entity;
    m_canvasCreationName = "NewCanvas";
    if (const auto* named = ActiveScene().Registry().try_get<NameComponent>(entity)) {
        m_canvasCreationName = named->name;
        std::replace_if(m_canvasCreationName.begin(), m_canvasCreationName.end(),
                        [](unsigned char c) { return !std::isalnum(c) && c != '_'; }, '_');
    }
    m_showCanvasCreationDialog = true;
}

void EditorScreen::DrawCanvasCreationDialog(Slate::Context& ui) {
    if (!m_showCanvasCreationDialog) return;
    const auto id = Slate::Context::ID("canvas.create.modal");
    const Rect content = ui.BeginModal(id, "Create Canvas Asset", {430.0f, 156.0f},
                                       m_icons.tabDetails, true, false);
    ui.LabelIn({content.x, content.y, content.w, 22.0f},
               "The new asset will be saved in Assets/UI.", ui.theme().textDim);
    const f32 nameY = content.y + 30.0f;
    ui.LabelIn({content.x, nameY, 52.0f, 30.0f}, "Name", ui.theme().text);
    ui.TextField(id ^ 0x56u, {content.x + 56.0f, nameY, content.w - 56.0f, 30.0f},
                 m_canvasCreationName, "Canvas name");

    constexpr f32 buttonW = 90.0f, buttonH = Slate::Context::kModalButtonH;
    const f32 buttonY = content.Bottom() + ui.theme().space.lg +
                        (Slate::Context::kModalFooterH - buttonH) * 0.5f;
    const Rect create{content.Right() - buttonW, buttonY, buttonW, buttonH};
    const Rect cancel{create.x - buttonW - 8.0f, buttonY, buttonW, buttonH};
    const bool dismissed = ui.ModalDismissed(id);
    if (ui.Button(id ^ 0x55u, cancel, "Cancel") || dismissed) {
        m_showCanvasCreationDialog = false;
        m_canvasCreationEntity = kNullEntity;
        ui.CloseModal();
    } else if (ui.PrimaryButton(id ^ 0x54u, create, "Create")) {
        const auto folder = m_assetPaths.GameRoot() / "UI";
        if (CreateCanvasAsset(folder, m_canvasCreationEntity, m_canvasCreationName)) {
            m_showCanvasCreationDialog = false;
            m_canvasCreationEntity = kNullEntity;
            ui.CloseModal();
        }
    }
    ui.EndModal();
}

bool EditorScreen::OpenAnimationBlueprintEditor(const std::string& assetPath) {
    const auto file = m_assetPaths.ToFile(assetPath, {"labg"});
    if (!file) {
        LUMA_USER_ERROR("Animation", "Cannot open '{}': animation blueprint asset was not found", assetPath);
        return false;
    }
    const std::string id = "labg:" + assetPath;
    if (m_windows.Has(id)) { m_windows.Focus(id); return true; }
    // LABG can be opened before the Material Editor. Load the shared Luma
    // icon pack here so its toolbar never falls back to S/B/C text buttons.
    LoadMaterialEditorAssets();
    auto editor = std::make_unique<AnimationBlueprintEditor>(assetPath, *file,
                                                              &m_assetRegistry, m_renderer);
    AnimationBlueprintEditor* raw = editor.get();
    raw->SetContentBrowserIcons(m_contentBrowserIcons.sortUp, m_contentBrowserIcons.sortDown,
                                m_contentBrowserIcons.searchGlass, m_contentBrowserIcons.folder,
                                m_contentBrowserIcons.reload, m_contentBrowserIcons.importTex,
                                m_contentBrowserIcons.openFolder, m_contentBrowserIcons.expandArrow,
                                m_contentBrowserIcons.retractArrow);
    raw->SetToolbarIcons(m_materialEditorIcons.Get(MaterialEditors::EditorIcon::Save),
                         m_materialEditorIcons.Get(MaterialEditors::EditorIcon::Browse),
                         m_materialEditorIcons.Get(MaterialEditors::EditorIcon::Compile));
    raw->SetWatermarkFont(BrandFont());  // the shared "LUMA ___" brand face
    m_animationBlueprintEditors.push_back(std::move(editor));
    Editor::AssetWindowDesc desc;
    desc.id = id;
    desc.dragDropScope = Slate::Context::ID("asset-window-drag." + id);
    desc.title = raw->Title();
    desc.icon = m_icons.tabDetails;
    desc.draw = [this, raw](Slate::Context& ui, const Rect& r) {
        auto context = BuildPanelContext();
        raw->Draw(ui, r, context);
    };
    desc.drawFloating = [raw](Slate::Context& ui) { raw->DrawFloating(ui); };
    desc.liveTitle = [raw] { return raw->Title(); };
    desc.requestClose = [this, assetPath, id, raw] {
        if (raw->IsDirty()) { m_closingEditor = assetPath; m_closingWindow = id; return false; }
        return true;
    };
    desc.onClosed = [this, assetPath] { m_editorsToDelete.push_back("labg:" + assetPath); };
    m_windows.Open(std::move(desc), m_windowWorkArea);
    LUMA_USER_INFO("Animation", "Opened '{}' in the Animation Blueprint Editor", assetPath);
    return true;
}

bool EditorScreen::OpenGraphMaterialEditor(const std::string& assetPath, const std::string& which) {
    const bool isInstance = m_materials->GetGraphInstance(assetPath) != nullptr;
    const bool isMaterial = !isInstance && m_materials->GetGraphMaterial(assetPath) != nullptr;
    if (!isInstance && !isMaterial) return false;  // legacy asset: the Phase-1 panel
    // Default (double-click), as in Unreal: a Material opens its node graph, a
    // Material Instance its Instance Editor. "Open With" forces either one
    // ("material" on an instance edits the graph of its root material).
    std::string target = assetPath;
    const bool graph = which == "material" || (isMaterial && which != "instance");
    if (graph && isInstance) {
        MaterialEditors::InstanceParameterModel model(assetPath, *m_materials);
        target = model.RootMaterial();
        if (target.empty() || !m_materials->GetGraphMaterial(target)) {
            LUMA_USER_ERROR("Materials", "'{}' has no graph material at the root of its parent chain", assetPath);
            return true;
        }
    }
    const std::string id = (graph ? "material:" : "instance:") + target;
    const Rect work = m_windowWorkArea;
    if (m_windows.Has(id)) {
        m_windows.Focus(id);
        return true;
    }
    MaterialEditors::MaterialEditorServices services = MakeMaterialEditorServices();
    Editor::AssetWindowDesc desc;
    desc.id = id;
    std::function<bool()> dirty;
    if (!graph) {
        auto editor = std::make_unique<MaterialEditors::MaterialInstanceEditor>(target, *m_materials, services);
        MaterialEditors::MaterialInstanceEditor* raw = editor.get();
        m_instanceEditors.push_back(std::move(editor));
        desc.draw = [raw](Slate::Context& c, const Rect& r) { raw->Draw(c, r); };
        desc.drawFloating = [raw](Slate::Context& c) { raw->DrawFloating(c); };
        desc.liveTitle = [raw] { return raw->Title(); };
        desc.title = raw->Title();
        desc.icon = m_icons.tabDetails;
        dirty = [raw] { return raw->IsDirty(); };
        desc.onClosed = [this, raw] {
            m_editorsToDelete.push_back("instance:" + raw->AssetPath());
        };
    } else {
        auto editor = std::make_unique<MaterialEditors::MaterialGraphEditor>(target, *m_materials, services);
        MaterialEditors::MaterialGraphEditor* raw = editor.get();
        m_graphEditors.push_back(std::move(editor));
        desc.draw = [raw](Slate::Context& c, const Rect& r) { raw->Draw(c, r); };
        desc.drawFloating = [raw](Slate::Context& c) { raw->DrawFloating(c); };
        desc.liveTitle = [raw] { return raw->Title(); };
        desc.title = raw->Title();
        desc.icon = m_icons.tabDetails;
        dirty = [raw] { return raw->IsDirty() || raw->HasUnappliedChanges(); };
        desc.onClosed = [this, raw] {
            m_editorsToDelete.push_back("material:" + raw->AssetPath());
        };
    }
    desc.requestClose = [this, target, id, dirty] {
        if (dirty()) {
            m_closingEditor = target;  // ask Save / Don't Save / Cancel
            m_closingWindow = id;
            return false;
        }
        return true;
    };
    m_windows.Open(std::move(desc), work);
    LUMA_USER_INFO("Materials", "Opened '{}' in the {}", target, graph ? "Material Editor" : "Material Instance Editor");
    return true;
}

void EditorScreen::DrawMaterialEditorClosePrompt(Slate::Context& ui) {
    if (m_closingEditor.empty()) return;
    const u64 id = Slate::Context::ID("editor.closematerial");
    Slate::Theme& t = ui.theme();
    const Rect content = ui.BeginModal(id, "Save Changes?", {460.0f, 150.0f});
    ui.LabelIn({content.x, content.y, content.w, 22.0f},
               "'" + m_closingEditor + "' has unsaved changes.", Color::RGBA(255, 255, 255, 255));
    const f32 bw = 104.0f, bh = Slate::Context::kModalButtonH, gap = 8.0f;
    const f32 by = content.Bottom() + t.space.lg + (Slate::Context::kModalFooterH - bh) * 0.5f;
    const Rect save{content.Right() - bw, by, bw, bh};
    const Rect discard{save.x - bw - gap, by, bw, bh};
    const Rect cancel{discard.x - bw - gap, by, bw, bh};
    auto close = [this] {
        const std::string path = m_closingEditor;
        if (m_closingWindow.rfind("input:", 0) == 0) {
            m_windows.Close(m_closingWindow);
            m_closingEditor.clear();
            m_closingWindow.clear();
            return;
        }
        if (m_closingWindow.rfind("labg:", 0) == 0) {
            m_windows.Close(m_closingWindow);
            m_closingEditor.clear();
            m_closingWindow.clear();
            return;
        }
        if (m_closingWindow == "xgraph") {
            m_windows.Close(m_closingWindow);  // onClosed discards the editor
            m_closingEditor.clear();
            m_closingWindow.clear();
            return;
        }
        if (m_closingWindow.rfind("lumex:", 0) == 0) {
            m_windows.Close(m_closingWindow);
            m_closingEditor.clear();
            m_closingWindow.clear();
            return;
        }
        if (m_closingWindow.rfind("mixer:", 0) == 0) {
            m_windows.Close(m_closingWindow);
            m_closingEditor.clear();
            m_closingWindow.clear();
            return;
        }
        for (const auto& e : m_materialEditors) {
            if (e->AssetPath() == path) e->ClosePopups();
        }
        if (!m_closingWindow.empty()) {
            m_windows.Close(m_closingWindow);  // onClosed queues the editor
        } else {
            m_dock.ClosePanel("mated:" + path);
            m_editorsToDelete.push_back("mated:" + path);
        }
        m_closingEditor.clear();
        m_closingWindow.clear();
    };
    if (ui.PrimaryButton(id ^ 0x5A5Eull, save, "Save")) {
        std::string err;
        const bool inputEditor = m_closingWindow.rfind("input:", 0) == 0;
        const bool xgraphEditor = m_closingWindow == "xgraph";
        const bool lumeXEditor = m_closingWindow.rfind("lumex:", 0) == 0;
        const bool mixerEditor = m_closingWindow.rfind("mixer:", 0) == 0;
        bool saved = false;
        if (lumeXEditor) {
            for (auto& editor : m_lumexEditors) {
                if (editor->AssetPath().generic_string() == m_closingEditor) {
                    saved = editor->SaveFile();
                    break;
                }
            }
            if (!saved) err = "the LumeX editor is not open";
        } else if (mixerEditor) {
            for (auto& editor : m_mixerEditors) {
                if (editor->AssetPath().generic_string() == m_closingEditor) {
                    saved = editor->SaveFile(&err);
                    break;
                }
            }
            if (!saved && err.empty()) err = "the Audio Mixer is not open";
        } else if (inputEditor) {
            saved = SaveInputMappingEditor(m_closingEditor, &err);
        } else if (xgraphEditor) {
            saved = m_xgraphEditor && m_xgraphEditor->SaveFile();
        } else if (IsGraphEditor(m_closingEditor)) {
            saved = SaveGraphEditor(m_closingEditor, &err);
        } else {
            saved = m_materials->Save(m_closingEditor, &err);
        }
        const char* saveCategory = mixerEditor ? "Audio"
                                   : lumeXEditor ? "LumeX"
                                   : inputEditor ? "Input"
                                                 : "Materials";
        if (saved) {
            LUMA_USER_INFO(saveCategory, "Saved '{}'", m_closingEditor);
            close();
        } else {
            LUMA_USER_ERROR(saveCategory, "Failed to save '{}': {}", m_closingEditor,
                            err.empty() ? "no output path was set" : err);
            m_closingEditor.clear();
            m_closingWindow.clear();
        }
        ui.CloseModal();
    } else if (ui.Button(id ^ 0xD15Cull, discard, "Don't Save")) {
        // Drop the in-memory edits: reload the asset from disk.
        if (m_closingWindow.rfind("labg:", 0) != 0 &&
            m_closingWindow.rfind("input:", 0) != 0 &&
            m_closingWindow.rfind("lumex:", 0) != 0 &&
            m_closingWindow.rfind("mixer:", 0) != 0 &&
            m_closingWindow != "xgraph") m_materials->Revert(m_closingEditor);
        close();
        ui.CloseModal();
    } else if (ui.Button(id ^ 0xCA9Cull, cancel, "Cancel") || ui.ModalDismissed(id)) {
        m_closingEditor.clear();
        m_closingWindow.clear();
        ui.CloseModal();
    }
    ui.EndModal();
}

std::string EditorScreen::UniqueMaterialPath(const std::string& desired) {
    // Taken = any material or instance file at that path, in any format
    // (MaterialLibrary::Exists only reads Phase-1 files).
    auto taken = [this](const std::string& p) {
        return m_assetPaths.ToFile(p, {"lmat", "lmatinst"}).has_value() || m_materials->Exists(p);
    };
    std::string path = desired;
    for (int n = 1; taken(path); ++n) path = desired + "_" + std::to_string(n);
    return path;
}

void EditorScreen::CreateMaterialAsset(const std::filesystem::path& folder) {
    const auto folderPath = m_assetPaths.ToVirtual(folder / "M_NewMaterial");
    if (!folderPath) {
        LUMA_USER_ERROR("Materials", "Materials can only be created inside the project content");
        return;
    }
    const std::string path = UniqueMaterialPath(*folderPath);
    // A graph material (current format): Material Output fed by the Default
    // Material's Base Color / Roughness parameters, ready for nodes.
    Material::GraphMaterial material = Material::GraphMaterial::MakeDefault();
    material.name = path.substr(path.find_last_of('/') + 1);
    m_materials->SetGraphMaterial(path, std::move(material));
    std::string err;
    if (!m_materials->SaveGraphAsset(path, &err)) {
        LUMA_USER_ERROR("Materials", "Could not create '{}': {}", path, err);
        m_materials->Revert(path);
        return;
    }
    m_assetRegistry.Scan();
    LUMA_USER_INFO("Materials", "Created '{}'", path);
    OpenMaterialEditor(path);
}

void EditorScreen::CreateXGraphAsset(const std::filesystem::path& folder) {
    const auto desired = m_assetPaths.ToVirtual(folder / "XG_NewGraph");
    if (!desired) {
        LUMA_USER_ERROR("XGraph", "XGraph blueprints can only be created inside project content");
        return;
    }
    std::string path = *desired;
    for (u32 suffix = 1;
         std::filesystem::is_regular_file(
             m_assetPaths.MakeFilePath(path, "lxgraph").value_or(std::filesystem::path{}));
         ++suffix) {
        path = *desired + "_" + std::to_string(suffix);
    }
    const auto file = m_assetPaths.MakeFilePath(path, "lxgraph");
    if (!file) {
        LUMA_USER_ERROR("XGraph", "Could not resolve XGraph path '{}'", path);
        return;
    }
    std::error_code ec;
    std::filesystem::create_directories(file->parent_path(), ec);
    if (ec) {
        LUMA_USER_ERROR("XGraph", "Could not create '{}': {}", file->parent_path().string(),
                        ec.message());
        return;
    }

    XGraph::Graph graph(1, file->stem().string(), XGraph::GraphContextKind::GameplayEventGraph);
    graph.AddNode(XGraph::NodeRegistry::Default(),
                  "xg.lifecycle_and_engine_events.begin_play", {80.0f, 120.0f});
    std::string err;
    if (!XGraph::GraphSerializer::SaveToFile(graph, file->string(), &err)) {
        LUMA_USER_ERROR("XGraph", "Could not create '{}': {}", path, err);
        return;
    }
    m_assetRegistry.Scan();
    LUMA_USER_INFO("XGraph", "Created XGraph Blueprint '{}'", path);
    OpenXGraphEditor(*file);
}

void EditorScreen::BeginCreateAnimationBlueprintAsset(const std::filesystem::path& folder) {
    m_animationBlueprintFolder = folder;
    m_animationBlueprintName = "NewAnimation";
    m_animationBlueprintSkeletonSearch.clear();
    m_selectedAnimationBlueprintSkeleton.clear();
    m_animationBlueprintSkeletonScroll = 0.0f;
    m_animationBlueprintSkeletons.clear();
    if (!m_skeletonPreviewMeshIndexBuilt) RebuildSkeletonPreviewMeshIndex();
    const auto skeletons = m_assetRegistry.FilterByType(AssetType::Skeleton);
    for (const AssetData* asset : skeletons) {
        if (!asset) continue;
        SkeletonPickerEntry entry;
        entry.id = asset->id;
        entry.nativePath = asset->packagePath;
        entry.virtualPath = m_assetPaths.ToVirtual(asset->packagePath).value_or("");
        entry.name = asset->assetName;
        entry.diskSize = asset->size;
        if (const AssetMetadata* metadata = m_assetRegistry.GetMetadata(asset->id)) {
            entry.assetFilePathLength = metadata->sourcePath.native().size();
            entry.cookingFilePathLength = metadata->nativePath.native().size();
        }
        const auto meshes = m_skeletonPreviewMeshesByAsset.find(ToString(asset->id));
        if (meshes != m_skeletonPreviewMeshesByAsset.end() && !meshes->second.empty()) {
            entry.previewMesh = meshes->second.front();
            entry.additionalPreviewMeshes.assign(meshes->second.begin() + 1, meshes->second.end());
        }
        m_animationBlueprintSkeletons.push_back(std::move(entry));
    }
    if (!m_animationBlueprintSkeletons.empty())
        m_selectedAnimationBlueprintSkeleton = m_animationBlueprintSkeletons.front().virtualPath;
    m_showAnimationBlueprintDialog = true;
}

bool EditorScreen::CreateAnimationBlueprintAsset(const std::filesystem::path& folder,
                                                  const std::string& skeletonAsset) {
    if (!m_assetPaths.ToFile(skeletonAsset, {"lskeleton"}).has_value()) {
        LUMA_USER_ERROR("Animation", "Select a valid Skeleton asset before creating an Animation Blueprint");
        return false;
    }
    std::string objectName = "ABP_" + m_animationBlueprintName;
    if (m_animationBlueprintName.empty() ||
        std::any_of(m_animationBlueprintName.begin(), m_animationBlueprintName.end(), [](unsigned char c) {
            return !std::isalnum(c) && c != '_';
        })) {
        LUMA_USER_ERROR("Animation", "Animation Blueprint names may contain only letters, numbers, and underscores");
        return false;
    }
    const auto desired = m_assetPaths.ToVirtual(folder / objectName);
    if (!desired) {
        LUMA_USER_ERROR("Animation", "Animation blueprints can only be created inside project content");
        return false;
    }
    std::string path = *desired;
    for (u32 suffix = 1; std::filesystem::is_regular_file(m_assetPaths.MakeFilePath(path, "labg").value_or(std::filesystem::path{})); ++suffix)
        path = *desired + "_" + std::to_string(suffix);
    const auto file = m_assetPaths.MakeFilePath(path, "labg");
    if (!file) { LUMA_USER_ERROR("Animation", "Could not resolve LABG path '{}'", path); return false; }
    std::error_code ec;
    std::filesystem::create_directories(file->parent_path(), ec);
    std::ofstream out(*file, std::ios::binary | std::ios::trunc);
    if (ec || !out) { LUMA_USER_ERROR("Animation", "Could not create '{}'", path); return false; }
    MaterialGraph::Graph graph;
    graph.Find(graph.OutputNode())->properties["skeletonAsset"] = MaterialGraph::PropertyValue(skeletonAsset);
    out << Material::GraphToJsonText(graph);
    out.close();
    if (!out) { LUMA_USER_ERROR("Animation", "Could not finish writing '{}'", path); return false; }
    m_assetRegistry.Scan();
    return OpenAnimationBlueprintEditor(path);
}

void EditorScreen::DrawAnimationBlueprintCreationDialog(Slate::Context& ui) {
    if (!m_showAnimationBlueprintDialog) return;
    const u64 id = Slate::Context::ID("animationblueprint.create");
    const Rect content = ui.BeginModal(id, "Create Animation Blueprint", {408.0f, 460.0f},
                                       m_icons.tabDetails, true, false);
    const f32 gap = 8.0f;
    // Keep the asset chooser compact and menu-like, matching the graph action
    // palette: a clear section heading, inline search, divider, and scrollable
    // selectable rows inside one dark bordered panel.
    const f32 pickerH = std::max(150.0f, content.h - 72.0f);
    const Rect picker{content.x, content.y, content.w, pickerH};
    const Rect pickerHeader{picker.x + 8.0f, picker.y + 2.0f, picker.w - 16.0f, 22.0f};
    ui.LabelIn(pickerHeader, "Skeleton Assets", ui.theme().textDim);
    const Rect search{picker.x + 4.0f, pickerHeader.Bottom() + 2.0f, picker.w - 8.0f, 24.0f};
    ui.SearchBox(id ^ 0x53u, search, m_animationBlueprintSkeletonSearch, "Search Skeleton Assets");
    const f32 listY = search.Bottom() + 5.0f;
    ui.Panel({picker.x + 2.0f, listY - 3.0f, picker.w - 4.0f, 1.0f}, ui.theme().separator);
    std::string needle = m_animationBlueprintSkeletonSearch;
    std::transform(needle.begin(), needle.end(), needle.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    std::vector<const SkeletonPickerEntry*> rows;
    for (const SkeletonPickerEntry& asset : m_animationBlueprintSkeletons) {
        std::string searchable = asset.name + " " + asset.virtualPath;
        std::transform(searchable.begin(), searchable.end(), searchable.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (needle.empty() || searchable.find(needle) != std::string::npos)
            rows.push_back(&asset);
    }
    const f32 rowH = 50.0f;
    const Rect listBody{picker.x + 2.0f, listY, picker.w - 4.0f, picker.Bottom() - listY - 4.0f};
    const f32 maxScroll = std::max(0.0f, static_cast<f32>(rows.size()) * rowH - listBody.h);
    m_animationBlueprintSkeletonScroll = std::clamp(m_animationBlueprintSkeletonScroll, 0.0f, maxScroll);
    if (listBody.Contains(ui.mouse()) && ui.scrollDelta() != 0.0f)
        m_animationBlueprintSkeletonScroll = std::clamp(m_animationBlueprintSkeletonScroll - ui.scrollDelta() * rowH * 2.0f, 0.0f, maxScroll);
    ui.PushClip(listBody);
    if (rows.empty()) {
        const std::string message = m_animationBlueprintSkeletons.empty() ? "No Skeleton assets found in the project." : "No skeletons match this search.";
        ui.LabelIn(listBody.Inset(12.0f, 12.0f), message, ui.theme().textDim);
    } else {
        for (usize index = 0; index < rows.size(); ++index) {
            const SkeletonPickerEntry& entry = *rows[index];
            const Rect row{listBody.x + 4.0f, listBody.y + static_cast<f32>(index) * rowH - m_animationBlueprintSkeletonScroll,
                           listBody.w - 8.0f, rowH - 2.0f};
            const bool selected = entry.virtualPath == m_selectedAnimationBlueprintSkeleton;
            if (row.Bottom() < listBody.y || row.y > listBody.Bottom()) continue;
            const u64 rowId = id ^ (0x100u + index);
            if (ui.Selectable(rowId, row, "", selected))
                m_selectedAnimationBlueprintSkeleton = entry.virtualPath;
            const TextureHandle thumbnail = m_renderer
                ? static_cast<TextureHandle>(m_contentBrowser.GetThumbnailTexture(entry.id, entry.nativePath, m_renderer, m_jobs))
                : 0;
            const Rect image{row.x + 5.0f, row.y + 5.0f, row.h - 10.0f, row.h - 10.0f};
            if (thumbnail) ui.Image(thumbnail, image);
            else {
                ui.PanelRounded(image, ui.theme().surface3, ui.theme().radius.sm);
                Slate::DrawIcon(ui, {image.x + 11.0f, image.y + 11.0f, image.w - 22.0f, image.h - 22.0f},
                                Slate::Icon::SkeletalMesh, ui.theme().textDim);
            }
            ui.LabelIn({image.Right() + 10.0f, row.y, row.Right() - image.Right() - 12.0f, row.h},
                       entry.name, selected ? ui.theme().selectionText : ui.theme().text);

            auto sizeText = [](u64 bytes) {
                char text[48]{};
                if (bytes >= 1024ull * 1024ull)
                    std::snprintf(text, sizeof(text), "%.2f MiB", static_cast<double>(bytes) / (1024.0 * 1024.0));
                else if (bytes >= 1024ull)
                    std::snprintf(text, sizeof(text), "%.1f KiB", static_cast<double>(bytes) / 1024.0);
                else std::snprintf(text, sizeof(text), "%llu bytes", static_cast<unsigned long long>(bytes));
                return std::string(text);
            };
            std::string extra = "None";
            if (!entry.additionalPreviewMeshes.empty()) {
                extra.clear();
                for (const std::string& mesh : entry.additionalPreviewMeshes)
                    extra += (extra.empty() ? "" : ", ") + mesh;
            }
            std::string folderPath = entry.virtualPath;
            if (const usize slash = folderPath.find_last_of('/'); slash != std::string::npos)
                folderPath.resize(slash);
            const std::string details = entry.name + "\nSkeleton\n\nPath: " + folderPath +
                "\nAsset Filepath Length: " + std::to_string(entry.assetFilePathLength) +
                "\nCooking Filepath Length: " + std::to_string(entry.cookingFilePathLength) +
                "\nDisk Size: " + sizeText(entry.diskSize) +
                "\nAdditional Preview Skeletal Meshes: " + extra +
                "\nPreview Skeletal Mesh: " + (entry.previewMesh.empty() ? std::string("None") : entry.previewMesh);
            ui.Tooltip(rowId ^ 0x7700u, row, details);
        }
    }
    ui.PopClip();

    const f32 nameY = picker.Bottom() + 8.0f;
    ui.LabelIn({content.x, nameY, 58.0f, 28.0f}, "Name", ui.theme().text);
    ui.LabelIn({content.x + 62.0f, nameY, 44.0f, 28.0f}, "ABP_", ui.theme().accent);
    ui.TextField(id ^ 0x56u, {content.x + 106.0f, nameY, content.w - 106.0f, 28.0f},
                 m_animationBlueprintName, "AnimationBlueprintName");

    const f32 buttonW = 110.0f, buttonH = Slate::Context::kModalButtonH;
    const f32 buttonY = content.Bottom() + ui.theme().space.lg +
                        (Slate::Context::kModalFooterH - buttonH) * 0.5f;
    const Rect cancel{content.Right() - buttonW, buttonY, buttonW, buttonH};
    const Rect create{cancel.x - buttonW - gap, buttonY, buttonW, buttonH};
    const bool dismissed = ui.ModalDismissed(id);
    if (ui.PrimaryButton(id ^ 0x54u, create, "Create")) {
        const bool validName = !m_animationBlueprintName.empty() &&
            std::none_of(m_animationBlueprintName.begin(), m_animationBlueprintName.end(), [](unsigned char c) {
                return !std::isalnum(c) && c != '_';
            });
        if (!m_selectedAnimationBlueprintSkeleton.empty() && validName) {
            if (CreateAnimationBlueprintAsset(m_animationBlueprintFolder, m_selectedAnimationBlueprintSkeleton)) {
                m_showAnimationBlueprintDialog = false;
                ui.CloseModal();
            }
        }
    } else if (ui.Button(id ^ 0x55u, cancel, "Cancel") || dismissed) {
        m_showAnimationBlueprintDialog = false;
        ui.CloseModal();
    }
    if (m_selectedAnimationBlueprintSkeleton.empty())
        ui.LabelIn({content.x, create.y, 220.0f, buttonH}, "Select a skeleton to continue.", ui.theme().warning);
    else if (m_animationBlueprintName.empty() || std::any_of(m_animationBlueprintName.begin(), m_animationBlueprintName.end(), [](unsigned char c) {
                 return !std::isalnum(c) && c != '_';
             }))
        ui.LabelIn({content.x, create.y, 220.0f, buttonH}, "Use letters, numbers, and underscores.", ui.theme().warning);
    ui.EndModal();
}

void EditorScreen::CreateMaterialInstanceAsset(const std::string& parent,
                                               const std::filesystem::path& folder) {
    std::string base = parent.substr(parent.find_last_of('/') + 1);
    if (base.rfind("MI_", 0) == 0) base = base.substr(3);
    if (base.rfind("M_", 0) == 0) base = base.substr(2);
    const auto desired = m_assetPaths.ToVirtual(folder / ("MI_" + base));
    if (!desired || !m_materials->Exists(parent)) {
        LUMA_USER_ERROR("Materials", "Cannot create an instance of '{}' here", parent);
        return;
    }
    Material::MaterialInstance instance;
    instance.parent = parent;
    const std::string path = m_materials->CreateInMemoryInstance(*desired, instance);
    instance.name = path.substr(path.find_last_of('/') + 1);
    m_materials->SetInstance(path, instance);
    std::string err;
    if (!m_materials->Save(path, &err)) {
        LUMA_USER_ERROR("Materials", "Could not create '{}': {}", path, err);
        m_materials->Revert(path);
        return;
    }
    m_assetRegistry.Scan();
    LUMA_USER_INFO("Materials", "Created '{}' (instance of '{}')", path, parent);
    OpenMaterialEditor(path);
}

void EditorScreen::CreateMaterialFromTextures(const std::filesystem::path& texture) {
    const auto clicked = m_assetPaths.ToVirtual(texture);
    if (!clicked) return;
    // The texture set: textures in the same folder sharing the clicked
    // texture's name prefix (the part before its role token).
    const auto probe = Material::BuildMaterialFromTextures({*clicked});
    std::string prefix = probe.suggestedName.substr(2);  // drop "M_"
    std::transform(prefix.begin(), prefix.end(), prefix.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    std::vector<std::string> set;
    for (const AssetData* a :
         m_assetRegistry.Filter(AssetType::Texture, texture.parent_path(), {})) {
        if (a->packagePath.parent_path() != texture.parent_path()) continue;
        std::string name = a->assetName;
        std::transform(name.begin(), name.end(), name.begin(),
                       [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
        const bool inSet = name.find(prefix) != std::string::npos;
        if (!inSet && a->packagePath != texture) continue;
        if (auto vp = m_assetPaths.ToVirtual(a->packagePath)) set.push_back(*vp);
    }
    // Build a clean node graph: one Texture Sample per detected map, wired
    // straight to the Material Output — not the full default template graph.
    auto result = Material::BuildGraphMaterialFromTextures(set);
    for (const std::string& ignored : result.ignored) {
        LUMA_USER_WARN("Materials", "'{}' matched no material input and was left out", ignored);
    }
    for (const std::string& redundant : result.redundant) {
        LUMA_USER_INFO("Materials", "'{}' was not used: the set already has a better map for it",
                       redundant);
    }
    const auto desired = m_assetPaths.ToVirtual(texture.parent_path() / result.suggestedName);
    if (!desired) return;
    const std::string path = UniqueMaterialPath(*desired);
    result.material.name = path.substr(path.find_last_of('/') + 1);
    m_materials->SetGraphMaterial(path, std::move(result.material));
    std::string err;
    if (!m_materials->SaveGraphAsset(path, &err)) {
        LUMA_USER_ERROR("Materials", "Could not create '{}': {}", path, err);
        m_materials->Revert(path);
        return;
    }
    m_assetRegistry.Scan();
    LUMA_USER_INFO("Materials", "Created '{}' from {} texture(s)", path,
                   set.size() - result.ignored.size() - result.redundant.size());
    OpenMaterialEditor(path);
}

std::optional<Editor::Panels::PlacementHit> EditorScreen::PickSurface(const Math::Vec3& origin,
                                                                     const Math::Vec3& dir) const {
    using namespace Math;
    auto& reg = const_cast<Scene&>(ActiveScene()).Registry();
    auto transformPoint = [](const Mat4& m, const Vec3& p) {
        return Vec3(m.m[0] * p.x + m.m[4] * p.y + m.m[8] * p.z + m.m[12],
                    m.m[1] * p.x + m.m[5] * p.y + m.m[9] * p.z + m.m[13],
                    m.m[2] * p.x + m.m[6] * p.y + m.m[10] * p.z + m.m[14]);
    };
    auto transformDir = [](const Mat4& m, const Vec3& v) {
        return Vec3(m.m[0] * v.x + m.m[4] * v.y + m.m[8] * v.z,
                    m.m[1] * v.x + m.m[5] * v.y + m.m[9] * v.z,
                    m.m[2] * v.x + m.m[6] * v.y + m.m[10] * v.z);
    };
    std::optional<Editor::Panels::PlacementHit> best;
    f32 bestDistance = 1e30f;
    auto view = reg.view<const TransformComponent, const MeshRendererComponent>();
    for (Entity e : view) {
        if (reg.all_of<EditorHiddenComponent>(e)) continue;
        const auto& tf = view.get<const TransformComponent>(e);
        const auto& mr = view.get<const MeshRendererComponent>(e);
        Vec3 lo{-0.5f, -0.5f, -0.5f}, hi{0.5f, 0.5f, 0.5f};
        if (mr.UsesMeshAsset()) {
            const SceneRender::MeshBounds* bounds = m_bridge.Bounds(mr.mesh);
            if (!bounds) continue;
            lo = bounds->min;
            hi = bounds->max;
        } else if (mr.primitive == MeshPrimitive::Plane) {
            lo.y = hi.y = 0.0f;  // the plane's surface
        }
        const Mat4 model = tf.Matrix();
        const Mat4 inv = Inverse(model);
        const auto local = Editor::Panels::RayAabb(transformPoint(inv, origin), transformDir(inv, dir), lo, hi);
        if (!local) continue;
        const Vec3 world = transformPoint(model, local->point);
        const Vec3 d = world - origin;
        const f32 distance = Dot(d, d);
        if (distance < bestDistance) {
            bestDistance = distance;
            Vec3 n = transformDir(model, local->normal);
            const f32 len = std::sqrt(Dot(n, n));
            best = Editor::Panels::PlacementHit{world, len > 1e-6f ? n * (1.0f / len) : Vec3(0, 1, 0)};
        }
    }
    return best;
}

Import::PlacementTransform EditorScreen::PlacementOf(const std::string& assetPath) const {
    if (const auto file = m_assetPaths.ToFile(assetPath)) {
        if (const auto meta = Import::ReadMetadata(*file)) return meta->placement;
    }
    return {};
}

std::optional<Math::Vec3> EditorScreen::MeshDropPosition(const Math::Vec3& origin, const Math::Vec3& dir,
                                                         const std::string& mesh) {
    if (SceneRenderer* sceneRenderer = m_renderer ? m_renderer->GetSceneRenderer() : nullptr) {
        m_bridge.EnsureMesh(mesh, *sceneRenderer, m_assetPaths, &m_assetRegistry);
    }
    const SceneRender::MeshBounds* bounds = m_bridge.Bounds(mesh);
    Editor::Panels::MeshPlacementInput in;
    in.rayOrigin = origin;
    in.rayDir = dir;
    in.hit = PickSurface(origin, dir);
    const Import::PlacementTransform placement = PlacementOf(mesh);
    if (bounds) {
        // Rest the mesh as it will be placed (the asset's rotation and scale).
        Editor::Panels::PlacedBounds(bounds->min, bounds->max, placement.rotation, placement.scale, in.boundsMin,
                                     in.boundsMax);
    }
    in.snap = m_gizmo.Snap().translate;
    in.snapStep = m_gizmo.Snap().translateStep;
    if (!bounds) return std::nullopt;  // not loaded (or failed): nothing to rest
    return Editor::Panels::ComputeMeshPlacement(in) + placement.position;
}

void EditorScreen::PreviewMeshDrop(const Math::Vec3& origin, const Math::Vec3& dir,
                                   const std::string& mesh) {
    if (const auto position = MeshDropPosition(origin, dir, mesh)) {
        TransformComponent xf;
        const Import::PlacementTransform placement = PlacementOf(mesh);
        xf.position = *position;
        xf.rotationEuler = placement.rotation;
        xf.scale = placement.scale;
        m_bridge.SetPlacementPreview(mesh, xf.Matrix());
    } else {
        m_bridge.ClearPlacementPreview();
    }
}

void EditorScreen::DropMesh(const Math::Vec3& origin, const Math::Vec3& dir, const std::string& mesh) {
    m_bridge.ClearPlacementPreview();
    // A mesh that fails to load is still placed (it draws its primitive and
    // the bridge warns once), on the surface under the cursor.
    Math::Vec3 position;
    if (const auto placed = MeshDropPosition(origin, dir, mesh)) {
        position = *placed;
    } else {
        Editor::Panels::MeshPlacementInput in;
        in.rayOrigin = origin;
        in.rayDir = dir;
        in.hit = PickSurface(origin, dir);
        in.boundsMin = {-0.5f, -0.5f, -0.5f};
        in.boundsMax = {0.5f, 0.5f, 0.5f};
        position = Editor::Panels::ComputeMeshPlacement(in);
    }
    const bool skeletal = m_assetPaths.ToFile(mesh, {"lskmesh"}).has_value();
    std::vector<std::string> additionalParts;
    if (skeletal) {
        const auto selectedFile = m_assetPaths.ToFile(mesh, {"lskmesh"});
        std::string error;
        const auto selectedData = selectedFile
                                      ? LumaSkinnedMeshIO::ReadSkinnedMesh(*selectedFile, &error)
                                      : std::nullopt;
        if (!selectedData) {
            LUMA_USER_WARN("Skeletal Meshes", "Could not inspect '{}' for assembly parts: {}",
                           mesh, selectedFile ? error : "asset file not found");
        }
        if (selectedData && selectedData->skin.skeletonAsset.IsValid()) {
            for (const AssetData* asset : m_assetRegistry.FilterByType(AssetType::SkeletalMesh)) {
                const auto virtualPath = m_assetPaths.ToVirtual(asset->packagePath);
                if (!virtualPath || *virtualPath == mesh) continue;
                const auto partFile = m_assetPaths.ToFile(*virtualPath, {"lskmesh"});
                if (!partFile) continue;
                error.clear();
                const auto partData = LumaSkinnedMeshIO::ReadSkinnedMesh(*partFile, &error);
                if (!partData) {
                    LUMA_USER_WARN("Skeletal Meshes",
                                   "Could not inspect '{}' while assembling '{}': {}",
                                   *virtualPath, mesh, error);
                    continue;
                }
                if (partData && partData->skin.skeletonAsset == selectedData->skin.skeletonAsset) {
                    additionalParts.push_back(*virtualPath);
                }
            }
        }
    }
    std::sort(additionalParts.begin(), additionalParts.end());
    std::string baseName = Editor::Panels::AssetNameOf(mesh);
    if (!additionalParts.empty()) {
        const auto selectedFile = m_assetPaths.ToFile(mesh, {"lskmesh"});
        if (selectedFile) {
            if (const auto metadata = Import::ReadMetadata(*selectedFile);
                metadata && !metadata->sourceFile.empty()) {
                const std::string sourceName = std::filesystem::path(metadata->sourceFile).stem().string();
                if (!sourceName.empty()) baseName = sourceName;
            }
        }
    }
    const std::string name = UniqueEntityName(ActiveScene(), baseName);
    const Entity e = ActiveScene().CreateEntity(name);
    // The asset's placement transform: offset (in the drop position), rotation, scale.
    const Import::PlacementTransform placement = PlacementOf(mesh);
    auto& xf = ActiveScene().Registry().get<TransformComponent>(e);
    xf.position = position;
    xf.rotationEuler = placement.rotation;
    xf.scale = placement.scale;
    auto& mr = ActiveScene().Registry().emplace<MeshRendererComponent>(e);
    Editor::Panels::AssignStaticMesh(mr, mesh, skeletal);
    mr.additionalSkeletalMeshes = std::move(additionalParts);
    if (skeletal) {
        ActiveScene().Registry().emplace<AnimationPlayerComponent>(e);

        const auto selectedFile = m_assetPaths.ToFile(mesh, {"lskmesh"});
        std::string error;
        const auto skinnedData = selectedFile
                                     ? LumaSkinnedMeshIO::ReadSkinnedMesh(*selectedFile, &error)
                                     : std::nullopt;
        const AssetData* skeletonAsset = skinnedData
                                             ? m_assetRegistry.LookupByMetadataGuid(
                                                   skinnedData->skin.skeletonAsset)
                                             : nullptr;
        if (skeletonAsset == nullptr && skinnedData) {
            skeletonAsset = m_assetRegistry.Lookup(skinnedData->skin.skeletonAsset);
        }
        const auto skeletonPath = skeletonAsset
                                      ? m_assetPaths.ToVirtual(skeletonAsset->packagePath)
                                      : std::nullopt;
        const auto skeleton = skeletonAsset
                                  ? LumaSkeletonIO::ReadSkeleton(skeletonAsset->packagePath)
                                  : std::nullopt;
        if (skeleton && skeletonPath) {
            std::vector<Entity> jointEntities;
            jointEntities.reserve(skeleton->joints.size());
            for (usize index = 0; index < skeleton->joints.size(); ++index) {
                const LumaJoint& joint = skeleton->joints[index];
                const Entity jointEntity = ActiveScene().CreateEntity(joint.name);
                auto& jointComponent = ActiveScene().Registry().emplace<SkeletonJointComponent>(jointEntity);
                jointComponent.skeletonAsset = *skeletonPath;
                jointComponent.jointIndex = static_cast<u32>(index);

                TransformComponent& jointTransform =
                    ActiveScene().Registry().get<TransformComponent>(jointEntity);
                Math::Quat rotation;
                if (Math::DecomposeTRS(joint.localBindTransform, jointTransform.position,
                                       rotation, jointTransform.scale)) {
                    jointTransform.rotationEuler = Math::EulerYXZDegrees(rotation);
                }

                const Entity parent = joint.parentIndex < 0
                                          ? e
                                          : jointEntities[static_cast<usize>(joint.parentIndex)];
                SetParent(ActiveScene(), jointEntity, parent);
                jointEntities.push_back(jointEntity);
            }
        } else {
            LUMA_USER_WARN("Skeleton", "Could not create Outliner joint hierarchy for '{}': {}",
                           mesh, error.empty() ? "skeleton asset is unavailable" : error);
        }
    }
    SelectOnly(e);
    if (skeletal) {
        LUMA_USER_INFO("Level", "Placed '{}' with {} skeletal mesh part(s)", name,
                       mr.additionalSkeletalMeshes.size() + 1);
    } else {
        LUMA_USER_INFO("Level", "Placed '{}'", name);
    }
}

void EditorScreen::OpenPluginsWindow() {
    const std::string id = EditorPlugins::kPluginsWindowId;
    if (m_windows.Has(id)) {
        m_windows.Focus(id);
        return;
    }
    // Artwork and the Window menu's actions.
    m_pluginsWindow.brandFont = BrandFont();
    m_pluginsWindow.logo = m_icons.brandLogo;
    m_pluginsWindow.defaultPluginIcon = m_icons.pluginCard ? m_icons.pluginCard : m_icons.tabPlugins;
    m_pluginsWindow.loadImage = [this](const std::filesystem::path& file) -> TextureHandle {
        if (!m_renderer) return 0;
        const TextureHandle texture = Slate::LoadImage(*m_renderer, file.string()).texture;
        if (texture) Slate::MarkFullColorTexture(texture);  // plugin artwork keeps its colours
        return texture;
    };
    m_pluginsWindow.onDock = [this, id] { m_windows.Dock(id); };
    m_pluginsWindow.onFloat = [this, id] { m_windows.Float(id); };
    m_pluginsWindow.onMinimize = [this, id] { m_windows.Minimize(id); };
    m_pluginsWindow.onClose = [this, id] { m_windows.RequestClose(id); };
    Editor::AssetWindowDesc desc;
    desc.id = id;
    desc.title = "Plugins";
    desc.icon = m_icons.tabPlugins;
    desc.draw = [this](Slate::Context& ui, const Rect& area) {
        m_pluginsWindow.Draw(ui, area, m_plugins, m_project ? &*m_project : nullptr, &m_authoringScene);
    };
    desc.requestClose = [] { return true; };
    m_windows.Open(std::move(desc), m_windowWorkArea);
}

const Slate::Font* EditorScreen::BrandFont() {
    if (!m_pluginsBrandFont && m_renderer) {
        // The single "LUMA ___" brand face, shared by every window (Material,
        // Plugins, Code, Animation Blueprint, Rig Builder, Canvas) so the mark
        // reads at one size and style everywhere. RubikIso, 64px (the Material
        // Editor's original size).
        std::filesystem::path editorRoot =
            std::filesystem::path(m_uiFontPath).parent_path().parent_path().parent_path();
        std::error_code ec;
        if (!std::filesystem::exists(editorRoot / "Fonts/RubikIso", ec)) editorRoot = "Content/Editor";
        auto font = std::make_unique<Slate::Font>();
        if (font->LoadFromFile(*m_renderer, (editorRoot / "Fonts/RubikIso/RubikIso-Regular.ttf").string(), 64.0f)) {
            m_pluginsBrandFont = std::move(font);
        }
    }
    return m_pluginsBrandFont.get();
}

void EditorScreen::OpenCodeEditor() {
    const std::string id = CodeEditor::kCodeEditorWindowId;
    if (m_windows.Has(id)) {
        m_windows.Focus(id);
        return;
    }
    m_codeEditor.brandFont = BrandFont();
    m_codeEditor.logo = m_icons.brandLogo;
    if (m_project) m_codeEditor.SetProjectRoot(m_project->RootDir());
    m_codeEditor.onPythonCompleted = [this](const CodeEditor::ScriptExecutionContext& context,
                                            const CodeEditor::ScriptExecutionResult& result) {
        if (result.cancelled || context.commandFile.empty()) return;
        std::ifstream commands(context.commandFile);
        if (!commands) {
            LUMA_USER_ERROR("PythonMaterials",
                            "Python execution did not produce its editor command file for '{}'.",
                            context.script.string());
            return;
        }
        for (std::string line; std::getline(commands, line);) {
            if (line.empty()) continue;
            std::string parseError;
            const auto command = ParseJson(line, &parseError);
            if (!command || !command->IsObject()) continue;
            const auto* op = command->Find("op");
            if (!op || op->AsString() != "create_material") continue;
            const std::string virtualPath = command->Find("path")
                                                ? command->Find("path")->AsString()
                                                : std::string{};
            if (virtualPath.empty()) continue;

            Material::GraphMaterial material;
            material.name = command->Find("name")
                                ? command->Find("name")->AsString()
                                : virtualPath.substr(virtualPath.find_last_of('/') + 1);
            bool settingsValid = true;
            auto rejectSetting = [&](std::string_view key, const std::string& reason) {
                settingsValid = false;
                LUMA_USER_ERROR("PythonMaterials",
                                "Rejected material '{}' setting '{}': {}",
                                virtualPath, std::string(key), reason);
            };
            auto parseEnum = [&]<typename Enum>(
                                 const SerialValue& value, std::string_view key, Enum& target,
                                 std::initializer_list<std::pair<std::string_view, Enum>> choices) {
                std::string validValues;
                for (const auto& choice : choices) {
                    if (!validValues.empty()) validValues += ", ";
                    validValues += choice.first;
                }
                if (!value.IsString()) {
                    rejectSetting(key, "expected a string; valid values: " + validValues);
                    return;
                }
                const std::string requested = value.AsString();
                for (const auto& [name, parsed] : choices) {
                    if (requested == name) {
                        target = parsed;
                        return;
                    }
                }
                rejectSetting(key, "invalid value '" + requested + "'; valid values: " + validValues);
            };
            if (const SerialValue* settings = command->Find("settings")) {
                if (!settings->IsObject()) {
                    rejectSetting("settings", "expected an object");
                } else {
                    for (const SerialValue::Member& setting : settings->Members()) {
                        const std::string& key = setting.first;
                        const SerialValue& value = setting.second;
                        if (key == "domain") {
                            parseEnum(value, key, material.settings.domain,
                                      {{"Surface", Material::MaterialDomain::Surface},
                                       {"PostProcess", Material::MaterialDomain::PostProcess}});
                        } else if (key == "blendMode") {
                            parseEnum(value, key, material.settings.blendMode,
                                      {{"Opaque", Material::BlendMode::Opaque},
                                       {"Masked", Material::BlendMode::Masked},
                                       {"Translucent", Material::BlendMode::Translucent},
                                       {"Additive", Material::BlendMode::Additive},
                                       {"Modulate", Material::BlendMode::Modulate}});
                        } else if (key == "shadingModel") {
                            parseEnum(value, key, material.settings.shadingModel,
                                      {{"DefaultLit", Material::ShadingModel::DefaultLit},
                                       {"Unlit", Material::ShadingModel::Unlit},
                                       {"Subsurface", Material::ShadingModel::Subsurface},
                                       {"ClearCoat", Material::ShadingModel::ClearCoat},
                                       {"TwoSidedFoliage", Material::ShadingModel::TwoSidedFoliage}});
                        } else if (key == "twoSided") {
                            if (!value.IsBool()) rejectSetting(key, "expected a bool");
                            else material.settings.twoSided = value.AsBool();
                        } else if (key == "opacityMaskClip") {
                            const f64 clip = value.AsFloat();
                            if (!value.IsNumber() || !std::isfinite(clip) || clip < 0.0 || clip > 1.0) {
                                rejectSetting(key, "expected a finite number between 0.0 and 1.0");
                            } else {
                                material.settings.opacityMaskClip = static_cast<f32>(clip);
                            }
                        } else if (key == "translucencyLighting") {
                            parseEnum(value, key, material.settings.translucencyLighting,
                                      {{"SurfacePerPixel", Material::TranslucencyLighting::SurfacePerPixel},
                                       {"Unlit", Material::TranslucencyLighting::Unlit}});
                        } else if (key == "refraction") {
                            parseEnum(value, key, material.settings.refraction,
                                      {{"None", Material::RefractionMethod::None},
                                       {"IndexOfRefraction", Material::RefractionMethod::IndexOfRefraction},
                                       {"PixelOffset", Material::RefractionMethod::PixelOffset}});
                        } else if (key == "postProcessLocation") {
                            parseEnum(value, key, material.settings.ppLocation,
                                      {{"BeforeTonemapping", Material::PostProcessLocation::BeforeTonemapping},
                                       {"AfterTonemapping", Material::PostProcessLocation::AfterTonemapping}});
                        } else if (key == "postProcessPriority") {
                            if (!value.IsInt()) {
                                rejectSetting(key, "expected a 32-bit integer");
                            } else {
                                const i64 priority = value.AsInt();
                                if (priority < std::numeric_limits<i32>::min() ||
                                    priority > std::numeric_limits<i32>::max()) {
                                    rejectSetting(key, "integer is outside the 32-bit range");
                                } else {
                                    material.settings.ppPriority = static_cast<i32>(priority);
                                }
                            }
                        } else {
                            rejectSetting(key, "unknown material setting");
                        }
                    }
                }
            }
            if (!settingsValid) continue;

            const SerialValue* nodes = command->Find("nodes");
            if (nodes && nodes->IsArray()) {
                for (const SerialValue& nodeJson : nodes->Elements()) {
                    if (!nodeJson.IsObject()) continue;
                    const auto* idValue = nodeJson.Find("id");
                    const auto* typeValue = nodeJson.Find("type");
                    if (!idValue || !typeValue) continue;
                    const u64 id = static_cast<u64>(idValue->AsInt());
                    const std::string type = typeValue->AsString();
                    Math::Vec2 position{0.0f, 0.0f};
                    if (const SerialValue* positionJson = nodeJson.Find("position");
                        positionJson && positionJson->IsArray() && positionJson->Size() >= 2) {
                        position.x = static_cast<f32>(positionJson->At(0).AsFloat());
                        position.y = static_cast<f32>(positionJson->At(1).AsFloat());
                    }
                    if (!material.graph.AddNodeWithId(id, type, position)) continue;
                    MaterialGraph::Node* node = material.graph.Find(id);
                    if (!node) continue;
                    if (const SerialValue* properties = nodeJson.Find("properties");
                        properties && properties->IsObject()) {
                        for (const SerialValue::Member& property : properties->Members()) {
                            const SerialValue& value = property.second;
                            if (value.IsBool()) {
                                node->properties[property.first] = MaterialGraph::PropertyValue(value.AsBool());
                            } else if (value.IsInt()) {
                                node->properties[property.first] = MaterialGraph::PropertyValue(value.AsInt());
                            } else if (value.IsNumber()) {
                                node->properties[property.first] = MaterialGraph::PropertyValue(value.AsFloat());
                            } else if (value.IsString()) {
                                node->properties[property.first] =
                                    MaterialGraph::PropertyValue(value.AsString());
                            } else if (value.IsArray() && value.Size() >= 4) {
                                node->properties[property.first] = MaterialGraph::PropertyValue(
                                    Math::Vec4{static_cast<f32>(value.At(0).AsFloat()),
                                               static_cast<f32>(value.At(1).AsFloat()),
                                               static_cast<f32>(value.At(2).AsFloat()),
                                               static_cast<f32>(value.At(3).AsFloat())});
                            }
                        }
                    }
                }
            }

            const SerialValue* links = command->Find("links");
            if (links && links->IsArray()) {
                for (const SerialValue& link : links->Elements()) {
                    if (!link.IsObject()) continue;
                    const SerialValue* from = link.Find("from");
                    const SerialValue* to = link.Find("to");
                    if (!from || !to || !from->IsArray() || !to->IsArray() ||
                        from->Size() < 2 || to->Size() < 2) continue;
                    std::string error;
                    material.graph.Connect(
                        {static_cast<u64>(from->At(0).AsInt()),
                         static_cast<u32>(from->At(1).AsInt())},
                        {static_cast<u64>(to->At(0).AsInt()),
                         static_cast<u32>(to->At(1).AsInt())},
                        &error);
                }
            }
            if (!material.graph.FindCycle().empty()) {
                LUMA_USER_ERROR("PythonMaterials",
                                "Rejected material '{}' because its graph contains a cycle.",
                                virtualPath);
                continue;
            }

            m_materials->SetGraphMaterial(virtualPath, material);
            std::string saveError;
            if (!m_materials->SaveGraphAsset(virtualPath, &saveError)) {
                LUMA_USER_ERROR("PythonMaterials",
                                "Could not save generated material '{}': {}",
                                virtualPath, saveError);
                continue;
            }
            const auto materialFile = m_assetPaths.MakeFilePath(virtualPath, "lmat");
            if (!materialFile) {
                LUMA_USER_ERROR("PythonMaterials",
                                "Could not resolve the generated material path '{}'.",
                                virtualPath);
                continue;
            }
            for (const auto& root : m_assetRegistry.Roots()) {
                const auto relativeParent =
                    materialFile->parent_path().lexically_relative(root);
                if (relativeParent.empty() || relativeParent == "." ||
                    *relativeParent.begin() == "..") {
                    continue;
                }
                std::filesystem::path folder = root;
                for (const auto& segment : relativeParent) {
                    if (segment == ".") continue;
                    folder /= segment;
                    m_assetRegistry.RefreshPath(folder);
                }
                break;
            }
            m_assetRegistry.RefreshPath(*materialFile);
            LUMA_USER_INFO("PythonMaterials", "Generated material '{}'.", virtualPath);
        }
        std::error_code ec;
        std::filesystem::remove(context.commandFile, ec);
    };
    m_codeEditor.onDock = [this, id] { m_windows.Dock(id); };
    m_codeEditor.onFloat = [this, id] { m_windows.Float(id); };
    m_codeEditor.onMinimize = [this, id] { m_windows.Minimize(id); };
    m_codeEditor.onClose = [this, id] { m_windows.RequestClose(id); };
    Editor::AssetWindowDesc desc;
    desc.id = id;
    desc.title = "Code Editor";
    desc.icon = m_icons.tabCode;
    desc.draw = [this](Slate::Context& ui, const Rect& area) { m_codeEditor.Draw(ui, area); };
    desc.requestClose = [] { return true; };
    m_windows.Open(std::move(desc), m_windowWorkArea);
}

void EditorScreen::OpenXGraphEditor(const std::filesystem::path& file) {
    constexpr const char* id = "xgraph";
    if (m_windows.Has(id)) {
        if (!file.empty() && m_xgraphEditor) m_xgraphEditor->OpenFile(file);
        m_windows.Focus(id);
        return;
    }
    m_xgraphEditor = std::make_unique<XGraphEditor>();
    m_xgraphEditor->SetWatermarkFont(BrandFont());
    if (!file.empty()) m_xgraphEditor->OpenFile(file);
    XGraphEditor* raw = m_xgraphEditor.get();
    Editor::AssetWindowDesc desc;
    desc.id = id;
    desc.title = raw->Title();
    desc.icon = m_icons.tabDetails;
    desc.draw = [this](Slate::Context& ui, const Rect& area) { m_xgraphEditor->Draw(ui, area); };
    desc.drawFloating = [this](Slate::Context& ui) { m_xgraphEditor->DrawFloating(ui); };
    desc.liveTitle = [raw] { return raw->Title(); };
    desc.requestClose = [this, raw] {
        if (raw->IsDirty()) {
            const std::string path = raw->AssetPath().filename().string();
            m_closingEditor = path.empty() ? "XGraph" : path;
            m_closingWindow = "xgraph";
            return false;
        }
        return true;
    };
    desc.onClosed = [this] { m_xgraphEditor.reset(); };
    m_windows.Open(std::move(desc), m_windowWorkArea);
}

void EditorScreen::OpenRigBuilder() {
    const std::string id = "rigbuilder";
    if (m_windows.Has(id)) {
        m_windows.Focus(id);
        return;
    }
    // Render the Rig Builder viewport through the shared preview renderer. A
    // non-zero key gives it its own snapshot/texture so it re-renders on orbit
    // without fighting other previews.
    constexpr u64 kRigBuilderPreviewKey = 0x52696742;  // 'RigB'

    // The character being edited: the selected skeletal mesh, or the first one in
    // the selected actor's subtree. Carries the actor's extra skeletal parts so
    // a split (joints + surface) import renders as the whole character.
    struct RigCharacter {
        std::string mesh;
        std::vector<std::string> parts;
        std::string name;
    };
    auto resolveCharacter = [this]() -> RigCharacter {
        Scene& scene = ActiveScene();
        auto skeletalMeshOf = [&scene](Entity e) -> const MeshRendererComponent* {
            if (!scene.IsValid(e)) return nullptr;
            const auto* mr = scene.Registry().try_get<MeshRendererComponent>(e);
            return (mr && mr->skeletal && !mr->mesh.empty()) ? mr : nullptr;
        };
        Entity meshEntity = kNullEntity;
        const MeshRendererComponent* mr = skeletalMeshOf(m_selected);
        if (mr) {
            meshEntity = m_selected;
        } else if (scene.IsValid(m_selected)) {
            for (Entity d : DescendantsOf(scene, m_selected)) {
                if ((mr = skeletalMeshOf(d))) { meshEntity = d; break; }
            }
        }
        if (!mr) return {};
        RigCharacter out;
        out.mesh = mr->mesh;
        out.parts = mr->additionalSkeletalMeshes;
        if (const auto* selName = scene.Registry().try_get<NameComponent>(m_selected))
            out.name = selName->name;
        else if (const auto* meshName = scene.Registry().try_get<NameComponent>(meshEntity))
            out.name = meshName->name;
        return out;
    };

    m_rigBuilder.renderViewport = [this, resolveCharacter](
                                      const RigViewportRequest& req) -> TextureHandle {
        // The Rig Builder's own preview scene, never the material/thumbnail one.
        if (!m_characterPreview) return 0;
        const RigCharacter c = resolveCharacter();
        if (c.mesh.empty()) return 0;
        std::vector<PreviewControlMarker> markers;
        if (req.showControls) {
            markers.reserve(req.controls.size());
            for (const Rig::RigControl& ctrl : req.controls) {
                PreviewControlMarker m;
                m.position = ctrl.restPosition;
                m.color = ctrl.color;
                m.normal = ctrl.restDirection;
                m.size = ctrl.size;
                m.shape = static_cast<int>(ctrl.shape);
                markers.push_back(m);
            }
        }
        return m_characterPreview->RenderCharacter(c.mesh, c.parts, req.yaw, req.pitch, req.zoom,
                                                   /*panX=*/0.0f, /*panY=*/0.0f, req.width,
                                                   req.height, req.showMesh, req.showSkeleton,
                                                   req.showGrid, markers, req.pose,
                                                   kRigBuilderPreviewKey);
    };
    m_rigBuilder.viewportCamera = [this](Math::Mat4& view, Math::Mat4& proj,
                                         f32& gizmoScale) -> bool {
        if (!m_characterPreview) return false;
        view = m_characterPreview->LastView();
        proj = m_characterPreview->LastProjection();
        gizmoScale = m_characterPreview->LastGizmoScale();
        return true;
    };
    m_rigBuilder.characterInfo = [this, resolveCharacter]() -> RigBuilderCharacter {
        const RigCharacter c = resolveCharacter();
        RigBuilderCharacter info;
        if (c.mesh.empty()) return info;
        info.valid = true;
        info.name = c.name;
        info.meshPath = c.mesh;
        info.partCount = 1 + static_cast<int>(c.parts.size());
        if (const auto* sections = m_bridge.Sections(c.mesh))
            info.materialCount = static_cast<int>(sections->size());
        // The resolved skeleton (shared across parts), from the editor's bridge
        // which already syncs the scene each frame.
        const LumaSkeletonData* skeleton = m_bridge.LoadedSkeleton(c.mesh);
        for (const std::string& part : c.parts) {
            if (skeleton) break;
            skeleton = m_bridge.LoadedSkeleton(part);
        }
        if (skeleton) {
            info.joints.reserve(skeleton->joints.size());
            for (const LumaJoint& j : skeleton->joints) {
                RigBuilderJoint joint;
                joint.name = j.name;
                joint.parentIndex = j.parentIndex;
                // Column-major: the bind translation is the last column.
                joint.localPosition[0] = j.localBindTransform.m[12];
                joint.localPosition[1] = j.localBindTransform.m[13];
                joint.localPosition[2] = j.localBindTransform.m[14];
                joint.localBind = j.localBindTransform;
                info.joints.push_back(std::move(joint));
            }
        }
        return info;
    };
    m_rigBuilder.loadRig = [this, resolveCharacter]() -> std::optional<Rig::RigMigration> {
        const RigCharacter c = resolveCharacter();
        if (c.mesh.empty()) return std::nullopt;
        // The skeleton asset the character binds to; its `.lrig` sidecar sits
        // next to it (written by migrate-on-import).
        const std::string* skeletonVirtual = m_bridge.LoadedSkeletonAssetPath(c.mesh);
        for (const std::string& part : c.parts) {
            if (skeletonVirtual) break;
            skeletonVirtual = m_bridge.LoadedSkeletonAssetPath(part);
        }
        if (!skeletonVirtual) return std::nullopt;
        const auto skeletonFile = m_assetPaths.ToFile(*skeletonVirtual, {"lskeleton"});
        if (!skeletonFile) return std::nullopt;
        std::filesystem::path rigFile = *skeletonFile;
        rigFile.replace_extension(".lrig");
        return Rig::ReadRigDocument(rigFile);
    };
    m_rigBuilder.saveRig = [this, resolveCharacter](const Rig::RigMigration& migration) -> bool {
        const RigCharacter c = resolveCharacter();
        if (c.mesh.empty()) return false;
        const std::string* skeletonVirtual = m_bridge.LoadedSkeletonAssetPath(c.mesh);
        for (const std::string& part : c.parts) {
            if (skeletonVirtual) break;
            skeletonVirtual = m_bridge.LoadedSkeletonAssetPath(part);
        }
        if (!skeletonVirtual) return false;
        const auto skeletonFile = m_assetPaths.ToFile(*skeletonVirtual, {"lskeleton"});
        if (!skeletonFile) return false;
        std::filesystem::path rigFile = *skeletonFile;
        rigFile.replace_extension(".lrig");
        if (!Rig::WriteRigDocument(rigFile, migration)) return false;
        // Reload the character's cached rig slots so the new mapping drives
        // retargeting in the level and direct playback, not just the Rig Builder.
        m_bridge.OnSkeletonFileChanged();
        return true;
    };
    m_rigBuilder.saveAnimation = [this, resolveCharacter](const LumaAnimationClipData& clip)
        -> std::string {
        const RigCharacter c = resolveCharacter();
        if (c.mesh.empty()) return {};
        std::string name = clip.name.empty() ? (c.name + "_Anim") : clip.name;
        for (char& ch : name)
            if (ch == '/' || ch == '\\' || ch == ':' || ch == '*' || ch == '?') ch = '_';
        // Always inside the project's content, in an Animations/ folder, so it
        // shows up in the Content Browser and the clip picker.
        const std::string virtualPath = "/Game/Animations/" + name;
        const auto outFile = m_assetPaths.MakeFilePath(virtualPath, "lanim");
        if (!outFile) return {};  // no project game root
        std::error_code ec;
        std::filesystem::create_directories(outFile->parent_path(), ec);
        LumaAnimationClipData toWrite = clip;
        toWrite.name = name;
        // Reference the character's own skeleton (optional) so the clip can be
        // retargeted to other characters later; evalClip resolves it by registry
        // id after the metadata GUID. Missing ref = plays directly on this rig.
        const std::string* skeletonVirtual = m_bridge.LoadedSkeletonAssetPath(c.mesh);
        for (const std::string& part : c.parts) {
            if (skeletonVirtual) break;
            skeletonVirtual = m_bridge.LoadedSkeletonAssetPath(part);
        }
        if (skeletonVirtual) {
            if (const auto skFile = m_assetPaths.ToFile(*skeletonVirtual, {"lskeleton"}))
                if (const AssetData* sa = m_assetRegistry.LookupByPath(*skFile))
                    toWrite.skeletonAsset = sa->id;
        }
        if (!LumaAnimationIO::WriteAnimation(*outFile, toWrite)) return {};
        m_assetRegistry.Scan();  // pick up the new asset so it lists and plays
        return m_assetPaths.ToVirtual(*outFile).value_or(outFile->string());
    };
    m_rigBuilder.listClips = [this]() -> std::vector<RigClip> {
        std::vector<RigClip> out;
        for (const AssetData* a : m_assetRegistry.FilterByType(AssetType::AnimationClip)) {
            RigClip clip;
            clip.name = a->assetName;
            clip.path = m_assetPaths.ToVirtual(a->packagePath).value_or(a->packagePath.string());
            out.push_back(std::move(clip));
        }
        std::sort(out.begin(), out.end(),
                  [](const RigClip& a, const RigClip& b) { return a.name < b.name; });
        return out;
    };
    m_rigBuilder.assetThumbnail = [this](const std::string& path) { return AssetThumbnail(path); };
    m_rigBuilder.watermarkFont = BrandFont();  // the shared "LUMA ___" brand face
    m_rigBuilder.evalClip = [this, resolveCharacter](const std::string& clipPath, f64 time,
                                                     bool looping, std::vector<Math::Mat4>& outPose,
                                                     f64& outDuration) -> bool {
        const RigCharacter c = resolveCharacter();
        if (c.mesh.empty()) return false;
        const LumaSkeletonData* target = m_bridge.LoadedSkeleton(c.mesh);
        for (const std::string& part : c.parts) {
            if (target) break;
            target = m_bridge.LoadedSkeleton(part);
        }
        if (!target) return false;

        const auto clipFile = m_assetPaths.ToFile(clipPath, {"lanim"});
        if (!clipFile) return false;
        std::string err;
        const std::optional<LumaAnimationClipData> clip = LumaAnimationIO::ReadAnimation(*clipFile, &err);
        if (!clip) return false;
        outDuration = clip->durationSeconds;

        // Resolve the clip's source skeleton and its rig mapping (its `.lrig`).
        LumaSkeletonData sourceSkeleton;
        bool haveSource = false;
        std::vector<Rig::BoneMappingSlot> sourceSlots;
        if (clip->skeletonAsset.IsValid()) {
            // Clips reference their source skeleton by metadata GUID; resolve
            // that first (as the level/ABP paths do) and only then by AssetId,
            // or the source stays unresolved and the clip plays unretargeted.
            const AssetData* sa = m_assetRegistry.LookupByMetadataGuid(clip->skeletonAsset);
            if (sa == nullptr) sa = m_assetRegistry.Lookup(clip->skeletonAsset);
            if (sa != nullptr) {
                if (auto s = LumaSkeletonIO::ReadSkeleton(sa->packagePath)) {
                    sourceSkeleton = std::move(*s);
                    haveSource = true;
                }
                std::filesystem::path lrig = sa->packagePath;
                lrig.replace_extension(".lrig");
                if (auto m = Rig::ReadRigDocument(lrig)) sourceSlots = std::move(m->slots);
            }
        }

        // Retarget onto the character: through the shared rig slots when both
        // sides have a mapping, else by bone name. When the source skeleton is
        // known but neither path works, show the bind pose rather than playing
        // the source clip's indices on a different skeleton (which contorts it).
        // With no source skeleton at all, assume the clip already targets this
        // skeleton.
        LumaAnimationClipData retargeted;
        const LumaAnimationClipData* toEval = &*clip;
        const std::optional<Rig::RigMigration> targetRig =
            m_rigBuilder.loadRig ? m_rigBuilder.loadRig() : std::nullopt;
        if (haveSource) {
            if (!sourceSlots.empty() && targetRig && !targetRig->slots.empty() &&
                Rig::RetargetClipThroughRig(sourceSkeleton, *target, sourceSlots, targetRig->slots,
                                            *clip, retargeted, &err)) {
                toEval = &retargeted;
            } else if (RetargetAnimationToSkeleton(sourceSkeleton, *target, *clip, retargeted, &err)) {
                toEval = &retargeted;
            } else {
                toEval = nullptr;  // incompatible: bind pose beats a contorted clip
            }
        }
        return EvaluateSkeletalLocalPose(*target, toEval, time, looping, outPose, &err);
    };
    Editor::AssetWindowDesc desc;
    desc.id = id;
    desc.title = "Rig Builder";
    desc.icon = m_icons.tabRigBuilder;
    desc.draw = [this](Slate::Context& ui, const Rect& area) { m_rigBuilder.Draw(ui, area); };
    desc.requestClose = [] { return true; };
    m_windows.Open(std::move(desc), m_windowWorkArea);
}

void EditorScreen::DrawProMeshTools(Slate::Context& ui, const Rect& body,
                                    Editor::Panels::PanelContext& ctx) {
    RefreshProMeshPanel();
    m_proMeshPanel.SetPlacingActive(m_pmPlaceArmed);
    // Feed the selected parametric primitive's live parameters to the panel so
    // its properties section shows them (and edits route back here).
    {
        const Entity t = ProMeshTarget();
        auto* comp = (t == kNullEntity)
                         ? nullptr
                         : ActiveScene().Registry().try_get<ProMeshComponent>(t);
        if (comp && comp->parametric)
            m_proMeshPanel.SetParametricTarget(true, comp->primitiveKind, comp->primitiveParams,
                                               static_cast<u64>(t));
        else
            m_proMeshPanel.SetParametricTarget(false, ProMesh::PrimitiveKind::Empty, {}, 0);
    }
    m_proMeshPanel.Draw(ui, body, ctx);
    int slot = -1;
    std::string path;
    ProMesh::PrimitiveParams editedParams;
    if (m_proMeshPanel.ConsumeParametricEdit(editedParams)) {
        const Entity t = ProMeshTarget();
        if (auto* comp = (t == kNullEntity)
                             ? nullptr
                             : ActiveScene().Registry().try_get<ProMeshComponent>(t)) {
            RegenerateParametricProMesh(
                t, editedParams,
                std::string("Edit ") + ProMesh::PrimitiveName(comp->primitiveKind));
        }
    }
    if (m_proMeshPanel.ConsumeArmPlacement()) {
        ArmProMeshPlacement(m_proMeshPanel.PrimitiveKindSel());
    }
    // Clicking a tool enters its interactive mode (pick, then confirm). Extrude
    // is the first tool on this system; transform / select tools leave any mode.
    Editor::Panels::ProMeshTool entered;
    if (m_proMeshPanel.ConsumeEnterToolMode(entered)) {
        using Tool = Editor::Panels::ProMeshTool;
        if (entered == Tool::Extrude) {
            EnterProMeshToolMode(entered);
        } else {
            ExitProMeshToolMode();
        }
    }
    if (m_proMeshPanel.ConsumeApplyTool()) ApplyProMeshTool();
    if (m_proMeshPanel.ConsumeSelectAll()) ProMeshSelectAll();
    if (m_proMeshPanel.ConsumeClearSelection()) ProMeshClearSelection();
    if (const auto selOp = m_proMeshPanel.ConsumeSelectOp();
        selOp != Editor::Panels::ProMeshSelectOp::None)
        ApplyProMeshSelectOp(selOp);
    if (m_proMeshPanel.ConsumeConvertToStaticMesh()) ProMeshConvertToStaticMesh();
    if (m_proMeshPanel.ConsumeAddMaterialSlot()) ProMeshAddMaterialSlot();
    if (m_proMeshPanel.ConsumeRemoveMaterialSlot(slot)) ProMeshRemoveMaterialSlot(slot);
    if (m_proMeshPanel.ConsumeAssignMaterialSlot(slot)) ProMeshAssignMaterialSlot(slot);
    if (m_proMeshPanel.ConsumeSetMaterialPath(slot, path)) ProMeshSetMaterialPath(slot, path);
}

bool EditorScreen::ProMeshEnabled() const {
    const auto* status = m_plugins.Find(Editor::kProMeshPluginId);
    return status && status->enabledInProject;
}

bool EditorScreen::InProMeshEditor() const {
    // The ProMesh editor is its own docked window (like Rig Builder), not a level
    // mode: its viewport is active only while that tab is the one on screen.
    return m_windows.ActiveTab() == "promesh-window" && !m_runner.PlayScene();
}

void EditorScreen::OpenProMeshWindow() {
    // ProMesh is a plugin, off by default: ignore any stale entry point if the
    // plugin is disabled (the Tools-menu entry only exists while it is enabled).
    if (!ProMeshEnabled()) {
        LUMA_USER_WARN("ProMesh", "Enable the ProMesh plugin (Edit > Plugins) to use modelling");
        return;
    }
    const std::string id = "promesh-window";
    if (m_windows.Has(id)) {
        m_windows.Focus(id);
        return;
    }
    // ProMesh is its own window, not a viewport mode: opening it must not flip the
    // toolbar out of Selection. Set up the modelling target + overlays directly;
    // InProMeshEditor() (the window being the active tab) drives the viewport.
    EnterProMeshMode();

    // Every panel body draws an existing editor panel through the shared panel
    // context, so the workspace operates on the live scene. The viewport is the
    // level-editor viewport itself (the mirror): because the main dock is not
    // drawn while this window is the active docked tab, the shared ViewportPanel
    // is drawn only here, and main.cpp sizes the scene render to its rect.
    m_proMeshWindow.drawViewport = [this](Slate::Context& ui, const Rect& r) {
        auto ctx = BuildPanelContext();
        m_viewportPanel.Draw(ui, r, ctx);
    };
    m_proMeshWindow.drawTools = [this](Slate::Context& ui, const Rect& r) {
        auto ctx = BuildPanelContext();
        DrawProMeshTools(ui, r, ctx);
    };
    m_proMeshWindow.drawOutliner = [this](Slate::Context& ui, const Rect& r) {
        auto ctx = BuildPanelContext();
        m_outlinerPanel.Draw(ui, r, ctx);
    };
    m_proMeshWindow.drawInspector = [this](Slate::Context& ui, const Rect& r) {
        auto ctx = BuildPanelContext();
        m_inspectorPanel.Draw(ui, r, ctx);
    };
    // Reset the property-edit frame so a stale snapshot from the last Home frame
    // cannot push a bogus undo while this window owns the editor surface.
    m_proMeshWindow.beginFrame = [this] { BeginPropertyEditFrame(); };
    m_proMeshWindow.iconViewport = m_icons.tabViewport;
    m_proMeshWindow.iconOutliner = m_icons.tabOutliner;
    m_proMeshWindow.iconInspector = m_icons.tabDetails;

    Editor::AssetWindowDesc desc;
    desc.id = id;
    desc.title = "ProMesh";
    desc.icon = m_icons.tabViewport;
    desc.draw = [this](Slate::Context& ui, const Rect& area) { m_proMeshWindow.Draw(ui, area); };
    desc.requestClose = [] { return true; };
    desc.onClosed = [this] { ExitProMeshMode(); };
    m_windows.Open(std::move(desc), m_windowWorkArea);
    m_windows.Dock(id);  // start as the active docked workspace, not floating
}

std::optional<std::filesystem::path> EditorScreen::PrefabFile(const std::string& prefab) const {
    return m_assetPaths.ToFile(prefab, {"lprefab"});
}

void EditorScreen::CreatePrefab(Entity actor, const std::filesystem::path& folder) {
    Scene& scene = ActiveScene();
    if (m_runner.PlayScene()) {
        LUMA_USER_WARN("Prefabs", "Stop play before creating a prefab");
        return;
    }
    if (!scene.IsValid(actor)) return;
    const Entity instanceRoot = PrefabInstanceRoot(scene, actor);
    if (instanceRoot != kNullEntity && instanceRoot != actor) {
        // Its objects already belong to another prefab's copy.
        LUMA_USER_WARN("Prefabs", "'{}' is part of a prefab copy: unpack the copy first",
                       scene.Registry().get<NameComponent>(actor).name);
        return;
    }
    // The file name: the actor's name, made safe, unique in the folder.
    std::string base = scene.Registry().get<NameComponent>(actor).name;
    for (char& ch : base) {
        if (std::string_view("<>:\"/\\|?*").find(ch) != std::string_view::npos ||
            static_cast<unsigned char>(ch) < 32) {
            ch = '_';
        }
    }
    if (base.empty()) base = "Prefab";
    std::error_code ec;
    std::filesystem::path file = folder / (base + kPrefabExtension);
    for (int n = 1; std::filesystem::exists(file, ec); ++n) {
        file = folder / (base + "_" + std::to_string(n) + kPrefabExtension);
    }
    const auto path = m_assetPaths.ToVirtual(file);
    if (!path) {
        LUMA_USER_ERROR("Prefabs", "Prefabs can only be created inside the project content");
        return;
    }
    const PrefabAsset prefab = CapturePrefab(scene, actor, file.stem().string());
    std::string err;
    if (!SavePrefab(prefab, file, &err)) {
        LUMA_USER_ERROR("Prefabs", "Could not create '{}': {}", *path, err);
        return;
    }
    // The actor becomes the prefab's first linked copy.
    LinkPrefabInstance(scene, actor, prefab, MakeAssetIdFromKey(*path), *path);
    m_assetRegistry.Scan();
    LUMA_USER_INFO("Prefabs", "Created prefab '{}' from '{}' ({} object(s))", *path,
                   scene.Registry().get<NameComponent>(actor).name, prefab.objects.size());
}

void EditorScreen::DropPrefab(const Math::Vec3& origin, const Math::Vec3& dir, const std::string& prefab) {
    if (m_runner.PlayScene()) {
        LUMA_USER_WARN("Prefabs", "Stop play before placing prefabs");
        return;
    }
    const auto file = PrefabFile(prefab);
    std::string err;
    const auto asset = file ? LoadPrefab(*file, &err) : std::nullopt;
    if (!asset) {
        LUMA_USER_ERROR("Prefabs", "Can't place '{}': {}", prefab, file ? err : std::string("file not found"));
        return;
    }
    // The prefab's origin rests on the surface under the cursor (or the ground).
    Editor::Panels::MeshPlacementInput in;
    in.rayOrigin = origin;
    in.rayDir = dir;
    in.hit = PickSurface(origin, dir);
    in.boundsMin = {0.0f, 0.0f, 0.0f};
    in.boundsMax = {0.0f, 0.0f, 0.0f};
    in.snap = m_gizmo.Snap().translate;
    in.snapStep = m_gizmo.Snap().translateStep;
    const Math::Vec3 position = Editor::Panels::ComputeMeshPlacement(in);
    Scene& scene = ActiveScene();
    // A unique name in the level (the prefab's other objects keep theirs).
    std::string unique = Editor::Panels::AssetNameOf(prefab);
    if (const SerialValue* n = asset->objects[0].components.Find("Name")) {
        if (const SerialValue* s = n->Find("name"); s && s->IsString()) unique = s->AsString();
    }
    unique = UniqueEntityName(scene, unique);
    const Entity root = InstantiatePrefab(scene, *asset, MakeAssetIdFromKey(prefab), prefab, position);
    if (!scene.IsValid(root)) return;
    auto& name = scene.Registry().get<NameComponent>(root).name;
    name = unique;
    // The root's name differs from the prefab's only to stay unique: not an override.
    if (auto* link = scene.Registry().try_get<PrefabLinkComponent>(root)) {
        if (link->baseline.Find("Name")) link->baseline["Name"]["name"] = name;
    }
    SelectOnly(root);
    LUMA_USER_INFO("Level", "Placed '{}' (prefab '{}')", name, prefab);
}

void EditorScreen::PrefabAction(Entity entity, Editor::Panels::PanelContext::PrefabAction action) {
    using Action = Editor::Panels::PanelContext::PrefabAction;
    Scene& scene = ActiveScene();
    if (m_runner.PlayScene()) {
        LUMA_USER_WARN("Prefabs", "Stop play before changing prefab copies");
        return;
    }
    const Entity root = PrefabInstanceRoot(scene, entity);
    if (root == kNullEntity) return;
    const std::string prefab = scene.Registry().get<PrefabLinkComponent>(root).prefabPath;
    const std::string name = scene.Registry().get<NameComponent>(root).name;
    if (action == Action::Unpack) {
        UnpackPrefabInstance(scene, root);
        LUMA_USER_INFO("Prefabs", "Unpacked '{}': it is no longer linked to '{}'", name, prefab);
        return;
    }
    const auto file = PrefabFile(prefab);
    std::string err;
    auto asset = file ? LoadPrefab(*file, &err) : std::nullopt;
    if (!asset) {
        LUMA_USER_ERROR("Prefabs", "'{}' can't be read: {}", prefab, file ? err : std::string("file not found"));
        return;
    }
    if (action == Action::Revert) {
        RevertPrefabInstance(scene, root, *asset);
        LUMA_USER_INFO("Prefabs", "Reverted '{}' to '{}'", name, prefab);
        return;
    }
    ApplyPrefabInstance(scene, root, *asset);
    if (!SavePrefab(*asset, *file, &err)) {
        LUMA_USER_ERROR("Prefabs", "Could not save '{}': {}", prefab, err);
        return;
    }
    const usize updated = SyncPrefabInstances(scene, MakeAssetIdFromKey(prefab), *asset);
    LUMA_USER_INFO("Prefabs", "Applied '{}' to '{}' ({} other cop{} updated)", name, prefab, updated,
                   updated == 1 ? "y" : "ies");
}

void EditorScreen::SyncPrefab(const std::string& prefab) {
    Scene& scene = ActiveScene();
    bool used = false;
    for (auto [e, link] : scene.Registry().view<PrefabLinkComponent>().each()) {
        if (link.root && link.prefabPath == prefab) {
            used = true;
            break;
        }
    }
    if (!used) return;
    const auto file = PrefabFile(prefab);
    std::string err;
    const auto asset = file ? LoadPrefab(*file, &err) : std::nullopt;
    if (!asset) {
        // The copies keep their last values (and their links, for when it is back).
        if (m_missingPrefabs.insert(prefab).second) {
            LUMA_USER_WARN("Prefabs", "Prefab '{}' {}: its copies in the level keep their last values", prefab,
                           file ? "can't be read (" + err + ")" : std::string("is missing"));
        }
        return;
    }
    m_missingPrefabs.erase(prefab);
    const usize changed = SyncPrefabInstances(scene, MakeAssetIdFromKey(prefab), *asset);
    if (changed > 0) LUMA_LOG_INFO("Prefabs", "'{}' changed: updated {} cop{}", prefab, changed, changed == 1 ? "y" : "ies");
}

void EditorScreen::SyncScenePrefabs() {
    std::set<std::string> prefabs;
    for (auto [e, link] : ActiveScene().Registry().view<PrefabLinkComponent>().each()) {
        if (link.root) prefabs.insert(link.prefabPath);
    }
    for (const std::string& prefab : prefabs) SyncPrefab(prefab);
}

void EditorScreen::DropMaterial(const Math::Vec3& origin, const Math::Vec3& dir,
                                const std::string& path) {
    const Entity e = PickEntity(origin, dir);
    auto* mesh = ActiveScene().IsValid(e) ? ActiveScene().Registry().try_get<MeshRendererComponent>(e)
                                    : nullptr;
    if (!mesh) {
        LUMA_USER_WARN("Materials", "Drop '{}' onto a mesh actor to assign it", path);
        return;
    }
    Editor::Panels::AssignMaterialSlot(*mesh, 0, path);
    SelectOnly(e);
    LUMA_USER_INFO("Materials", "Assigned '{}' to '{}'", path,
                   ActiveScene().Registry().get<NameComponent>(e).name);
}

// Niagara-style: a system dropped on an actor that plays an effect replaces
// that actor's effect (its Asset slot); dropped anywhere else it is placed as a
// new LumeX System actor on the surface under the cursor.
void EditorScreen::DropLumeX(const Math::Vec3& origin, const Math::Vec3& dir,
                             const std::string& effect) {
    Scene& scene = ActiveScene();
    const std::string effectName = Editor::Panels::AssetNameOf(effect);
    Entity hit = PickEntity(origin, dir);
    if (!scene.IsValid(hit) || !scene.Registry().all_of<LumeX::LumeXComponent>(hit)) {
        // Effects are seen above their origin (flames, smoke), so a drop on the
        // visible effect counts: the nearest effect actor whose upright capsule
        // (origin to 2.5 m up, 0.8 m radius, scaled) the ray passes through.
        f32 bestT = 1e30f;
        auto view = scene.Registry().view<const LumeX::LumeXComponent, const TransformComponent>();
        for (Entity e : view) {
            const auto& tf = view.get<const TransformComponent>(e);
            const f32 scale = std::max({tf.scale.x, tf.scale.y, tf.scale.z, 0.01f});
            const Math::Vec3 a = tf.position;
            const Math::Vec3 axis{0.0f, 2.5f * scale, 0.0f};
            const f32 radius = 0.8f * scale;
            // Closest points between the ray and the capsule's axis segment.
            const Math::Vec3 w0 = origin - a;
            const f32 aa = Math::Dot(dir, dir), bb = Math::Dot(dir, axis), cc = Math::Dot(axis, axis);
            const f32 dd = Math::Dot(dir, w0), ee = Math::Dot(axis, w0);
            const f32 den = aa * cc - bb * bb;
            f32 sc = den > 1e-8f ? (bb * ee - cc * dd) / den : 0.0f;
            f32 tc = den > 1e-8f ? (aa * ee - bb * dd) / den : ee / cc;
            tc = std::clamp(tc, 0.0f, 1.0f);
            sc = std::max(0.0f, (bb * tc - dd) / aa);
            const Math::Vec3 diff = (origin + dir * sc) - (a + axis * tc);
            if (Math::Dot(diff, diff) <= radius * radius && sc < bestT) {
                bestT = sc;
                hit = e;
            }
        }
    }
    if (scene.IsValid(hit)) {
        if (auto* comp = scene.Registry().try_get<LumeX::LumeXComponent>(hit)) {
            comp->systemAsset = effect;
            comp->userParameters.values.clear();  // new asset: overrides no longer apply
            SelectOnly(hit);
            LUMA_USER_INFO("LumeX", "'{}' now plays '{}'",
                           scene.Registry().get<NameComponent>(hit).name, effectName);
            return;
        }
    }
    if (m_runner.PlayScene()) {
        LUMA_USER_WARN("LumeX", "Stop play before placing effects");
        return;
    }
    Editor::Panels::MeshPlacementInput in;
    in.rayOrigin = origin;
    in.rayDir = dir;
    in.hit = PickSurface(origin, dir);
    in.boundsMin = {0.0f, 0.0f, 0.0f};
    in.boundsMax = {0.0f, 0.0f, 0.0f};
    in.snap = m_gizmo.Snap().translate;
    in.snapStep = m_gizmo.Snap().translateStep;
    const Math::Vec3 position = Editor::Panels::ComputeMeshPlacement(in);
    const Entity e = LumeX::SpawnLumeXSystemActor(scene, UniqueEntityName(scene, effectName),
                                                  "FX_Fire", position);
    if (!scene.IsValid(e)) return;
    scene.Registry().get<LumeX::LumeXComponent>(e).systemAsset = effect;
    SelectOnly(e);
    RecordCreatedEntities({e}, "Place " + effectName);
    LUMA_USER_INFO("LumeX", "Placed '{}'", effectName);
}

TextureHandle EditorScreen::AssetThumbnail(const std::string& assetPath) {
    if (!m_renderer) return 0;
    auto file = m_assetPaths.ToFile(assetPath, {"png", "jpg", "jpeg", "tga", "bmp", "psd", "gif", "ltex", "webp",
                                                "lmat", "lmatinst", "lmesh", "lskmesh", "lskeleton",
                                                "lumex", "lmuex"});
    if (!file) return 0;
    const AssetData* data = m_assetRegistry.LookupByPath(*file);
    return data ? static_cast<TextureHandle>(
                      m_contentBrowser.GetThumbnailTexture(data->id, *file, m_renderer))
                : 0;
}

std::vector<std::string> EditorScreen::ListAssets(bool materials) const {
    std::vector<std::string> out;
    auto collect = [&](AssetType type) {
        for (const AssetData* a : m_assetRegistry.Filter(type, std::nullopt, {})) {
            if (auto vp = m_assetPaths.ToVirtual(a->packagePath)) out.push_back(*vp);
        }
    };
    if (materials) {
        collect(AssetType::Material);
        collect(AssetType::MaterialInstance);
    } else {
        collect(AssetType::Texture);
    }
    if (materials) out.push_back(std::string(Material::kDefaultMaterialPath));
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

void EditorScreen::RefreshThumbnailsFor(const std::string& virtualPath) {
    // Dependents are found among loaded graph assets: make sure every
    // project material / instance is loaded (each parses once, then cached).
    for (AssetType type : {AssetType::Material, AssetType::MaterialInstance}) {
        for (const AssetData* a : m_assetRegistry.Filter(type, std::nullopt, {})) {
            if (const auto v = m_assetPaths.ToVirtual(a->packagePath)) {
                if (type == AssetType::Material) m_materials->GetGraphMaterial(*v);
                else m_materials->GetGraphInstance(*v);
            }
        }
    }
    std::vector<std::string> targets = m_materials->AllDependents(virtualPath);
    targets.push_back(virtualPath);
    usize refreshed = 0;
    for (const std::string& v : targets) {
        const auto file = m_assetPaths.ToFile(v, {"lmat", "lmatinst", "lmesh"});
        const AssetData* a = file ? m_assetRegistry.LookupByPath(*file) : nullptr;
        if (!a) continue;
        ThumbnailManager::Get().DirtyThumbnail(a->id);
        m_contentBrowser.InvalidateThumbnail(a->id);
        ++refreshed;
    }
    LUMA_LOG_INFO("Thumbnails", "'{}' changed: re-rendering {} thumbnail(s)", virtualPath, refreshed);
}

void EditorScreen::RefreshAssetWatches() {
    if (!m_project) return;
    m_watchedRegistrySize = m_assetRegistry.Size();
    std::error_code ec;
    const std::filesystem::path root = m_project->AssetsDir();
    if (!std::filesystem::is_directory(root, ec)) return;
    for (auto it = std::filesystem::recursive_directory_iterator(root, ec);
         !ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
        if (!it->is_regular_file(ec) || !IsWatchedAssetFile(it->path())) continue;
        const std::string key = it->path().lexically_normal().string();
        if (!m_watchedFiles.insert(key).second) continue;
        m_assetWatcher.Watch(it->path(), [this](const VFS::WatchedChange& change) {
            OnAssetFileChanged(change.path);  // created, modified or removed
        });
    }
}

void EditorScreen::PollAssetChanges(f32 deltaSeconds) {
    m_watchTimer += deltaSeconds;
    if (m_watchTimer < 0.5f) return;  // stat the watched files twice a second
    m_watchTimer = 0.0f;
    if (m_assetRegistry.Size() != m_watchedRegistrySize) RefreshAssetWatches();
    m_assetWatcher.Poll();
}

void EditorScreen::UpdateAnimationBlueprintPreviews(f64 deltaSeconds) {
    // During Play the engine-side AnimationBlueprintSystem (registered in
    // SceneSystems) drives every actor's ABP on the play scene — the same code a
    // standalone build runs. This editor path only animates the editing-time
    // viewport preview on the authoring scene; while playing it does nothing and
    // the registered system owns the pose.
    if (m_runner.PlayScene() || !m_animationBlueprintPreview) return;
    m_animationBlueprintPreview->Update(m_authoringScene, deltaSeconds);
}

void EditorScreen::OnAssetFileChanged(const std::filesystem::path& file) {
    const auto virtualPath = m_assetPaths.ToVirtual(file);
    if (!virtualPath) return;
    std::string ext = file.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    if (ext == ".lmat" || ext == ".lmatinst") {
        // A missing (deleted/renamed) file resolves to the Default Material
        // with a user warning.
        m_materials->Reload(*virtualPath);
        RefreshThumbnailsFor(*virtualPath);
    } else if (ext == kPrefabExtension) {
        SyncPrefab(*virtualPath);  // saved elsewhere, edited on disk, or removed
    } else if (ext == ".lmesh" || ext == ".lskmesh") {
        m_bridge.OnMeshFileChanged(*virtualPath);
        if (m_preview) m_preview->OnMeshFileChanged(*virtualPath);
        if (m_characterPreview) m_characterPreview->OnMeshFileChanged(*virtualPath);
        RefreshThumbnailsFor(*virtualPath);
        if (ext == ".lskmesh") {
            m_skeletonPreviewMeshIndexBuilt = false;
            m_skeletonPreviewMeshesByAsset.clear();
            const auto skinned = LumaSkinnedMeshIO::ReadSkinnedMesh(file);
            const AssetData* skeleton = skinned ? m_assetRegistry.Lookup(skinned->skin.skeletonAsset) : nullptr;
            if (skeleton) {
                ThumbnailManager::Get().DirtyThumbnail(skeleton->id);
                m_contentBrowser.InvalidateThumbnail(skeleton->id);
            }
        }
    } else if (ext == ".lskeleton") {
        m_bridge.OnSkeletonFileChanged();
        m_skeletonPreviewMeshIndexBuilt = false;
        m_skeletonPreviewMeshesByAsset.clear();
        if (const AssetData* skeleton = m_assetRegistry.LookupByPath(file)) {
            ThumbnailManager::Get().DirtyThumbnail(skeleton->id);
            m_contentBrowser.InvalidateThumbnail(skeleton->id);
        }
    } else if (ext == ".lanim") {
        m_bridge.OnAnimationFileChanged(*virtualPath);
        if (m_animationBlueprintPreview) m_animationBlueprintPreview->Reset();
    } else if (ext == ".labg") {
        // The next frame recompiles any actor using this graph.
        if (m_animationBlueprintPreview) m_animationBlueprintPreview->Reset();
    } else {
        // Changed or removed texture: re-validate (missing -> constant, warned
        // once) and re-upload it in the viewport and the preview.
        m_materials->InvalidateTextures();
        m_bridge.OnTextureFileChanged(*virtualPath);
        if (m_preview) m_preview->OnTextureFileChanged(*virtualPath);
        if (m_characterPreview) m_characterPreview->OnTextureFileChanged(*virtualPath);
        RefreshThumbnailsFor(*virtualPath);
    }
}

void EditorScreen::SaveScene() {
    if (m_runner.PlayScene()) {
        LUMA_USER_WARN("Scene", "Stop play before saving the scene");
        return;
    }
    if (!m_project) return;
    if (!SaveMaterialAssets()) {
        // The scene may reference unsaved instances (e.g. migrated colors):
        // writing it now would point it at assets that do not exist.
        LUMA_USER_ERROR("Scene", "Scene not saved: fix the material save errors above first");
        return;
    }
    const std::filesystem::path path =
        m_scenePath.empty() ? m_project->StartupScenePath() : m_scenePath;
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    std::string err;
    if (SceneSerializer::SaveToFile(ActiveScene(), path, &err)) {
        m_history.MarkSaved();  // undoing back to here clears the modified state
        CaptureSceneThumbnail();  // refresh the scene's Content Browser preview
        LUMA_USER_INFO("Scene", "Saved scene '{}'", ProjectRelative(path));
    } else {
        // A failed save must not mark the document saved.
        LUMA_USER_ERROR("Scene", "Failed to save scene '{}': {}", ProjectRelative(path),
                       err);
    }
}

void EditorScreen::GenerateNavigation() {
    if (m_runner.PlayScene()) {
        LUMA_USER_WARN("Navigation", "Stop play before generating authoring navigation");
        return;
    }
    std::size_t obstacleCount = 0;
    std::string error;
    if (!BuildNavigation(m_authoringScene, &obstacleCount, {}, &error)) {
        LUMA_USER_ERROR("Navigation", "Generation failed: {}", error);
        return;
    }
    m_viewportPanel.Settings().showNavigation = true;
    LUMA_USER_INFO("Navigation", "Generated navigation preview with {} carving obstacle(s)", obstacleCount);
}

void EditorScreen::TestSelectedNavigationAgent() {
    if (!m_runner.PlayScene()) {
        LUMA_USER_WARN("Navigation", "Start Play, select an agent, then run Test Selected Agent");
        return;
    }
    Scene& scene = ActiveScene();
    const auto* transform = scene.Registry().try_get<TransformComponent>(m_selected);
    if (!transform || !scene.Registry().all_of<NavigationAgentComponent, PathFollowingComponent,
                                                CharacterControllerComponent>(m_selected)) {
        LUMA_USER_ERROR("Navigation", "Selected actor needs Navigation Agent, Path Following, and Character Controller components");
        return;
    }
    Math::Vec3 destination;
    const unsigned int seed = static_cast<unsigned int>(entt::to_integral(m_selected)) +
                              scene.Navigation().Service().Revision();
    if (!scene.Navigation().Service().RandomReachablePoint(transform->position, 10000.0f, seed, destination)) {
        LUMA_USER_ERROR("Navigation", "No reachable test destination is available");
        return;
    }
    std::string error;
    if (!RequestNavigationMove(scene, m_selected, destination, &error)) {
        LUMA_USER_ERROR("Navigation", "Agent test failed: {}", error);
        return;
    }
    m_viewportPanel.Settings().showNavigation = true;
    LUMA_USER_INFO("Navigation", "Sent selected agent to a reachable test destination");
}

void EditorScreen::CaptureProjectPreview() {
    if (!m_project || !m_renderer) return;
    std::error_code ec;
    const std::filesystem::path dir =
        m_project->IntermediateDir() / "Thumbnails";
    std::filesystem::create_directories(dir, ec);
    if (ec) {
        LUMA_LOG_WARN("Editor", "failed to create project preview directory: {}",
                      ec.message());
        return;
    }
    m_renderer->CaptureFrame((dir / "ScenePreview.full.png").string());
}

void EditorScreen::FinalizeProjectPreview() {
    if (!m_project) return;
    const std::filesystem::path dir =
        m_project->IntermediateDir() / "Thumbnails";
    const std::filesystem::path fullPath = dir / "ScenePreview.full.png";
    const std::filesystem::path previewPath = dir / "ScenePreview.png";

    u32 sourceWidth = 0;
    u32 sourceHeight = 0;
    std::vector<u8> pixels;
    if (!Slate::LoadImagePixels(fullPath.string(), sourceWidth, sourceHeight,
                                pixels)) {
        return;
    }

    const Rect viewport = m_viewportPanel.Rect();
    const u32 x = std::min<u32>(sourceWidth, static_cast<u32>(
        std::max(0.0f, viewport.x)));
    const u32 y = std::min<u32>(sourceHeight, static_cast<u32>(
        std::max(0.0f, viewport.y)));
    const u32 width = std::min<u32>(sourceWidth - x, static_cast<u32>(
        std::max(1.0f, viewport.w)));
    const u32 height = std::min<u32>(sourceHeight - y, static_cast<u32>(
        std::max(1.0f, viewport.h)));
    if (width == 0 || height == 0) return;

    std::vector<u8> cropped(static_cast<usize>(width) * height * 4);
    for (u32 row = 0; row < height; ++row) {
        const u8* source = pixels.data() +
            (static_cast<usize>(y + row) * sourceWidth + x) * 4;
        u8* destination = cropped.data() + static_cast<usize>(row) * width * 4;
        std::memcpy(destination, source, static_cast<usize>(width) * 4);
    }
    stbi_write_png(previewPath.string().c_str(), static_cast<int>(width),
                   static_cast<int>(height), 4, cropped.data(),
                   static_cast<int>(width) * 4);
    std::error_code ec;
    std::filesystem::remove(fullPath, ec);
}

void EditorScreen::CaptureSceneThumbnail() {
    // Called only when a scene is saved (explicit Save or New Scene): the saved
    // camera position is what becomes the thumbnail.
    if (!m_project || !m_renderer || m_scenePath.empty() || m_runner.PlayScene()) return;
    std::error_code ec;
    const std::filesystem::path cacheDir = ThumbnailManager::Get().GetCacheDirectory();
    std::filesystem::create_directories(cacheDir, ec);
    m_scenePreviewScene = m_scenePath;
    m_scenePreviewTarget = ThumbnailManager::SceneThumbnailSource(m_scenePath);
    m_scenePreviewFull = cacheDir / "scene_capture.full.png";
    std::filesystem::remove(m_scenePreviewFull, ec);
    m_renderer->CaptureFrame(m_scenePreviewFull.string());  // writes the window next frame
    m_scenePreviewPending = true;
    m_scenePreviewDelay = 2;    // let the renderer render + write the capture
    m_scenePreviewWait = 240;   // give up after ~4s at 60fps
}

void EditorScreen::UpdateSceneThumbnailCapture() {
    if (!m_scenePreviewPending) return;
    if (m_scenePreviewDelay > 0) {
        --m_scenePreviewDelay;
        return;
    }
    std::error_code ec;
    if (!std::filesystem::exists(m_scenePreviewFull, ec)) {
        if (--m_scenePreviewWait <= 0) m_scenePreviewPending = false;  // give up
        return;
    }
    u32 sw = 0, sh = 0;
    std::vector<u8> pixels;
    if (!Slate::LoadImagePixels(m_scenePreviewFull.string(), sw, sh, pixels)) {
        if (--m_scenePreviewWait <= 0) {  // give up; the file may be mid-write
            std::filesystem::remove(m_scenePreviewFull, ec);
            m_scenePreviewPending = false;
        }
        return;
    }
    m_scenePreviewPending = false;
    std::filesystem::remove(m_scenePreviewFull, ec);

    // The viewport region within the captured window.
    const Rect vp = m_viewportPanel.Rect();
    u32 vx = std::min<u32>(sw, static_cast<u32>(std::max(0.0f, vp.x)));
    u32 vy = std::min<u32>(sh, static_cast<u32>(std::max(0.0f, vp.y)));
    u32 vw = std::min<u32>(sw - vx, static_cast<u32>(std::max(1.0f, vp.w)));
    u32 vh = std::min<u32>(sh - vy, static_cast<u32>(std::max(1.0f, vp.h)));
    // Exclude the floating toolbar at the top of the viewport.
    const u32 toolbarClear = std::min(vh / 2, 48u);
    vy += toolbarClear;
    vh -= toolbarClear;
    if (vw == 0 || vh == 0) return;
    // Centered square crop (so the square Content Browser tile is not squished).
    const u32 side = std::min(vw, vh);
    const u32 ox = vx + (vw - side) / 2;
    const u32 oy = vy + (vh - side) / 2;
    const u32 d = std::min<u32>(256, side);
    if (d == 0) return;
    std::vector<u8> out(static_cast<usize>(d) * d * 4);
    for (u32 ry = 0; ry < d; ++ry) {
        for (u32 rx = 0; rx < d; ++rx) {
            const u32 srcx = ox + std::min(side - 1, rx * side / d);
            const u32 srcy = oy + std::min(side - 1, ry * side / d);
            const u8* s = pixels.data() + (static_cast<usize>(srcy) * sw + srcx) * 4;
            u8* dst = out.data() + (static_cast<usize>(ry) * d + rx) * 4;
            std::memcpy(dst, s, 4);
        }
    }
    stbi_write_png(m_scenePreviewTarget.string().c_str(), static_cast<int>(d),
                   static_cast<int>(d), 4, out.data(), static_cast<int>(d) * 4);
    // Regenerate the scene asset's Content Browser thumbnail from the new capture.
    if (const AssetData* a = m_assetRegistry.LookupByPath(m_scenePreviewScene))
        ThumbnailManager::Get().DirtyThumbnail(a->id);
    // Publish the same image as the project's preview (Project Browser card).
    if (m_project) {
        const std::filesystem::path projDir = m_project->IntermediateDir() / "Thumbnails";
        std::filesystem::create_directories(projDir, ec);
        stbi_write_png((projDir / "ProjectPreview.png").string().c_str(), static_cast<int>(d),
                       static_cast<int>(d), 4, out.data(), static_cast<int>(d) * 4);
    }
}

void EditorScreen::CreateActor(const std::string& templateId) {
    const EntityTemplate* t = EntityTemplates().Find(templateId);
    if (!t) {
        LUMA_USER_ERROR("Scene", "Cannot create '{}': no such entity template", templateId);
        return;
    }
    const Entity e = Instantiate(ActiveScene(), *t, {m_nextNumber++});
    SelectOnly(e);
    RecordCreatedEntities({e}, "Create " + (t->displayName.empty() ? t->id : t->displayName));
}

void EditorScreen::RecordCreatedEntities(const std::vector<Entity>& created,
                                         const std::string& label) {
    // One undoable step for entities the editor just created (place actor,
    // duplicate, paste). Each created subtree is snapshotted by value through the
    // actor clipboard (serialized components, no raw pointers), so undo removes
    // it and redo recreates it — recreation reuses the snapshot's names and
    // structure. A live-id handle lets redo's new entity be removed by a later
    // undo.
    if (m_history.Applying() || created.empty()) return;
    m_history.BeginTransaction(label);
    for (Entity root : created) {
        if (!ActiveScene().IsValid(root)) continue;
        auto clip = std::make_shared<ActorClipboard>();
        if (!clip->Copy(ActiveScene(), {root})) continue;  // e.g. a one-per-scene holder
        const Entity parent = ParentOf(ActiveScene(), root);
        auto live = std::make_shared<Entity>(root);
        m_history.Push(
            label,
            [this, live] {
                if (ActiveScene().IsValid(*live)) {
                    if (m_selected == *live || IsDescendantOf(ActiveScene(), *live, m_selected))
                        m_selected = kNullEntity;
                    DestroySubtree(ActiveScene(), *live);
                }
                *live = kNullEntity;
            },
            [this, clip, parent, live] {
                auto pasted = clip->Paste(
                    ActiveScene(), ActiveScene().IsValid(parent) ? parent : kNullEntity, {});
                *live = pasted.empty() ? kNullEntity : pasted.front();
            });
    }
    m_history.CommitTransaction();
}

void EditorScreen::ReportMissingComponentPlugins() {
    // Components kept for plugins that are not loaded: tell the user once per
    // load which plugins the scene needs (their data stays in the scene).
    std::map<std::string, usize> byOwner;
    for (auto [e, kept] : ActiveScene().Registry().view<UnresolvedComponents>().each()) {
        for (const UnresolvedComponent& c : kept.payloads) {
            std::string owner = c.owner.empty() ? std::string("an unknown plugin") : c.owner;
            // Scenes saved before Waterscape became a plugin name the old
            // module; point the user at the plugin to enable.
            if (owner == "Engine.Fluid" || owner == Fluid::kWaterscapePluginId)
                owner = "the Waterscape plugin (enable it in Edit > Plugins)";
            ++byOwner[owner];
        }
    }
    for (const auto& [owner, count] : byOwner) {
        LUMA_USER_WARN("Scene",
                       "{} component(s) need {}, which is not loaded; their data is kept and "
                       "saved unchanged",
                       count, owner);
    }
}

// --- ProMesh mode helpers ------------------------------------------------------

namespace {

Math::Vec3 ProMeshTransformPoint(const Math::Mat4& m, const Math::Vec3& p) {
    return {m.m[0] * p.x + m.m[4] * p.y + m.m[8] * p.z + m.m[12],
            m.m[1] * p.x + m.m[5] * p.y + m.m[9] * p.z + m.m[13],
            m.m[2] * p.x + m.m[6] * p.y + m.m[10] * p.z + m.m[14]};
}

// The vertices a transform / weld operates on. Empty means "the whole mesh"
// (object mode), matching ProMesh::TransformVertices.
void ProMeshSelectionVertices(const ProMesh::EditableMesh& mesh,
                              const ProMesh::MeshAdjacency& adjacency,
                              ProMesh::SelectionMode mode, const ProMesh::MeshSelection& selection,
                              std::vector<u32>& out) {
    out.clear();
    switch (mode) {
        case ProMesh::SelectionMode::Object:
            break;
        case ProMesh::SelectionMode::Vertex:
            out = selection.vertices;
            break;
        case ProMesh::SelectionMode::Edge:
            for (u32 e : selection.edges) {
                if (e >= adjacency.edges.size()) continue;
                out.push_back(adjacency.edges[e].key.a);
                out.push_back(adjacency.edges[e].key.b);
            }
            std::sort(out.begin(), out.end());
            out.erase(std::unique(out.begin(), out.end()), out.end());
            break;
        case ProMesh::SelectionMode::Face:
            ProMesh::VerticesFromFaces(mesh, selection.faces, out);
            break;
    }
}

void ProMeshSelectionFaces(const ProMesh::EditableMesh& mesh,
                           const ProMesh::MeshAdjacency& adjacency, ProMesh::SelectionMode mode,
                           const ProMesh::MeshSelection& selection, std::vector<u32>& out) {
    out.clear();
    switch (mode) {
        case ProMesh::SelectionMode::Object:
            out.resize(mesh.faces.size());
            for (u32 i = 0; i < out.size(); ++i) out[i] = i;
            break;
        case ProMesh::SelectionMode::Vertex:
            ProMesh::FacesFromVertices(mesh, selection.vertices, out);
            break;
        case ProMesh::SelectionMode::Edge:
            ProMesh::FacesFromEdges(mesh, adjacency, selection.edges, out);
            break;
        case ProMesh::SelectionMode::Face:
            out = selection.faces;
            break;
    }
}

// Resolves the set of adjacency edge indices a tool should act on for the given
// selection. Edge mode uses the selected edges; Face/Object use the edges
// bounding the selected faces; Vertex uses edges whose both endpoints are
// selected.
void ProMeshSelectionEdges(const ProMesh::EditableMesh& mesh,
                           const ProMesh::MeshAdjacency& adjacency, ProMesh::SelectionMode mode,
                           const ProMesh::MeshSelection& selection, std::vector<u32>& out) {
    out.clear();
    switch (mode) {
        case ProMesh::SelectionMode::Edge:
            for (u32 e : selection.edges)
                if (e < adjacency.edges.size()) out.push_back(e);
            break;
        case ProMesh::SelectionMode::Vertex: {
            std::unordered_set<u32> sel(selection.vertices.begin(), selection.vertices.end());
            for (u32 e = 0; e < adjacency.edges.size(); ++e) {
                const ProMesh::EdgeKey& k = adjacency.edges[e].key;
                if (sel.count(k.a) && sel.count(k.b)) out.push_back(e);
            }
            break;
        }
        case ProMesh::SelectionMode::Object:
            out.resize(adjacency.edges.size());
            for (u32 e = 0; e < out.size(); ++e) out[e] = e;
            break;
        case ProMesh::SelectionMode::Face:
            ProMesh::EdgesFromFaces(mesh, adjacency, selection.faces, out);
            break;
    }
}

f32 DistancePointSegment(const Math::Vec3& p, const Math::Vec3& a, const Math::Vec3& b) {
    const Math::Vec3 ab = b - a;
    const f32 len2 = Math::Dot(ab, ab);
    if (len2 < 1e-12f) {
        const Math::Vec3 d = p - a;
        return std::sqrt(Math::Dot(d, d));
    }
    f32 t = Math::Dot(p - a, ab) / len2;
    t = std::clamp(t, 0.0f, 1.0f);
    const Math::Vec3 d = p - (a + ab * t);
    return std::sqrt(Math::Dot(d, d));
}

}  // namespace

Editor::Panels::PanelContext EditorScreen::BuildPanelContext() {
    Editor::Panels::PanelContext ctx;
    ctx.renderer = m_renderer;
    ctx.assetRegistry = &m_assetRegistry;
    ctx.scene = &ActiveScene();
    ctx.canSave = !m_runner.PlayScene();
    ctx.playing = m_runner.PlayScene() != nullptr;
    ctx.selected = &m_selected;
    ctx.camYaw = &m_camYaw;
    ctx.camPitch = &m_camPitch;
    ctx.camDistance = &m_camDistance;
    ctx.camTarget = &m_camTarget;
    ctx.fovY = m_fovY;
    ctx.nearZ = m_nearZ;
    ctx.farZ = m_farZ;
    ctx.view = &m_view;
    ctx.gizmoScale = &m_gizmoScale;
    ctx.gizmo = &m_gizmo;
    ctx.gizmoDragging = m_gizmo.Dragging();
    ctx.drawViewportCanvas = [this](Slate::Context& ui, const Rect& viewport) {
        DrawWorldSpaceCanvases(ui, viewport);
        DrawScreenSpaceCanvases(ui, viewport);  // HUD/overlays on top of world-space UI
    };
    ctx.onCreateEntity = [this](const std::string& templateId) { CreateActor(templateId); };
    ctx.onSaveScene = [this] { SaveScene(); };
    ctx.landscapeMode = m_levelMode == LevelMode::Landscape;
    ctx.onCreateLandscape = [this] { CreateLandscape(); };
    ctx.onLandscapeHover = [this](const Math::Vec3& origin, const Math::Vec3& direction) {
        Math::Vec3 hit;
        const bool valid = Math::Dot(direction, direction) > 1e-12f &&
                           m_landscapeSystem.Raycast(ActiveScene(), origin, direction, hit);
        m_landscapeSystem.SetHover(valid, hit);
    };
    ctx.onLandscapeStroke = [this](const Math::Vec3& origin, const Math::Vec3& direction, bool invert) {
        LandscapeStroke(origin, direction, invert);
    };
    ctx.onLandscapeStrokeEnd = [this] {
        m_landscapeStrokeActive = false;
        m_landscapeSystem.EndStroke(ActiveScene());
        using Editor::Panels::LandscapeTool;
        const char* label = "Sculpt";
        switch (m_landscapePanel.Brush().tool) {
            case LandscapeTool::Sculpt: label = "Sculpt"; break;
            case LandscapeTool::Erase: label = "Erase"; break;
            case LandscapeTool::Smooth: label = "Smooth"; break;
            case LandscapeTool::Flatten: label = "Flatten"; break;
            case LandscapeTool::Noise: label = "Noise"; break;
            case LandscapeTool::Erosion: label = "Erosion"; break;
            case LandscapeTool::Ramp: label = "Ramp"; break;
        }
        LandscapeRecordHeightEdit(label);
    };
    ctx.onImportAssets = [this](const std::filesystem::path& folder) {
        ImportAssetsInto(folder);
    };
    ctx.onReimport = [this](const std::filesystem::path& asset) { ReimportAsset(asset); };
    ctx.sourceChanged = [this](const std::filesystem::path& asset) {
        return m_sourceWatch != nullptr && m_sourceWatch->IsChanged(asset);
    };
    ctx.audioPreview = m_audioPreview;
    ctx.onCreateScene = [this](const std::filesystem::path& folder) {
        CreateSceneAsset(folder);
    };
    ctx.onDeleteAsset = [this](const std::filesystem::path& path) {
        DeleteAssetPath(path);
    };
    ctx.onRevealInExplorer = [this](const std::filesystem::path& path) {
        RevealInExplorer(path);
    };
    ctx.onDuplicateEntity = [this](Entity e) { DuplicateEntity(e); };
    ctx.onDeleteEntity = [this](Entity e) { DeleteEntity(e); };
    ctx.onFocusEntity = [this](Entity e) { FocusEntity(e); };
    ctx.onOpenEntity = [this](Entity e) { OpenCanvasActor(e); };
    ctx.onCutEntities = [this](Entity e) { CutEntities(e); };
    ctx.onCopyEntities = [this](Entity e) { CopyEntities(e); };
    ctx.onPasteEntities = [this](Entity e, bool asChild) { PasteEntities(e, asChild); };
    ctx.canPasteEntities = [this] { return !m_clipboard.Empty(); };
    ctx.onCreateChild = [this](Entity e) { CreateEmptyChild(e); };
    ctx.onSelectChildren = [this](Entity e) { SelectChildren(e); };
    ctx.onMoveToRoot = [this](Entity e) { MoveToRoot(e); };
    ctx.onRenameEntity = [this](Entity e, const std::string& name) { RenameEntity(e, name); };
    ctx.onAddComponent = [this](Entity e, const std::string& id, int variant) {
        AddComponentUndoable(e, id, variant);
    };
    ctx.onRemoveComponent = [this](Entity e, const std::string& id) { RemoveComponentUndoable(e, id); };
    ctx.onResetComponent = [this](Entity e, const std::string& id) { ResetComponentUndoable(e, id); };
    ctx.onReparentEntity = [this](Entity child, Entity parent) { ReparentEntity(child, parent); };
    ctx.onCreateParent = [this](Entity e) { CreateParentForSelection(e); };
    ctx.onHideEntities = [this](Entity e) { HideEntities(e); };
    ctx.onShowAllActors = [this] { ShowAllActors(); };
    ctx.isEntityHidden = [this](Entity e) { return IsHidden(e); };
    ctx.entityHasChildren = [this](Entity e) { return !ChildrenOf(ActiveScene(), e).empty(); };
    ctx.entityIsRoot = [this](Entity e) { return ParentOf(ActiveScene(), e) == kNullEntity; };
    ctx.selection = &m_selection;
    ctx.propertyEdit = &m_propEdit;  // InspectorRows reports edits here for undo
    ctx.onPickRay = [this](const Math::Vec3& origin, const Math::Vec3& dir) {
        m_splinePoint = -1;  // a click off the points goes back to whole actors
        SelectOnly(PickEntity(origin, dir));
    };
    // Viewport handles: the control points of the selected actor's spline
    // (rivers, lakes, any Spline actor; stored relative to its position).
    ctx.viewportHandles = [this]() {
        std::vector<Math::Vec3> out;
        if (m_runner.PlayScene() || !ActiveScene().IsValid(m_selected)) return out;
        const auto& reg = ActiveScene().Registry();
        const auto* spline = reg.try_get<Spline::SplineComponent>(m_selected);
        const auto* tf = reg.try_get<TransformComponent>(m_selected);
        if (!spline || !tf) return out;
        return Spline::SplineWorldPoints(*spline, tf->position);
    };
    ctx.onViewportHandleMoved = [this](u32 index, const Math::Vec3& world) {
        auto& reg = ActiveScene().Registry();
        auto* spline = reg.try_get<Spline::SplineComponent>(m_selected);
        const auto* tf = reg.try_get<TransformComponent>(m_selected);
        if (!spline || !tf || index >= spline->points.size()) return;
        spline->points[index] = world - tf->position;
    };
    // Spline point placement: each click adds a point where the pointer meets
    // the landscape (or the ground plane through the spline).
    ctx.placementActive = [this] {
        return m_splinePlacement != kNullEntity && !m_runner.PlayScene() && ActiveScene().IsValid(m_splinePlacement);
    };
    ctx.onPlacementHover = [this](const Math::Vec3& origin, const Math::Vec3& direction) {
        m_placementHoverValid = Math::Dot(direction, direction) > 1e-12f &&
                                SplinePlacementHit(origin, direction, m_placementHover);
    };
    ctx.onPlacementClick = [this](const Math::Vec3& origin, const Math::Vec3& direction) {
        auto& reg = ActiveScene().Registry();
        auto* spline = reg.try_get<Spline::SplineComponent>(m_splinePlacement);
        auto* tf = reg.try_get<TransformComponent>(m_splinePlacement);
        Math::Vec3 hit;
        if (!spline || !tf || !SplinePlacementHit(origin, direction, hit)) return;
        if (spline->points.empty()) {
            tf->position = hit;  // the actor sits at the first point
            spline->points.push_back({0.0f, 0.0f, 0.0f});
        } else {
            spline->points.push_back(hit - tf->position);
        }
    };
    ctx.onViewportHandleHover = [this](i32 index) { m_splineHandleHover = index; };
    ctx.onViewportHandleSelect = [this](i32 index) {
        m_splinePointOwner = m_selected;
        m_splinePoint = index;
    };
    ctx.subTargetPosition = [this](Math::Vec3& world) { return SelectedSplinePoint(world); };
    ctx.onSubTargetMoved = [this](const Math::Vec3& world) {
        auto& reg = ActiveScene().Registry();
        auto* spline = reg.try_get<Spline::SplineComponent>(m_splinePointOwner);
        const auto* tf = reg.try_get<TransformComponent>(m_splinePointOwner);
        if (!spline || !tf || m_splinePoint < 0 || static_cast<usize>(m_splinePoint) >= spline->points.size()) return;
        spline->points[static_cast<usize>(m_splinePoint)] = world - tf->position;
    };
    ctx.onTransformBegin = [this] { BeginTransformEdit(); };
    ctx.onTransformEnd = [this](bool committed) { EndTransformEdit(committed); };

    // ProMesh mode: the viewport picks geometry and drives the gizmo against
    // the editable selection instead of the actor transform.
    ctx.proMeshMode = InProMeshEditor();
    {
        const Entity target = ProMeshTarget();
        ctx.proMeshHasTarget = target != kNullEntity;
        if (target != kNullEntity) {
            const auto& comp = ActiveScene().Registry().get<ProMeshComponent>(target);
            const auto& tf = ActiveScene().Registry().get<TransformComponent>(target);
            const ProMesh::MeshAdjacency adjacency = ProMesh::BuildAdjacency(comp.mesh);
            std::vector<u32> vertices;
            ProMeshSelectionVertices(comp.mesh, adjacency, m_proMeshPanel.SelectionMode(),
                                     m_proMeshSelection, vertices);
            const Math::Vec3 localPivot = ProMesh::SelectionPivot(comp.mesh, vertices);
            ctx.proMeshPivot = ProMeshTransformPoint(tf.Matrix(), localPivot);
            ctx.proMeshHasSelection =
                m_proMeshPanel.SelectionMode() == ProMesh::SelectionMode::Object ||
                !m_proMeshSelection.Empty();
        }
        // The Extrude tool keeps the transform gizmo on the picked faces: the
        // first drag builds the extrusion and the drag then slides the cap
        // (ProMeshBeginGizmo). Any other confirm-bar-driven tool still suppresses
        // the geometry gizmo so it cannot edit over the pending operation.
        if (m_pmToolMode && m_pmToolModeTool != Editor::Panels::ProMeshTool::Extrude)
            ctx.proMeshHasSelection = false;
    }
    ctx.onProMeshPickRay = [this](const Math::Vec3& origin, const Math::Vec3& dir, bool additive) {
        ProMeshPick(origin, dir, additive);
    };
    ctx.onProMeshBoxSelect = [this](const Math::Mat4& viewProj, const Math::Vec2& ndcMin,
                                    const Math::Vec2& ndcMax, bool additive, bool subtract) {
        ProMeshBoxSelect(viewProj, ndcMin, ndcMax, additive, subtract);
    };
    ctx.onProMeshSelectOp = [this](int op) {
        using Op = Editor::Panels::ProMeshSelectOp;
        const Op ops[] = {Op::Grow,  Op::Shrink, Op::Linked, Op::Inner,
                          Op::LoopX, Op::LoopY,  Op::LoopZ};
        if (op >= 0 && op < static_cast<int>(std::size(ops))) ApplyProMeshSelectOp(ops[op]);
    };
    ctx.onProMeshGizmoBegin = [this] { ProMeshBeginGizmo(); };
    ctx.onProMeshGizmoDrag = [this](const Math::Vec3& position, const Math::Vec3& rotationEuler,
                                    const Math::Vec3& scale, int mode) {
        ProMeshGizmoDrag(position, rotationEuler, scale, mode);
    };
    ctx.onProMeshGizmoEnd = [this](bool committed) { ProMeshEndGizmo(committed); };
    // ProMesh Create: interactive primitive placement.
    ctx.proMeshPlacing = m_pmPlaceArmed;
    ctx.onProMeshPlaceHover = [this](const Math::Vec3& origin, const Math::Vec3& dir) {
        ProMeshPlaceHover(origin, dir);
    };
    ctx.onProMeshPlaceClick = [this](const Math::Vec3& origin, const Math::Vec3& dir) {
        ProMeshPlaceDrop(origin, dir);
    };
    ctx.proMeshPlacePending = m_pmPlacePending != kNullEntity;
    if (ctx.proMeshPlacePending && ActiveScene().IsValid(m_pmPlacePending)) {
        if (const auto* tf = ActiveScene().Registry().try_get<TransformComponent>(m_pmPlacePending)) {
            ctx.proMeshPlacePivot = tf->position;
            ctx.proMeshPlaceRotation = tf->rotationEuler;
            ctx.proMeshPlaceScale = tf->scale;
        }
    }
    ctx.onProMeshPlaceGizmo = [this](const Math::Vec3& position, const Math::Vec3& rotationEuler,
                                     const Math::Vec3& scale, int /*mode*/) {
        if (!ActiveScene().IsValid(m_pmPlacePending)) return;
        auto* tf = ActiveScene().Registry().try_get<TransformComponent>(m_pmPlacePending);
        if (!tf) return;
        tf->position = position;
        tf->rotationEuler = rotationEuler;
        tf->scale = scale;
    };
    ctx.onProMeshPlaceGizmoBegin = [this] { m_pmPlaceGizmoDragging = true; };
    ctx.onProMeshPlaceGizmoEnd = [this](bool) { m_pmPlaceGizmoDragging = false; };
    ctx.materials = m_materials.get();
    ctx.jobs = m_jobs;
    ctx.tasks = m_tasks;
    ctx.sectionCount = [this](Entity e) -> u32 {
        const auto* mesh = ActiveScene().Registry().try_get<MeshRendererComponent>(e);
        return mesh ? m_bridge.SectionCount(*mesh) : 1u;
    };
    ctx.renderMaterialPreview = [this](const std::string& path, int shape, f32 yaw, f32 pitch,
                                       u32 width, u32 height, bool sky) -> TextureHandle {
        if (!m_preview) return 0;
        // The Material Editor panel's preview: keyed, so it re-renders only on change.
        constexpr u64 kPanelPreviewKey = 0x4D41'5450'5256'0001ull;
        return m_preview->Render(path, static_cast<PreviewShape>(std::clamp(shape, 0, 3)), yaw,
                                 pitch, width, height, sky, true, kPanelPreviewKey);
    };
    ctx.renderSkeletalMeshPreview = [this](const std::string& skeletonPath,
                                           const std::string& previewMeshPath,
                                           const std::string& animationPath, f64 animationTime,
                                           f32 yaw, f32 pitch,
                                           f32 zoom, f32 panX, f32 panY,
                                           u32 width, u32 height,
                                           bool showSky, bool showFloor,
                                           bool postProcessing, int lightingMode) -> TextureHandle {
        if (!m_preview) return 0;
        std::string meshPath = previewMeshPath;
        if (meshPath.empty()) {
            const auto skeletonFile = m_assetPaths.ToFile(skeletonPath);
            const AssetData* skeleton = skeletonFile ? m_assetRegistry.LookupByPath(*skeletonFile) : nullptr;
            if (!skeleton) return 0;
            if (!m_skeletonPreviewMeshIndexBuilt) RebuildSkeletonPreviewMeshIndex();
            const auto found = m_skeletonPreviewMeshesByAsset.find(ToString(skeleton->id));
            if (found == m_skeletonPreviewMeshesByAsset.end() || found->second.empty()) return 0;
            meshPath = found->second.front();
        } else if (!m_assetPaths.ToFile(meshPath, {"lskmesh"})) {
            return 0;
        }
        constexpr u64 kAnimationPreviewKey = 0x4C41'4247'5052'0001ull;
        return m_preview->RenderMesh(meshPath, animationPath, animationTime,
                                    yaw, pitch, zoom, panX, panY,
                                    width, height, showSky, showFloor,
                                    postProcessing, lightingMode,
                                    kAnimationPreviewKey);
    };
    ctx.renderSkeletalPosePreview = [this](const std::string& skeletonPath,
                                           const std::string& previewMeshPath,
                                           std::span<const Math::Mat4> localPose,
                                           f32 yaw, f32 pitch, f32 zoom,
                                           f32 panX, f32 panY, u32 width, u32 height,
                                           bool showSky, bool showFloor,
                                           bool postProcessing, int lightingMode) -> TextureHandle {
        if (!m_preview || localPose.empty()) return 0;
        std::string meshPath = previewMeshPath;
        if (meshPath.empty()) {
            const auto skeletonFile = m_assetPaths.ToFile(skeletonPath);
            const AssetData* skeleton = skeletonFile ? m_assetRegistry.LookupByPath(*skeletonFile) : nullptr;
            if (!skeleton) return 0;
            if (!m_skeletonPreviewMeshIndexBuilt) RebuildSkeletonPreviewMeshIndex();
            const auto found = m_skeletonPreviewMeshesByAsset.find(ToString(skeleton->id));
            if (found == m_skeletonPreviewMeshesByAsset.end() || found->second.empty()) return 0;
            meshPath = found->second.front();
        } else if (!m_assetPaths.ToFile(meshPath, {"lskmesh"})) {
            return 0;
        }
        constexpr u64 kAnimationPreviewKey = 0x4C41'4247'5052'0001ull;
        return m_preview->RenderMesh(meshPath, {}, 0.0,
                                    yaw, pitch, zoom, panX, panY,
                                    width, height, showSky, showFloor,
                                    postProcessing, lightingMode,
                                    kAnimationPreviewKey, localPose);
    };
    ctx.resolveAssetFile = [this](const std::string& path) { return m_assetPaths.ToFile(path); };
    ctx.assetThumbnail = [this](const std::string& path) { return AssetThumbnail(path); };
    ctx.listTextures = [this] { return ListAssets(false); };
    ctx.listMaterials = [this] { return ListAssets(true); };
    ctx.listMeshes = [this] {
        std::vector<std::string> out;
        for (AssetType type : {AssetType::Mesh, AssetType::SkeletalMesh}) {
            for (const AssetData* a : m_assetRegistry.Filter(type, std::nullopt, {})) {
                if (auto vp = m_assetPaths.ToVirtual(a->packagePath)) out.push_back(*vp);
            }
        }
        std::sort(out.begin(), out.end());
        return out;
    };
    ctx.isSkeletalMesh = [this](const std::string& path) {
        return m_assetPaths.ToFile(path, {"lskmesh"}).has_value();
    };
    ctx.previewMeshForSkeleton = [this](const std::string& skeletonPath) {
        const auto file = m_assetPaths.ToFile(skeletonPath, {"lskeleton"});
        const AssetData* skeleton = file ? m_assetRegistry.LookupByPath(*file) : nullptr;
        if (!skeleton) return std::string{};
        if (!m_skeletonPreviewMeshIndexBuilt) RebuildSkeletonPreviewMeshIndex();
        const auto found = m_skeletonPreviewMeshesByAsset.find(ToString(skeleton->id));
        if (found == m_skeletonPreviewMeshesByAsset.end() || found->second.empty())
            return std::string{};
        return found->second.front();
    };
    ctx.listAnimations = [this] {
        std::vector<std::string> out;
        for (const AssetData* asset : m_assetRegistry.FilterByType(AssetType::AnimationClip)) {
            if (auto path = m_assetPaths.ToVirtual(asset->packagePath)) out.push_back(*path);
        }
        std::sort(out.begin(), out.end());
        return out;
    };
    ctx.listAnimationBlueprints = [this] {
        std::vector<std::string> out;
        for (const AssetData* asset : m_assetRegistry.FilterByType(AssetType::AnimationBlueprint)) {
            if (auto path = m_assetPaths.ToVirtual(asset->packagePath)) out.push_back(*path);
        }
        std::sort(out.begin(), out.end());
        return out;
    };
    ctx.listXGraphs = [this] {
        std::vector<std::string> out;
        for (const AssetData* asset : m_assetRegistry.FilterByType(AssetType::XGraph)) {
            if (auto path = m_assetPaths.ToVirtual(asset->packagePath)) out.push_back(*path);
        }
        std::sort(out.begin(), out.end());
        return out;
    };
    ctx.listSounds = [this] {
        std::vector<std::string> out;
        for (const AssetData* asset : m_assetRegistry.FilterByType(AssetType::Sound)) {
            if (auto path = m_assetPaths.ToVirtual(asset->packagePath)) out.push_back(*path);
        }
        std::sort(out.begin(), out.end());
        return out;
    };
    ctx.listAudioMixers = [this] {
        std::vector<std::string> out;
        for (const AssetData* asset : m_assetRegistry.FilterByType(AssetType::AudioMixer)) {
            if (auto path = m_assetPaths.ToVirtual(asset->packagePath)) out.push_back(*path);
        }
        std::sort(out.begin(), out.end());
        return out;
    };
    ctx.listMixerBuses = [this](const std::string& mixerPath) {
        std::vector<std::string> out{std::string(Audio::kMasterBusName)};
        if (mixerPath.empty()) return out;
        if (auto file = m_assetPaths.ToFile(mixerPath, {"lmix"})) {
            Audio::AudioMixerAsset mixer;
            if (Audio::LoadMixerFromFile(mixer, *file)) {
                for (const auto& b : mixer.graph.Buses()) out.push_back(b.name);
            }
        }
        return out;
    };
    ctx.listInputAssets = [this] {
        // Input Action assets have no dedicated AssetType, so filter by extension.
        std::vector<std::string> out;
        for (const AssetData* asset : m_assetRegistry.FilterByName("")) {
            if (asset->packagePath.extension() != ".linput") continue;
            if (auto path = m_assetPaths.ToVirtual(asset->packagePath)) out.push_back(*path);
        }
        std::sort(out.begin(), out.end());
        return out;
    };
    ctx.listActionMaps = [this](const std::string& inputAsset) {
        std::vector<std::string> out;
        if (inputAsset.empty()) return out;
        auto file = m_assetPaths.ToFile(inputAsset, {"linput"});
        if (!file) return out;
        Input::LoadResult loaded = Input::LoadFromFile(*file);
        if (!loaded.ok) return out;
        for (const Input::ActionMap& map : loaded.asset.maps) out.push_back(map.name);
        return out;
    };
    ctx.meshSections = [this](Entity e) {
        std::vector<Editor::Panels::MeshSlotInfo> out;
        const auto* mesh = ActiveScene().Registry().try_get<MeshRendererComponent>(e);
        if (!mesh || !mesh->UsesMeshAsset()) return out;
        if (const auto* sections = m_bridge.Sections(mesh->mesh)) {
            for (const SceneRender::MeshSectionInfo& s : *sections) out.push_back({s.slotName, s.defaultMaterial});
        }
        return out;
    };
    ctx.onOpenAsset = [this](const std::string& path) { OpenMaterialEditor(path); };
    ctx.onOpenCanvas = [this](const auto& file) { OpenCanvasEditor(file); };
    ctx.onOpenLumeX = [this](const auto& file) { OpenLumeXEditor(file); };
    ctx.onOpenXGraph = [this](const auto& file) { OpenXGraphEditor(file); };
    ctx.onOpenMixer = [this](const auto& file) { OpenMixerEditor(file); };
    ctx.onOpenAssetWith = [this](const std::string& path, const std::string& editor) {
        if (!OpenGraphMaterialEditor(path, editor)) OpenMaterialEditor(path);
    };
    ctx.virtualPathOf = [this](const std::filesystem::path& file) {
        return m_assetPaths.ToVirtual(file).value_or(std::string{});
    };
    ctx.onCreateMaterial = [this](const std::filesystem::path& folder) {
        CreateMaterialAsset(folder);
    };
    ctx.onCreateCanvas = [this](const std::filesystem::path& folder) {
        CreateCanvasAsset(folder);
    };
    ctx.onCreateLumeX = [this](const std::filesystem::path& folder) {
        CreateLumeXAsset(folder);
    };
    ctx.onCreateAnimationBlueprint = [this](const std::filesystem::path& folder) {
        BeginCreateAnimationBlueprintAsset(folder);
    };
    ctx.onCreateXGraph = [this](const std::filesystem::path& folder) {
        CreateXGraphAsset(folder);
    };
    ctx.onCreateAudioMixer = [this](const std::filesystem::path& folder) {
        CreateAudioMixerAsset(folder);
    };
    ctx.onCreateInputAsset = [this](const std::filesystem::path& folder) {
        CreateInputAsset(folder);
    };
    ctx.onCreateMaterialInstance = [this](const std::string& parent,
                                          const std::filesystem::path& folder) {
        CreateMaterialInstanceAsset(parent, folder);
    };
    ctx.onCreateMaterialFromTextures = [this](const std::filesystem::path& texture) {
        CreateMaterialFromTextures(texture);
    };
    ctx.onDropMaterial = [this](const Math::Vec3& origin, const Math::Vec3& dir,
                                const std::string& path) { DropMaterial(origin, dir, path); };
    ctx.onDropLumeX = [this](const Math::Vec3& origin, const Math::Vec3& dir,
                             const std::string& effect) { DropLumeX(origin, dir, effect); };
    ctx.onMeshDragPreview = [this](const Math::Vec3& origin, const Math::Vec3& dir,
                                   const std::string& mesh) { PreviewMeshDrop(origin, dir, mesh); };
    ctx.onDropMesh = [this](const Math::Vec3& origin, const Math::Vec3& dir,
                            const std::string& mesh) { DropMesh(origin, dir, mesh); };
    ctx.onMeshDragEnd = [this] { m_bridge.ClearPlacementPreview(); };
    ctx.onCreatePrefab = [this](Entity actor, const std::filesystem::path& folder) { CreatePrefab(actor, folder); };
    ctx.onDropPrefab = [this](const Math::Vec3& origin, const Math::Vec3& dir, const std::string& prefab) {
        DropPrefab(origin, dir, prefab);
    };
    ctx.onPrefabAction = [this](Entity entity, Editor::Panels::PanelContext::PrefabAction action) {
        PrefabAction(entity, action);
    };
    ctx.onPrefabSaved = [this](const std::string& prefab) { SyncPrefab(prefab); };
    ctx.prefabExists = [this](const std::string& prefab) { return PrefabFile(prefab).has_value(); };
    ctx.onAssetRenamed = [this](const std::string& oldPath, const std::string& newPath) {
        // Unreal leaves a redirector; Luma fixes the open scene up directly.
        // Scenes that are not open keep the old path (see GOAL.md 5.6).
        const u32 changed = RetargetAssetReferences(ActiveScene(), oldPath, newPath) +
                            static_cast<u32>(RetargetPrefabLinks(ActiveScene(), oldPath,
                                                                 MakeAssetIdFromKey(newPath), newPath));
        m_bridge.OnMeshFileChanged(oldPath);
        if (m_preview) m_preview->OnMeshFileChanged(oldPath);
        if (m_characterPreview) m_characterPreview->OnMeshFileChanged(oldPath);
        if (changed > 0) {
            LUMA_USER_INFO("Content", "Updated {} reference(s) to '{}' in the open scene (save it to keep them)",
                           changed, newPath);
        }
    };
    ctx.onBrowseToAsset = [this](const std::string& path) {
        if (m_materials->IsInstance(path)) {
            if (auto file = m_assetPaths.ToFile(path, {"lmatinst"})) m_contentBrowser.BrowseTo(*file);
        } else if (auto file = m_assetPaths.ToFile(path, {"labg", "lxgraph", "lmat", "lmesh", "lskmesh", "lskeleton",
                                                          "lanim", "lprefab", "png", "jpg", "jpeg",
                                                          "tga", "bmp", "psd", "gif"})) {
            m_contentBrowser.BrowseTo(*file);
        }
    };
    ctx.inspectedAsset = [this]() -> AssetId {
        // Whichever was picked last: an asset click or an entity selection change.
        if (m_contentBrowser.AssetClicks() != m_seenAssetClicks) {
            m_seenAssetClicks = m_contentBrowser.AssetClicks();
            m_inspectAsset = true;
            m_inspectedEntity = m_selected;
        }
        if (m_selected != m_inspectedEntity) {
            m_inspectedEntity = m_selected;
            m_inspectAsset = false;
        }
        return m_inspectAsset ? m_contentBrowser.Selected() : AssetId{};
    };
    ctx.onEntityPicked = [this] { m_inspectAsset = false; };
    ctx.selectedAsset = [this]() -> std::string {
        const AssetData* a = m_assetRegistry.Lookup(m_contentBrowser.Selected());
        if (!a) return {};
        return m_assetPaths.ToVirtual(a->packagePath).value_or(std::string{});
    };
    ctx.onResetCamera = [this] {
        m_camYaw = kDefaultCamYaw;
        m_camPitch = kDefaultCamPitch;
        m_camDistance = kDefaultCamDistance;
        m_camTarget = Math::Vec3(0.0f, 0.0f, 0.0f);
    };
    return ctx;
}

// ---- Spline point placement ----

bool EditorScreen::SelectedSplinePoint(Math::Vec3& world) const {
    if (m_splinePoint < 0 || m_splinePointOwner != m_selected || m_splinePlacement != kNullEntity ||
        m_runner.PlayScene() || !ActiveScene().IsValid(m_selected))
        return false;
    const auto& reg = ActiveScene().Registry();
    const auto* spline = reg.try_get<Spline::SplineComponent>(m_selected);
    const auto* tf = reg.try_get<TransformComponent>(m_selected);
    if (!spline || !tf || static_cast<usize>(m_splinePoint) >= spline->points.size()) return false;
    world = tf->position + spline->points[static_cast<usize>(m_splinePoint)];
    return true;
}

void EditorScreen::BeginSplinePlacement(Entity e, bool clearPoints) {
    auto& reg = ActiveScene().Registry();
    if (!ActiveScene().IsValid(e) || m_runner.PlayScene()) return;
    auto* spline = reg.try_get<Spline::SplineComponent>(e);
    if (!spline) spline = &reg.emplace<Spline::SplineComponent>(e);
    if (clearPoints) spline->points.clear();
    m_splinePlacement = e;
    m_placementHoverValid = false;
    m_levelMode = LevelMode::Selection;
    LUMA_USER_INFO("Spline", "Click in the viewport to place points; Enter or Esc to finish, Backspace removes the last");
}

void EditorScreen::EndSplinePlacement() {
    if (m_splinePlacement == kNullEntity) return;
    const Entity e = m_splinePlacement;
    m_splinePlacement = kNullEntity;
    m_placementHoverValid = false;
    if (!ActiveScene().IsValid(e)) return;
    const auto* spline = ActiveScene().Registry().try_get<Spline::SplineComponent>(e);
    const auto* water = ActiveScene().Registry().try_get<Fluid::FluidShallowWaterComponent>(e);
    if (spline && water && water->shape != static_cast<u32>(Fluid::ShallowWaterShape::Rectangle)) {
        const usize need = water->shape == static_cast<u32>(Fluid::ShallowWaterShape::Lake) ? 3u : 2u;
        if (spline->points.size() >= need)
            LUMA_USER_INFO("Spline", "Spline placed ({} points): press Generate Water Body in the Inspector",
                           spline->points.size());
        else
            LUMA_USER_WARN("Spline", "A {} needs at least {} points", need == 3u ? "lake" : "river", need);
    }
}

bool EditorScreen::SplinePlacementHit(const Math::Vec3& origin, const Math::Vec3& direction, Math::Vec3& hit) const {
    // The landscape first; otherwise the horizontal plane through the spline
    // actor (y = 0 before its first point).
    if (m_landscapeSystem.Raycast(ActiveScene(), origin, direction, hit)) return true;
    f32 planeY = 0.0f;
    if (ActiveScene().IsValid(m_splinePlacement)) {
        const auto& reg = ActiveScene().Registry();
        const auto* spline = reg.try_get<Spline::SplineComponent>(m_splinePlacement);
        const auto* tf = reg.try_get<TransformComponent>(m_splinePlacement);
        if (spline && tf && !spline->points.empty()) planeY = tf->position.y + spline->points.back().y;
    }
    if (std::abs(direction.y) < 1e-5f) return false;
    const f32 t = (planeY - origin.y) / direction.y;
    if (t <= 0.0f) return false;
    hit = origin + direction * t;
    return true;
}

// ---- River / lake bodies shaping the landscape ----

void EditorScreen::UpdateWaterBodyLandscapes() {
    Scene& scene = ActiveScene();
    if (m_splinePlacement != kNullEntity &&
        (!scene.IsValid(m_splinePlacement) || m_selected != m_splinePlacement || m_runner.PlayScene() ||
         m_levelMode != LevelMode::Selection))
        EndSplinePlacement();
    if (m_runner.PlayScene() || m_landscapeStrokeActive || m_landscapeSystem.Stroking()) return;
    auto& reg = scene.Registry();
    Fluid::MigrateLegacyShallowWaterSplines(scene);

    Entity landEntity = kNullEntity;
    for (Entity e : reg.view<LandscapeComponent, TransformComponent>()) {
        landEntity = e;
        break;
    }
    const u32 landId = landEntity == kNullEntity ? 0u : static_cast<u32>(entt::to_integral(landEntity));
    // A point drag / scrub in progress re-shapes once it ends.
    const bool editing = m_propSessionOpen || m_propSpinDrag;

    auto restore = [&](WaterLandscapeState& st) {
        if (!st.original.empty() && landEntity != kNullEntity && st.landscapeId == landId)
            m_landscapeSystem.ApplyHeightPatch(scene, landEntity, st.x0, st.z0, st.w, st.h, st.original);
        st.original.clear();
        st.w = st.h = 0;
    };

    std::unordered_set<u32> seen;
    for (auto [e, tf, c] : reg.view<const TransformComponent, Fluid::FluidShallowWaterComponent>().each()) {
        const u32 id = static_cast<u32>(entt::to_integral(e));
        seen.insert(id);
        auto it = m_waterLandscape.find(id);
        if (it == m_waterLandscape.end()) {
            // First sight (scene load, undo of a delete): adopt what the body
            // says it wrote; it is restored and re-shaped below.
            WaterLandscapeState st;
            Fluid::WaterLandscapeRect r;
            std::vector<u16> original;
            u32 patchLand = 0;
            if (!c.landscapePatch.empty() &&
                Fluid::DecodeWaterLandscapePatch(c.landscapePatch, patchLand, r, original)) {
                st.landscapeId = patchLand;
                st.x0 = r.x0; st.z0 = r.z0; st.w = r.w; st.h = r.h;
                st.original = std::move(original);
            }
            it = m_waterLandscape.emplace(id, std::move(st)).first;
        }
        WaterLandscapeState& st = it->second;
        const auto* spline = reg.try_get<const Spline::SplineComponent>(e);
        const bool want = landEntity != kNullEntity && c.generated && c.affectLandscape && spline &&
                          c.shape != static_cast<u32>(Fluid::ShallowWaterShape::Rectangle);
        u64 key = 1;  // nothing applied
        if (want) {
            u64 h = 1469598103934665603ull;
            auto mix = [&h](const void* data, usize size) {
                const auto* b = static_cast<const u8*>(data);
                for (usize i = 0; i < size; ++i) h = (h ^ b[i]) * 1099511628211ull;
            };
            for (const Math::Vec3& p : spline->points) mix(&p, sizeof(p));
            mix(&tf.position, sizeof(tf.position));
            const f32 params[5] = {c.width, c.depth, c.shoreWidth, c.bankFalloff, static_cast<f32>(c.shape)};
            mix(params, sizeof(params));
            const auto& land = reg.get<LandscapeComponent>(landEntity);
            const auto& ltf = reg.get<TransformComponent>(landEntity);
            mix(&ltf.position, sizeof(ltf.position));
            mix(&ltf.rotationEuler, sizeof(ltf.rotationEuler));
            mix(&ltf.scale, sizeof(ltf.scale));
            const u32 layout[4] = {land.sectionSize, land.componentsX, land.componentsY, landId};
            mix(layout, sizeof(layout));
            mix(&land.quadSize, sizeof(land.quadSize));
            mix(&land.heightScale, sizeof(land.heightScale));
            key = h | 2u;
        }
        if (key == st.key) continue;
        if (editing && e == m_selected) continue;
        restore(st);
        if (want) {
            const auto& land = reg.get<LandscapeComponent>(landEntity);
            const Math::Mat4 world = reg.get<TransformComponent>(landEntity).Matrix();
            Fluid::WaterLandscapeRect r;
            const Terrain::TerrainData* terrain = m_landscapeSystem.Terrain();
            if (terrain && terrain->VertsX() == land.VertsX() && terrain->VertsY() == land.VertsY() &&
                Fluid::ShallowWaterLandscapeRect(c, *spline, tf.position, land, world, r)) {
                std::vector<u16> original(r.Count());
                for (u32 j = 0; j < r.h; ++j)
                    for (u32 i = 0; i < r.w; ++i)
                        original[static_cast<usize>(j) * r.w + i] = terrain->RawHeight(r.x0 + i, r.z0 + j);
                std::vector<u16> shaped = original;
                Fluid::ShapeLandscapeForWaterBody(c, *spline, tf.position, land, world, r, shaped);
                m_landscapeSystem.ApplyHeightPatch(scene, landEntity, r.x0, r.z0, r.w, r.h, shaped);
                st.landscapeId = landId;
                st.x0 = r.x0; st.z0 = r.z0; st.w = r.w; st.h = r.h;
                st.original = std::move(original);
            }
        }
        st.key = key;
        c.landscapePatch = st.original.empty()
                               ? std::string{}
                               : Fluid::EncodeWaterLandscapePatch(st.landscapeId, {st.x0, st.z0, st.w, st.h},
                                                                 st.original);
    }
    // Bodies that went away (deleted, component removed): give the landscape back.
    for (auto it = m_waterLandscape.begin(); it != m_waterLandscape.end();) {
        if (seen.count(it->first)) {
            ++it;
            continue;
        }
        restore(it->second);
        it = m_waterLandscape.erase(it);
    }
}

void EditorScreen::CreateLandscape() {
    auto view = ActiveScene().Registry().view<LandscapeComponent>();
    if (view.begin() != view.end()) {
        SelectOnly(*view.begin());
        LUMA_USER_WARN("Landscape", "This level already has a landscape; delete it to create a new one");
        return;
    }
    // No material chosen = no layers (the Default Material); the user adds an
    // auto material and its layers on the Paint tab.
    const Editor::Panels::NewLandscapeSettings& s = m_landscapePanel.NewSettings();

    Entity entity = ActiveScene().CreateEntity(UniqueEntityName(ActiveScene(), "Landscape"));
    auto& tf = ActiveScene().Registry().get<TransformComponent>(entity);
    tf.position = s.location;
    tf.rotationEuler = s.rotation;
    tf.scale = s.scale;
    auto& ls = ActiveScene().Registry().emplace<LandscapeComponent>(entity);
    ls.sectionSize = std::clamp(s.sectionSize, 1u, 255u);
    ls.componentsX = std::clamp(s.componentsX, 1u, 64u);
    ls.componentsY = std::clamp(s.componentsY, 1u, 64u);
    ls.quadSize = std::max(s.quadSize, 0.01f);
    ls.heightScale = std::max(s.heightScale, 1.0f);
    ls.gridSize = std::max(s.gridSize, 1u);
    ls.regionSize = std::max(s.regionSize, 1u);
    ls.streamingDistance = std::max(s.streamingDistance, 1.0f);
    ls.material = s.material;
    Editor::LandscapeSystem::InitializeFlat(ls);
    // Every landscape collides: objects rest on and hit the terrain in play.
    ActiveScene().Registry().emplace<TerrainColliderComponent>(entity);
    SelectOnly(entity);
    // Big landscapes need a far plane that reaches across them.
    const f32 span = std::max(ls.ExtentX() * s.scale.x, ls.ExtentY() * s.scale.z);
    m_farZ = std::max(m_farZ, std::min(span * 2.0f, 200000.0f));
    RecordLandscapeCreated(entity);
    LUMA_USER_INFO("Landscape", "Created a {}x{} landscape ({}x{} components of {} quads)", ls.VertsX(), ls.VertsY(),
                   ls.componentsX, ls.componentsY, ls.sectionSize);
}

void EditorScreen::SyncLandscapeHeightCache(const LandscapeComponent& ls, Entity entity,
                                            SceneRenderer& renderer) {
    const Terrain::TerrainData* terrain = m_landscapeSystem.Terrain();
    if (!terrain || terrain->Heights().empty()) return;
    // World mapping from the landscape's placement (axis-aligned: origin = the
    // entity's world position, extent from the component).
    Math::Vec3 origin{0.0f, 0.0f, 0.0f};
    if (const auto* tf = ActiveScene().Registry().try_get<TransformComponent>(entity)) origin = tf->position;
    m_landscapeHeightCacheParams = Material::MakeLandscapeHeightCacheParams(
        origin.x, origin.z, ls.ExtentX(), ls.ExtentY(), ls.heightScale);
    // The landscape surface an asset blends toward (evaluated per-layer).
    m_landscapeTerrainSpecValid = false;
    if (!ls.material.empty() && m_materials) {
        if (const Material::GraphMaterial* gm = m_materials->GetGraphMaterial(ls.material)) {
            if (const auto spec = Material::ReadLandscapeMaterialSpec(*gm)) {
                m_landscapeTerrainSpec = *spec;
                m_landscapeTerrainSpecValid = true;
            }
        }
    }
    // The u16 height field is the texture: upload it verbatim as R16 (linear).
    TextureUploadDesc desc;
    desc.width = terrain->VertsX();
    desc.height = terrain->VertsY();
    desc.format = TexturePixelFormat::R16;
    desc.srgb = false;
    desc.pixels = terrain->Heights().data();
    const GpuTextureHandle handle =
        m_bridge.SetRuntimeTexture(std::string(Material::kLandscapeHeightCachePath), desc, false, renderer);
    const bool resident = handle != kInvalidHandle;
    if (resident && !m_landscapeHeightCacheResident) {
        LUMA_USER_INFO("Landscape",
                       "Asset-blend height cache ready at '{}' ({}x{}). Height Sample mapping — "
                       "origin ({:.1f}, {:.1f}), size ({:.1f} x {:.1f}), base {:.1f}, range {:.1f}.",
                       Material::kLandscapeHeightCachePath, desc.width, desc.height,
                       m_landscapeHeightCacheParams.originX, m_landscapeHeightCacheParams.originZ,
                       m_landscapeHeightCacheParams.sizeX, m_landscapeHeightCacheParams.sizeZ,
                       m_landscapeHeightCacheParams.heightBase, m_landscapeHeightCacheParams.heightRange);
    }
    m_landscapeHeightCacheResident = resident;
}

void EditorScreen::LandscapeBeginHeightEdit() {
    const Terrain::TerrainData* t = m_landscapeSystem.Terrain();
    if (!t || m_history.Applying()) {
        m_landscapeEditCapturing = false;
        return;
    }
    m_landscapeHeightsBefore = t->Heights();  // snapshot the whole field once per stroke
    m_landscapeEditCapturing = true;
}

void EditorScreen::LandscapeRecordHeightEdit(const char* label) {
    if (!m_landscapeEditCapturing) return;
    m_landscapeEditCapturing = false;
    const Terrain::TerrainData* t = m_landscapeSystem.Terrain();
    if (!t) return;
    const std::vector<u16>& after = t->Heights();
    std::vector<u16> before;
    before.swap(m_landscapeHeightsBefore);
    if (before.empty() || before.size() != after.size()) return;

    Entity e = kNullEntity;
    for (Entity c : ActiveScene().Registry().view<LandscapeComponent>()) {
        e = c;
        break;
    }
    if (!ActiveScene().IsValid(e)) return;
    const LandscapeComponent& ls = ActiveScene().Registry().get<LandscapeComponent>(e);
    const u32 vertsX = ls.VertsX(), vertsY = ls.VertsY();
    if (static_cast<usize>(vertsX) * vertsY != after.size()) return;

    // Bounding rectangle of the changed vertices.
    u32 minX = vertsX, minY = vertsY, maxX = 0, maxY = 0;
    bool any = false;
    for (u32 y = 0; y < vertsY; ++y) {
        for (u32 x = 0; x < vertsX; ++x) {
            const usize i = static_cast<usize>(y) * vertsX + x;
            if (before[i] != after[i]) {
                any = true;
                minX = std::min(minX, x);
                maxX = std::max(maxX, x);
                minY = std::min(minY, y);
                maxY = std::max(maxY, y);
            }
        }
    }
    if (!any) return;
    const u32 w = maxX - minX + 1, h = maxY - minY + 1;
    std::vector<u16> beforeRect(static_cast<usize>(w) * h), afterRect(static_cast<usize>(w) * h);
    for (u32 j = 0; j < h; ++j) {
        for (u32 i = 0; i < w; ++i) {
            const usize src = static_cast<usize>(minY + j) * vertsX + (minX + i);
            const usize dst = static_cast<usize>(j) * w + i;
            beforeRect[dst] = before[src];
            afterRect[dst] = after[src];
        }
    }
    const u32 x0 = minX, y0 = minY;
    m_history.Push(
        label,
        [this, e, x0, y0, w, h, beforeRect] { m_landscapeSystem.ApplyHeightPatch(ActiveScene(), e, x0, y0, w, h, beforeRect); },
        [this, e, x0, y0, w, h, afterRect] { m_landscapeSystem.ApplyHeightPatch(ActiveScene(), e, x0, y0, w, h, afterRect); });
}

void EditorScreen::RecordLandscapeCreated(Entity e) {
    if (!ActiveScene().IsValid(e) || m_history.Applying()) return;
    std::string name = "Landscape";
    if (const auto* n = ActiveScene().Registry().try_get<NameComponent>(e)) name = n->name;
    const TransformComponent tf = ActiveScene().Registry().get<TransformComponent>(e);
    const LandscapeComponent ls = ActiveScene().Registry().get<LandscapeComponent>(e);
    m_history.Push(
        "Create Landscape", [this] { RemoveCurrentLandscape(); },
        [this, name, tf, ls] { RestoreLandscape(name, tf, ls); });
}

void EditorScreen::RestoreLandscape(const std::string& name, const TransformComponent& tf,
                                    const LandscapeComponent& ls) {
    Entity e = ActiveScene().CreateEntity(UniqueEntityName(ActiveScene(), name));
    ActiveScene().Registry().get<TransformComponent>(e) = tf;
    ActiveScene().Registry().emplace_or_replace<LandscapeComponent>(e, ls);
    ActiveScene().Registry().emplace_or_replace<TerrainColliderComponent>(e);
    SelectOnly(e);
    const f32 span = std::max(ls.ExtentX() * tf.scale.x, ls.ExtentY() * tf.scale.z);
    m_farZ = std::max(m_farZ, std::min(span * 2.0f, 200000.0f));
}

void EditorScreen::RemoveCurrentLandscape() {
    for (Entity e : ActiveScene().Registry().view<LandscapeComponent>()) {
        if (m_selected == e) SelectOnly(kNullEntity);
        ActiveScene().DestroyEntity(e);
        return;
    }
}

void EditorScreen::SaveLandscapeMaterial() {
    Editor::Panels::PanelContext probe;
    probe.scene = &ActiveScene();
    const std::string target = m_landscapePanel.MaterialTarget(probe);
    // Rebuild the landscape's auto material in place, or save a new one.
    std::string path;
    if (!target.empty() && m_landscapePanel.SpecReadable()) {
        path = target;
    } else {
        path = UniqueMaterialPath("/Game/Landscape/M_Landscape");
    }
    Material::LandscapeMaterialSpec spec = m_landscapePanel.MaterialSpec();
    spec.name = path.substr(path.find_last_of('/') + 1);
    m_materials->SetGraphMaterial(path, Material::BuildLandscapeMaterial(spec));
    std::string err;
    if (!m_materials->SaveGraphAsset(path, &err)) {
        LUMA_USER_ERROR("Landscape", "Could not save the landscape material '{}': {}", path, err);
        m_materials->Revert(path);
        return;
    }
    m_assetRegistry.Scan();
    auto view = ActiveScene().Registry().view<LandscapeComponent>();
    if (view.begin() != view.end()) {
        ActiveScene().Registry().get<LandscapeComponent>(*view.begin()).material = path;
    } else {
        m_landscapePanel.NewSettings().material = path;
    }
    m_landscapePanel.MaterialSaved(path);
    LUMA_USER_INFO("Landscape", "{} landscape material '{}'", path == target ? "Saved" : "Created", path);
}

Editor::LandscapeBrushSettings EditorScreen::LandscapeBrush() const {
    using Editor::Panels::LandscapeFalloff;
    using Editor::Panels::LandscapeTool;
    const Editor::Panels::LandscapeBrushState& b = m_landscapePanel.Brush();
    Editor::LandscapeBrushSettings out;
    switch (b.tool) {
        case LandscapeTool::Sculpt: out.tool = Editor::LandscapeSculptTool::Sculpt; break;
        case LandscapeTool::Erase: out.tool = Editor::LandscapeSculptTool::Erase; break;
        case LandscapeTool::Smooth: out.tool = Editor::LandscapeSculptTool::Smooth; break;
        case LandscapeTool::Flatten: out.tool = Editor::LandscapeSculptTool::Flatten; break;
        case LandscapeTool::Ramp: out.tool = Editor::LandscapeSculptTool::Ramp; break;
        case LandscapeTool::Erosion: out.tool = Editor::LandscapeSculptTool::Erosion; break;
        case LandscapeTool::Noise: out.tool = Editor::LandscapeSculptTool::Noise; break;
    }
    switch (b.falloffType) {
        case LandscapeFalloff::Smooth: out.falloffType = Luma::Terrain::BrushFalloffType::Smooth; break;
        case LandscapeFalloff::Linear: out.falloffType = Luma::Terrain::BrushFalloffType::Linear; break;
        case LandscapeFalloff::Spherical: out.falloffType = Luma::Terrain::BrushFalloffType::Spherical; break;
        case LandscapeFalloff::Tip: out.falloffType = Luma::Terrain::BrushFalloffType::Tip; break;
    }
    out.radius = std::max(b.size, 0.1f);
    out.falloff = std::clamp(b.falloff, 0.0f, 1.0f);
    out.strength = std::clamp(b.strength, 0.0f, 1.0f);
    out.erosionTalusDeg = b.erosionTalusDeg;
    return out;
}

void EditorScreen::LandscapeStroke(const Math::Vec3& origin, const Math::Vec3& direction, bool invert) {
    // Manage > Select: a click picks the partition cell under the pointer
    // (Shift toggles it into the selection; a click off the landscape clears).
    if (m_landscapePanel.SelectingCells()) {
        if (m_landscapeStrokeActive) return;  // once per click, not per drag frame
        m_landscapeStrokeActive = true;
        Math::Vec3 hit;
        if (!m_landscapeSystem.Raycast(ActiveScene(), origin, direction, hit) ||
            !m_landscapeSystem.SelectProxyAt(ActiveScene(), hit, invert)) {
            if (!invert) m_landscapeSystem.ClearProxySelection();
        }
        return;
    }
    // Otherwise only the Sculpt tab edits heights (Paint clicks do nothing).
    if (m_landscapePanel.Tab() != Editor::Panels::LandscapeTab::Sculpt) return;
    const auto now = std::chrono::steady_clock::now();
    f32 dt = 1.0f / 60.0f;
    if (m_landscapeStrokeActive) {
        dt = std::chrono::duration<f32>(now - m_landscapeStrokeTime).count();
    } else {
        LandscapeBeginHeightEdit();  // snapshot heights for undo on the first dab
    }
    m_landscapeStrokeActive = true;
    m_landscapeStrokeTime = now;
    m_landscapeSystem.Stroke(ActiveScene(), origin, direction, LandscapeBrush(), invert, dt);
}

void EditorScreen::DrawNewLandscapePreview() {
    // Unreal shows the new landscape's footprint before it exists: the
    // component grid (green) and the World Partition streaming proxies (cyan),
    // at the chosen location / rotation / scale.
    const Editor::Panels::NewLandscapeSettings& s = m_landscapePanel.NewSettings();
    TransformComponent tf;
    tf.position = s.location;
    tf.rotationEuler = s.rotation;
    tf.scale = s.scale;
    const Math::Mat4 m = tf.Matrix();
    auto world = [&m](f32 x, f32 z) {
        return Math::Vec3(m.m[0] * x + m.m[8] * z + m.m[12], m.m[1] * x + m.m[9] * z + m.m[13],
                          m.m[2] * x + m.m[10] * z + m.m[14]);
    };
    const f32 comp = static_cast<f32>(std::max(s.sectionSize, 1u)) * std::max(s.quadSize, 0.01f);
    const u32 cx = std::clamp(s.componentsX, 1u, 64u), cy = std::clamp(s.componentsY, 1u, 64u);
    const f32 ex = comp * static_cast<f32>(cx), ez = comp * static_cast<f32>(cy);
    const f32 x0 = -ex * 0.5f, z0 = -ez * 0.5f;
    const u32 g = std::max(s.gridSize, 1u);
    const Math::Vec3 compColor{0.35f, 0.95f, 0.35f};
    const Math::Vec3 proxyColor{0.3f, 0.85f, 1.0f};
    auto& dd = DebugDrawer();
    for (u32 i = 0; i <= cy; ++i) {
        const bool proxy = i % g == 0 || i == cy;
        const f32 z = z0 + comp * static_cast<f32>(i);
        dd.Line(world(x0, z), world(x0 + ex, z), proxy ? proxyColor : compColor);
    }
    for (u32 i = 0; i <= cx; ++i) {
        const bool proxy = i % g == 0 || i == cx;
        const f32 x = x0 + comp * static_cast<f32>(i);
        dd.Line(world(x, z0), world(x, z0 + ez), proxy ? proxyColor : compColor);
    }
    // Quad grid inside the component under the origin, so the density reads
    // at a glance (only when it is not a wall of lines).
    const u32 section = std::max(s.sectionSize, 1u);
    if (section <= 64) {
        const Math::Vec3 quadColor{0.2f, 0.5f, 0.2f};
        const u32 ox = cx / 2, oz = cy / 2;
        const f32 bx = x0 + comp * static_cast<f32>(ox), bz = z0 + comp * static_cast<f32>(oz);
        const f32 q = std::max(s.quadSize, 0.01f);
        for (u32 i = 1; i < section; ++i) {
            dd.Line(world(bx + q * static_cast<f32>(i), bz), world(bx + q * static_cast<f32>(i), bz + comp), quadColor);
            dd.Line(world(bx, bz + q * static_cast<f32>(i)), world(bx + comp, bz + q * static_cast<f32>(i)), quadColor);
        }
    }
}

// --- ProMesh mode --------------------------------------------------------------

void EditorScreen::SetLevelMode(LevelMode mode) {
    if (m_levelMode == mode) return;
    m_levelMode = mode;
}

void EditorScreen::EnterProMeshMode() {
    m_proMeshSelection.Clear();
    m_proMeshDragging = false;
    m_proMeshTarget = kNullEntity;
    // Follow the selected ProMesh actor when there is one.
    if (ActiveScene().IsValid(m_selected) &&
        ActiveScene().Registry().all_of<ProMeshComponent>(m_selected)) {
        m_proMeshTarget = m_selected;
    }
    RefreshProMeshPanel();
}

void EditorScreen::ExitProMeshMode() {
    m_proMeshDragging = false;
    m_proMeshSelection.Clear();
    m_proMeshDragStart = {};
    CancelProMeshPlacement();  // disarm + discard any un-accepted primitive
    m_pmToolMode = false;
    m_proMeshPanel.SetToolModeActive(false);
}

Entity EditorScreen::ProMeshTarget() const {
    if (ActiveScene().IsValid(m_proMeshTarget) &&
        ActiveScene().Registry().all_of<ProMeshComponent>(m_proMeshTarget)) {
        return m_proMeshTarget;
    }
    if (ActiveScene().IsValid(m_selected) &&
        ActiveScene().Registry().all_of<ProMeshComponent>(m_selected)) {
        return m_selected;
    }
    return kNullEntity;
}

void EditorScreen::RefreshProMeshPanel() {
    // Follow the outliner selection while in ProMesh mode.
    if (ActiveScene().IsValid(m_selected) &&
        ActiveScene().Registry().all_of<ProMeshComponent>(m_selected)) {
        m_proMeshTarget = m_selected;
    }
    Editor::Panels::ProMeshPanelStats stats;
    const Entity target = ProMeshTarget();
    if (target != kNullEntity) {
        const auto& mesh = ActiveScene().Registry().get<ProMeshComponent>(target).mesh;
        stats.hasTarget = true;
        stats.vertices = mesh.VertexCount();
        stats.faces = mesh.FaceCount();
        stats.triangles = ProMesh::TriangleCount(mesh);
        stats.edges = static_cast<u32>(ProMesh::BuildAdjacency(mesh).edges.size());
        stats.selVertices = static_cast<u32>(m_proMeshSelection.vertices.size());
        stats.selEdges = static_cast<u32>(m_proMeshSelection.edges.size());
        stats.selFaces = static_cast<u32>(m_proMeshSelection.faces.size());
        stats.materials = mesh.materials;
    }
    m_proMeshPanel.SetStats(stats);
}

void EditorScreen::CreateProMeshActor() {
    const Entity e = ActiveScene().CreateEntity(UniqueEntityName(ActiveScene(), "ProMesh"));
    auto& comp = ActiveScene().Registry().emplace<ProMeshComponent>(e);
    comp.mesh.materials.push_back("");
    comp.mesh.Touch();
    SelectOnly(e);
    m_proMeshTarget = e;
    RecordCreatedEntities({e}, "Create ProMesh");
    RefreshProMeshPanel();
}

void EditorScreen::CreateProMeshPrimitive(ProMesh::PrimitiveKind kind,
                                          const ProMesh::PrimitiveParams& params) {
    Entity target = ProMeshTarget();
    if (target == kNullEntity) {
        CreateProMeshActor();
        target = ProMeshTarget();
        if (target == kNullEntity) return;
    }
    const std::string label = std::string("Create ") + ProMesh::PrimitiveName(kind);
    if (ProMeshEdit(label, [&](ProMesh::EditableMesh& mesh, std::string& error) {
            return ProMesh::BuildPrimitive(kind, params, mesh, &error);
        })) {
        m_proMeshSelection.Clear();
        RefreshProMeshPanel();
    }
}

// --- ProMesh Create: interactive primitive placement -----------------------

void EditorScreen::ArmProMeshPlacement(ProMesh::PrimitiveKind kind) {
    ProMeshPlaceDiscard();  // a new placement abandons any un-accepted one
    ExitProMeshToolMode();  // arming a create leaves any live tool mode
    m_pmPlaceArmed = true;
    m_pmPlaceKind = kind;
    m_pmPlaceHoverValid = false;
}

void EditorScreen::CancelProMeshPlacement() {
    m_pmPlaceArmed = false;
    m_pmPlaceHoverValid = false;
    ProMeshPlaceDiscard();
}

void EditorScreen::ProMeshPlaceHover(const Math::Vec3& origin, const Math::Vec3& dir) {
    m_pmPlaceHoverValid = false;
    if (!m_pmPlaceArmed || Math::Dot(dir, dir) <= 1e-12f) return;
    // Snap to the landscape if there is one, otherwise the ground plane (Y = 0).
    Math::Vec3 hit;
    if (m_landscapeSystem.Raycast(ActiveScene(), origin, dir, hit)) {
        m_pmPlaceHover = hit;
        m_pmPlaceHoverValid = true;
        return;
    }
    if (std::abs(dir.y) < 1e-5f) return;
    const f32 tHit = (0.0f - origin.y) / dir.y;
    if (tHit <= 0.0f) return;
    m_pmPlaceHover = origin + dir * tHit;
    m_pmPlaceHoverValid = true;
}

void EditorScreen::ProMeshPlaceDrop(const Math::Vec3& origin, const Math::Vec3& dir) {
    if (!m_pmPlaceArmed) return;
    ProMeshPlaceHover(origin, dir);
    if (!m_pmPlaceHoverValid) return;
    const ProMesh::PrimitiveKind kind = m_pmPlaceKind;
    ProMesh::PrimitiveParams params = ProMesh::DefaultPrimitiveParams(kind);
    ProMesh::ApplyPrimitiveDerivations(kind, params);
    Scene& scene = ActiveScene();
    const Entity e = scene.CreateEntity(UniqueEntityName(scene, "ProMesh"));
    auto& comp = scene.Registry().emplace<ProMeshComponent>(e);
    std::string err;
    if (!ProMesh::BuildPrimitive(kind, params, comp.mesh, &err)) {
        scene.DestroyEntity(e);
        LUMA_USER_WARN("ProMesh", "Could not create {}: {}", ProMesh::PrimitiveName(kind), err);
        return;
    }
    if (comp.mesh.materials.empty()) comp.mesh.materials.push_back("");
    // The placed primitive stays parametric until the first destructive edit.
    comp.parametric = (kind != ProMesh::PrimitiveKind::Empty &&
                       kind != ProMesh::PrimitiveKind::CustomPolygon);
    comp.primitiveKind = kind;
    comp.primitiveParams = params;
    comp.mesh.Touch();
    // Every placed primitive gets a mesh collider: a convex hull built from the
    // live geometry at play, so edits and extrusions update collision with no
    // extra sync. Empty meshes contribute no hull and are simply ignored.
    scene.Registry().emplace<MeshColliderComponent>(e);
    // CreateEntity already adds a TransformComponent; re-emplacing would assert.
    // Rest the primitive's base on the hit surface instead of burying its centre.
    Math::Vec3 pos = m_pmPlaceHover;
    const ProMesh::MeshBounds pb = ProMesh::PrimitiveBounds(kind, params);
    if (pb.valid) pos.y -= pb.min.y;
    scene.Registry().get<TransformComponent>(e).position = pos;
    SelectOnly(e);
    m_proMeshTarget = e;
    m_pmPlacePending = e;
    // One drop per arm: the user accepts / cancels, then picks again to place more.
    m_pmPlaceArmed = false;
    m_pmPlaceHoverValid = false;
    RefreshProMeshPanel();
}

void EditorScreen::ProMeshPlaceAccept() {
    if (m_pmPlacePending == kNullEntity) return;
    const Entity e = m_pmPlacePending;
    m_pmPlacePending = kNullEntity;
    m_pmPlaceGizmoDragging = false;
    if (ActiveScene().IsValid(e))
        RecordCreatedEntities({e}, "Create " + std::string(ProMesh::PrimitiveName(m_pmPlaceKind)));
    RefreshProMeshPanel();
}

void EditorScreen::ProMeshPlaceDiscard() {
    if (m_pmPlacePending == kNullEntity) return;
    const Entity e = m_pmPlacePending;
    m_pmPlacePending = kNullEntity;
    m_pmPlaceGizmoDragging = false;
    if (ActiveScene().IsValid(e)) {
        if (m_proMeshTarget == e) m_proMeshTarget = kNullEntity;
        if (m_selected == e) SelectOnly(kNullEntity);
        ActiveScene().DestroyEntity(e);
    }
    m_proMeshSelection.Clear();
    RefreshProMeshPanel();
}

void EditorScreen::DrawProMeshPlaceOverlay(Slate::Context& ui, const Rect& viewport) {
    if (m_pmPlacePending == kNullEntity || viewport.w < 40.0f) return;
    Slate::Theme& t = ui.theme();
    const f32 w = 320.0f, h = 44.0f;
    const Rect bar{viewport.x + (viewport.w - w) * 0.5f, viewport.Bottom() - h - 20.0f, w, h};
    ui.PanelRoundedBordered(bar, t.surface2, t.outline, t.radius.md, t.border.hairline);
    ui.LabelIn({bar.x + 14.0f, bar.y, 150.0f, bar.h},
               std::string("Create ") + ProMesh::PrimitiveName(m_pmPlaceKind), t.text);
    const Rect accept{bar.Right() - 158.0f, bar.y + 7.0f, 84.0f, bar.h - 14.0f};
    const Rect cancel{bar.Right() - 68.0f, bar.y + 7.0f, 60.0f, bar.h - 14.0f};
    if (ui.PrimaryButton(Slate::Context::ID("pm.place.accept"), accept, "Accept")) ProMeshPlaceAccept();
    if (ui.Button(Slate::Context::ID("pm.place.cancel"), cancel, "Cancel")) ProMeshPlaceDiscard();
    if (!m_pmPlaceGizmoDragging && ui.keyEscape()) ProMeshPlaceDiscard();
}

// --- ProMesh interactive tool mode (Extrude, ...) --------------------------

bool EditorScreen::ProMeshOperationPending() const {
    return m_pmPlacePending != kNullEntity || m_pmToolMode;
}

void EditorScreen::EnterProMeshToolMode(Editor::Panels::ProMeshTool tool) {
    // A tool mode runs on a committed ProMesh actor; it is not a create.
    ProMeshPlaceDiscard();
    m_pmPlaceArmed = false;
    const Entity target = ProMeshTarget();
    if (target == kNullEntity) {
        LUMA_USER_WARN("ProMesh", "Select a ProMesh actor first");
        m_pmToolMode = false;
        m_proMeshPanel.SetToolModeActive(false);
        return;
    }
    m_pmToolMode = true;
    m_pmToolModeTool = tool;
    // Start a fresh element pick for the operation.
    m_proMeshSelection.Clear();
    m_proMeshPanel.SetSelectionMode(ProMesh::SelectionMode::Face);
    m_proMeshPanel.SetToolModeActive(true);
    RefreshProMeshPanel();
}

void EditorScreen::ApplyProMeshToolMode() {
    if (!m_pmToolMode) return;
    ApplyProMeshTool();  // reads m_proMeshPanel.Tool() + current selection, one undo step
    m_pmToolMode = false;
    m_proMeshPanel.SetToolModeActive(false);
}

void EditorScreen::ExitProMeshToolMode() {
    if (!m_pmToolMode) return;
    m_pmToolMode = false;
    m_proMeshSelection.Clear();
    m_proMeshPanel.SetToolModeActive(false);
    RefreshProMeshPanel();
}

void EditorScreen::DrawProMeshToolOverlay(Slate::Context& ui, const Rect& viewport) {
    if (!m_pmToolMode || viewport.w < 40.0f) return;
    Slate::Theme& t = ui.theme();
    const f32 w = 360.0f, h = 44.0f;
    const Rect bar{viewport.x + (viewport.w - w) * 0.5f, viewport.Bottom() - h - 20.0f, w, h};
    ui.PanelRoundedBordered(bar, t.surface2, t.outline, t.radius.md, t.border.hairline);
    const u32 count = static_cast<u32>(m_proMeshSelection.faces.size());
    const char* toolName = "Operation";
    switch (m_pmToolModeTool) {
        case Editor::Panels::ProMeshTool::Extrude:     toolName = "Extrude Faces"; break;
        case Editor::Panels::ProMeshTool::Inset:       toolName = "Inset Faces"; break;
        case Editor::Panels::ProMeshTool::Duplicate:   toolName = "Duplicate Faces"; break;
        case Editor::Panels::ProMeshTool::DeleteFaces: toolName = "Delete Faces"; break;
        case Editor::Panels::ProMeshTool::FlipNormals: toolName = "Flip Normals"; break;
        default: break;
    }
    const bool isExtrude = m_pmToolModeTool == Editor::Panels::ProMeshTool::Extrude;
    std::string label = std::string(toolName);
    if (count == 0)
        label += "  —  pick faces in the viewport";
    else if (isExtrude)
        label += "  (" + std::to_string(count) + ")  —  drag the gizmo to extrude";
    else
        label += "  (" + std::to_string(count) + " faces)";
    ui.LabelIn({bar.x + 14.0f, bar.y, w - 180.0f, bar.h}, label, t.text);
    const Rect done{bar.Right() - 158.0f, bar.y + 7.0f, 84.0f, bar.h - 14.0f};
    const Rect cancel{bar.Right() - 68.0f, bar.y + 7.0f, 60.0f, bar.h - 14.0f};
    // Extrude is interactive (drag the gizmo to extrude): Done just leaves the
    // tool. A non-interactive confirm-bar tool applies its fixed op on Done.
    if (ui.PrimaryButton(Slate::Context::ID("pm.tool.done"), done, "Done")) {
        if (isExtrude) ExitProMeshToolMode();
        else ApplyProMeshToolMode();
    }
    if (ui.Button(Slate::Context::ID("pm.tool.cancel"), cancel, "Cancel")) ExitProMeshToolMode();
    if (ui.keyEscape()) ExitProMeshToolMode();
}

bool EditorScreen::ProMeshEdit(
    const std::string& label,
    const std::function<bool(ProMesh::EditableMesh&, std::string&)>& mutate) {
    const Entity target = ProMeshTarget();
    if (target == kNullEntity) {
        LUMA_USER_WARN("ProMesh", "Select a ProMesh actor first");
        return false;
    }
    auto* comp = ActiveScene().Registry().try_get<ProMeshComponent>(target);
    if (!comp) return false;
    ProMesh::EditableMesh before = comp->mesh;
    // Capture the parametric source so undo can restore it: a destructive edit
    // commits a parametric primitive to a free-form mesh (one-way), which this
    // step must be able to reverse.
    const bool beforeParametric = comp->parametric;
    const ProMesh::PrimitiveKind beforeKind = comp->primitiveKind;
    const ProMesh::PrimitiveParams beforeParams = comp->primitiveParams;
    std::string error;
    if (!mutate(comp->mesh, error)) {
        comp->mesh = std::move(before);
        if (!error.empty()) LUMA_USER_WARN("ProMesh", "{}", error);
        return false;
    }
    comp->mesh.Touch();
    if (comp->parametric) {
        LUMA_USER_INFO("ProMesh", "{} is now an editable mesh (parametric properties no longer apply).",
                       ProMesh::PrimitiveName(comp->primitiveKind));
        comp->parametric = false;
    }
    ProMesh::EditableMesh after = comp->mesh;
    auto previous = std::make_shared<ProMesh::EditableMesh>(std::move(before));
    auto next = std::make_shared<ProMesh::EditableMesh>(std::move(after));
    const Entity e = target;
    m_history.Push(
        label,
        [this, e, previous, beforeParametric, beforeKind, beforeParams] {
            if (auto* c = ActiveScene().Registry().try_get<ProMeshComponent>(e)) {
                c->mesh = *previous;
                c->parametric = beforeParametric;
                c->primitiveKind = beforeKind;
                c->primitiveParams = beforeParams;
                c->mesh.Touch();
            }
        },
        [this, e, next] {
            if (auto* c = ActiveScene().Registry().try_get<ProMeshComponent>(e)) {
                c->mesh = *next;
                c->parametric = false;
                c->mesh.Touch();
            }
        });
    return true;
}

bool EditorScreen::RegenerateParametricProMesh(Entity target,
                                               const ProMesh::PrimitiveParams& rawParams,
                                               const std::string& label) {
    if (target == kNullEntity) return false;
    auto* comp = ActiveScene().Registry().try_get<ProMeshComponent>(target);
    if (!comp || !comp->parametric) return false;

    ProMesh::PrimitiveParams params = rawParams;
    ProMesh::ApplyPrimitiveDerivations(comp->primitiveKind, params);

    ProMesh::EditableMesh newMesh;
    std::string err;
    if (!ProMesh::BuildPrimitive(comp->primitiveKind, params, newMesh, &err)) {
        LUMA_USER_WARN("ProMesh", "{}", err);
        return false;
    }
    // Keep the component's material slots; a parametric primitive is single
    // material, so every regenerated face still references slot 0.
    if (!comp->mesh.materials.empty()) newMesh.materials = comp->mesh.materials;
    else if (newMesh.materials.empty()) newMesh.materials.push_back("");

    ProMesh::EditableMesh before = comp->mesh;
    const ProMesh::PrimitiveParams beforeParams = comp->primitiveParams;
    comp->mesh = newMesh;
    comp->primitiveParams = params;
    comp->mesh.Touch();

    auto previous = std::make_shared<ProMesh::EditableMesh>(std::move(before));
    auto next = std::make_shared<ProMesh::EditableMesh>(comp->mesh);
    const ProMesh::PrimitiveParams afterParams = params;
    const Entity e = target;
    m_history.Push(
        label,
        [this, e, previous, beforeParams] {
            if (auto* c = ActiveScene().Registry().try_get<ProMeshComponent>(e)) {
                c->mesh = *previous;
                c->primitiveParams = beforeParams;
                c->mesh.Touch();
            }
        },
        [this, e, next, afterParams] {
            if (auto* c = ActiveScene().Registry().try_get<ProMeshComponent>(e)) {
                c->mesh = *next;
                c->primitiveParams = afterParams;
                c->mesh.Touch();
            }
        });
    RefreshProMeshPanel();
    return true;
}

void EditorScreen::ApplyProMeshTool() {
    using Tool = Editor::Panels::ProMeshTool;
    const Tool tool = m_proMeshPanel.Tool();
    if (tool == Tool::Select) return;
    if (tool == Tool::Move || tool == Tool::Rotate || tool == Tool::Scale) {
        m_gizmo.SetMode(tool == Tool::Move     ? GizmoMode::Translate
                        : tool == Tool::Rotate ? GizmoMode::Rotate
                                               : GizmoMode::Scale);
        return;
    }
    const Entity target = ProMeshTarget();
    if (target == kNullEntity) {
        LUMA_USER_WARN("ProMesh", "Select a ProMesh actor first");
        return;
    }
    auto* comp = ActiveScene().Registry().try_get<ProMeshComponent>(target);
    if (!comp) return;
    const ProMesh::MeshAdjacency adjacency = ProMesh::BuildAdjacency(comp->mesh);
    const ProMesh::SelectionMode mode = m_proMeshPanel.SelectionMode();
    std::vector<u32> faces;
    std::vector<u32> vertices;
    std::vector<u32> edges;
    ProMeshSelectionFaces(comp->mesh, adjacency, mode, m_proMeshSelection, faces);
    ProMeshSelectionVertices(comp->mesh, adjacency, mode, m_proMeshSelection, vertices);
    ProMeshSelectionEdges(comp->mesh, adjacency, mode, m_proMeshSelection, edges);

    bool ok = false;
    const char* label = "Modify";
    switch (tool) {
        case Tool::Extrude:
            if (mode == ProMesh::SelectionMode::Edge) {
                label = "Extrude Edges";
                if (edges.empty()) {
                    LUMA_USER_WARN("ProMesh", "Select one or more edges to extrude");
                    break;
                }
                ok = ProMeshEdit(label, [&](ProMesh::EditableMesh& mesh, std::string& error) {
                    const ProMesh::MeshAdjacency adj = ProMesh::BuildAdjacency(mesh);
                    return ProMesh::ExtrudeEdges(mesh, adj, edges, m_proMeshPanel.ExtrudeDistance(),
                                                 &error);
                });
                break;
            }
            label = "Extrude";
            ok = ProMeshEdit(label, [&](ProMesh::EditableMesh& mesh, std::string& error) {
                return ProMesh::ExtrudeFaces(mesh, faces, m_proMeshPanel.ExtrudeDistance(), &error);
            });
            break;
        case Tool::Inset:
            label = "Inset";
            ok = ProMeshEdit(label, [&](ProMesh::EditableMesh& mesh, std::string& error) {
                return ProMesh::InsetFaces(mesh, faces, m_proMeshPanel.InsetAmount(), &error);
            });
            break;
        case Tool::Bevel:
            label = "Bevel Edges";
            if (edges.empty()) {
                LUMA_USER_WARN("ProMesh", "Select one or more edges to bevel");
                break;
            }
            ok = ProMeshEdit(label, [&](ProMesh::EditableMesh& mesh, std::string& error) {
                const ProMesh::MeshAdjacency adj = ProMesh::BuildAdjacency(mesh);
                return ProMesh::BevelEdges(mesh, adj, edges, m_proMeshPanel.BevelAmount(),
                                           m_proMeshPanel.BevelSegments(), &error);
            });
            break;
        case Tool::Duplicate:
            label = "Duplicate Faces";
            ok = ProMeshEdit(label, [&](ProMesh::EditableMesh& mesh, std::string& error) {
                return ProMesh::DuplicateFaces(mesh, faces, nullptr, &error);
            });
            break;
        case Tool::DeleteFaces:
            label = "Delete Faces";
            ok = ProMeshEdit(label, [&](ProMesh::EditableMesh& mesh, std::string& error) {
                return ProMesh::DeleteFaces(mesh, faces, &error);
            });
            break;
        case Tool::Weld:
            label = "Weld Vertices";
            ok = ProMeshEdit(label, [&](ProMesh::EditableMesh& mesh, std::string& error) {
                return ProMesh::MergeByDistance(mesh, vertices, m_proMeshPanel.WeldDistance(), &error);
            });
            break;
        case Tool::Subdivide:
            label = "Subdivide";
            ok = ProMeshEdit(label, [&](ProMesh::EditableMesh& mesh, std::string& error) {
                return ProMesh::Subdivide(mesh, faces, &error);  // selected faces only
            });
            break;
        case Tool::Triangulate:
            label = "Triangulate";
            ok = ProMeshEdit(label, [&](ProMesh::EditableMesh& mesh, std::string& error) {
                return ProMesh::Triangulate(mesh, &error);
            });
            break;
        case Tool::FillHoles:
            label = "Fill Holes";
            ok = ProMeshEdit(label, [&](ProMesh::EditableMesh& mesh, std::string& error) {
                return ProMesh::FillHoles(mesh, &error);
            });
            break;
        case Tool::FlipNormals:
            label = "Flip Normals";
            ok = ProMeshEdit(label, [&](ProMesh::EditableMesh& mesh, std::string& error) {
                return ProMesh::FlipNormals(mesh, faces, &error);
            });
            break;
        case Tool::Recalculate:
            label = "Recalculate Normals";
            ok = ProMeshEdit(label, [&](ProMesh::EditableMesh& mesh, std::string& error) {
                return ProMesh::RecalculateNormals(mesh, faces, &error);
            });
            break;
        case Tool::Cleanup:
            label = "Cleanup";
            ok = ProMeshEdit(label, [&](ProMesh::EditableMesh& mesh, std::string& error) {
                return ProMesh::CleanupMesh(mesh, nullptr, &error);
            });
            break;
        case Tool::BoxUV:
            label = "Box UV";
            ok = ProMeshEdit(label, [&](ProMesh::EditableMesh& mesh, std::string&) {
                ProMesh::UVOptions options;
                options.scale = m_proMeshPanel.UVScale();
                options.rotationDegrees = m_proMeshPanel.UVRotation();
                ProMesh::BoxProjectUVs(mesh, faces, options);
                return true;
            });
            break;
        case Tool::Smooth:
            label = "Smooth Shading";
            ok = ProMeshEdit(label, [&](ProMesh::EditableMesh& mesh, std::string&) {
                ProMesh::SetSmoothShading(mesh, faces, true);
                return true;
            });
            break;
        case Tool::Flat:
            label = "Flat Shading";
            ok = ProMeshEdit(label, [&](ProMesh::EditableMesh& mesh, std::string&) {
                ProMesh::SetSmoothShading(mesh, faces, false);
                return true;
            });
            break;
        case Tool::TransformUV:
            label = "Transform UV";
            ok = ProMeshEdit(label, [&](ProMesh::EditableMesh& mesh, std::string&) {
                ProMesh::UVOptions options;
                options.scale = m_proMeshPanel.UVScale();
                options.rotationDegrees = m_proMeshPanel.UVRotation();
                options.offset = {m_proMeshPanel.UVOffsetX(), m_proMeshPanel.UVOffsetY()};
                ProMesh::TransformUVs(mesh, faces, options);
                return true;
            });
            break;
        case Tool::LoopCut:
            label = "Loop Cut";
            if (edges.empty()) {
                LUMA_USER_WARN("ProMesh", "Select an edge to cut across");
                break;
            }
            ok = ProMeshEdit(label, [&](ProMesh::EditableMesh& mesh, std::string& error) {
                const ProMesh::MeshAdjacency adj = ProMesh::BuildAdjacency(mesh);
                return ProMesh::InsertEdgeLoop(mesh, adj, edges, m_proMeshPanel.LoopCuts(),
                                               m_proMeshPanel.LoopPosition(), &error);
            });
            break;
        case Tool::Bridge:
            label = "Bridge Faces";
            if (faces.size() != 2) {
                LUMA_USER_WARN("ProMesh", "Select exactly two faces to bridge");
                break;
            }
            ok = ProMeshEdit(label, [&](ProMesh::EditableMesh& mesh, std::string& error) {
                return ProMesh::BridgeFaces(mesh, faces[0], faces[1], &error);
            });
            break;
        case Tool::Mirror:
            label = "Mirror";
            ok = ProMeshEdit(label, [&](ProMesh::EditableMesh& mesh, std::string& error) {
                return ProMesh::MirrorMesh(mesh, m_proMeshPanel.MirrorAxis(), 0.0f,
                                           m_proMeshPanel.MirrorWeld(), 1.0e-4f, &error);
            });
            break;
        case Tool::Array: {
            label = "Array";
            const int ax = m_proMeshPanel.ArrayAxis();
            const f32 sp = m_proMeshPanel.ArraySpacing();
            Math::Vec3 off{ax == 0 ? sp : 0.0f, ax == 1 ? sp : 0.0f, ax == 2 ? sp : 0.0f};
            ok = ProMeshEdit(label, [&](ProMesh::EditableMesh& mesh, std::string& error) {
                return ProMesh::ArrayMesh(mesh, m_proMeshPanel.ArrayCount(), off, &error);
            });
            break;
        }
        case Tool::Solidify:
            label = "Solidify";
            ok = ProMeshEdit(label, [&](ProMesh::EditableMesh& mesh, std::string& error) {
                return ProMesh::SolidifyMesh(mesh, m_proMeshPanel.SolidifyThickness(), &error);
            });
            break;
        case Tool::Boolean: {
            label = "Boolean";
            // The tool mesh is another selected ProMesh actor, baked into this
            // actor's local space.
            Entity toolEnt = kNullEntity;
            for (Entity e : m_selection) {
                if (e != target && ActiveScene().IsValid(e) &&
                    ActiveScene().Registry().all_of<ProMeshComponent>(e)) {
                    toolEnt = e;
                    break;
                }
            }
            if (toolEnt == kNullEntity) {
                LUMA_USER_WARN("ProMesh", "Select a second ProMesh actor as the boolean tool");
                break;
            }
            const auto& toolComp = ActiveScene().Registry().get<ProMeshComponent>(toolEnt);
            const Math::Mat4 toolModel =
                ActiveScene().Registry().get<TransformComponent>(toolEnt).Matrix();
            const Math::Mat4 selfModel =
                ActiveScene().Registry().get<TransformComponent>(target).Matrix();
            const Math::Mat4 toLocal = Math::Inverse(selfModel) * toolModel;
            ProMesh::EditableMesh toolMesh = toolComp.mesh;
            for (Math::Vec3& p : toolMesh.positions) p = ProMeshTransformPoint(toLocal, p);
            const auto bop = m_proMeshPanel.BooleanOpSel() == 1 ? ProMesh::BooleanOp::Difference
                             : m_proMeshPanel.BooleanOpSel() == 2 ? ProMesh::BooleanOp::Intersect
                                                                  : ProMesh::BooleanOp::Union;
            ok = ProMeshEdit(label, [&](ProMesh::EditableMesh& mesh, std::string& error) {
                return ProMesh::BooleanMesh(mesh, toolMesh, bop, &error);
            });
            break;
        }
        case Tool::Select:
        case Tool::Move:
        case Tool::Rotate:
        case Tool::Scale:
            return;
    }
    if (ok) {
        // Topology / attribute edits invalidate the element indices.
        m_proMeshSelection.Clear();
        RefreshProMeshPanel();
    }
}

void EditorScreen::ProMeshSelectAll() {
    const Entity target = ProMeshTarget();
    if (target == kNullEntity) return;
    const auto& mesh = ActiveScene().Registry().get<ProMeshComponent>(target).mesh;
    m_proMeshSelection.Clear();
    switch (m_proMeshPanel.SelectionMode()) {
        case ProMesh::SelectionMode::Object:
            break;
        case ProMesh::SelectionMode::Vertex:
            for (u32 i = 0; i < mesh.VertexCount(); ++i) m_proMeshSelection.vertices.push_back(i);
            break;
        case ProMesh::SelectionMode::Edge: {
            const ProMesh::MeshAdjacency adjacency = ProMesh::BuildAdjacency(mesh);
            for (u32 i = 0; i < adjacency.edges.size(); ++i) m_proMeshSelection.edges.push_back(i);
            break;
        }
        case ProMesh::SelectionMode::Face:
            for (u32 i = 0; i < mesh.FaceCount(); ++i) m_proMeshSelection.faces.push_back(i);
            break;
    }
    RefreshProMeshPanel();
}

void EditorScreen::ProMeshClearSelection() {
    m_proMeshSelection.Clear();
    RefreshProMeshPanel();
}

void EditorScreen::ApplyProMeshSelectOp(Editor::Panels::ProMeshSelectOp op) {
    using Op = Editor::Panels::ProMeshSelectOp;
    const Entity target = ProMeshTarget();
    if (target == kNullEntity) {
        LUMA_USER_WARN("ProMesh", "Select a ProMesh actor first");
        return;
    }
    auto* comp = ActiveScene().Registry().try_get<ProMeshComponent>(target);
    if (!comp) return;
    const ProMesh::MeshAdjacency adj = ProMesh::BuildAdjacency(comp->mesh);
    const ProMesh::SelectionMode mode = m_proMeshPanel.SelectionMode();

    // Grow / Shrink honour the active element mode.
    if (op == Op::Grow || op == Op::Shrink) {
        if (mode == ProMesh::SelectionMode::Vertex) {
            if (op == Op::Grow) ProMesh::GrowVertices(comp->mesh, adj, m_proMeshSelection.vertices);
            else ProMesh::ShrinkVertices(comp->mesh, adj, m_proMeshSelection.vertices);
        } else if (mode == ProMesh::SelectionMode::Edge) {
            if (op == Op::Grow) ProMesh::GrowEdges(comp->mesh, adj, m_proMeshSelection.edges);
            else ProMesh::ShrinkEdges(comp->mesh, adj, m_proMeshSelection.edges);
        } else {
            if (op == Op::Grow) ProMesh::GrowFaces(comp->mesh, adj, m_proMeshSelection.faces);
            else ProMesh::ShrinkFaces(comp->mesh, adj, m_proMeshSelection.faces);
        }
        RefreshProMeshPanel();
        return;
    }

    // Linked / Inner / Loop operate on faces: resolve the current selection to a
    // face set, transform it, and switch to Face mode to show the result.
    std::vector<u32> faces;
    ProMeshSelectionFaces(comp->mesh, adj, mode, m_proMeshSelection, faces);
    if (faces.empty()) {
        LUMA_USER_WARN("ProMesh", "Select one or more faces first");
        return;
    }
    switch (op) {
        case Op::Linked: ProMesh::SelectLinkedFaces(comp->mesh, adj, faces); break;
        case Op::Inner: ProMesh::SelectInnerFaces(comp->mesh, adj, faces); break;
        case Op::LoopX: {
            std::vector<u32> out;
            ProMesh::SelectFaceLoop(comp->mesh, adj, faces, 0, out);
            faces = std::move(out);
            break;
        }
        case Op::LoopY: {
            std::vector<u32> out;
            ProMesh::SelectFaceLoop(comp->mesh, adj, faces, 1, out);
            faces = std::move(out);
            break;
        }
        case Op::LoopZ: {
            std::vector<u32> out;
            ProMesh::SelectFaceLoop(comp->mesh, adj, faces, 2, out);
            faces = std::move(out);
            break;
        }
        default: break;
    }
    m_proMeshSelection.Clear();
    m_proMeshSelection.faces = std::move(faces);
    m_proMeshPanel.SetSelectionMode(ProMesh::SelectionMode::Face);
    RefreshProMeshPanel();
}

void EditorScreen::ProMeshBoxSelect(const Math::Mat4& viewProj, const Math::Vec2& ndcMin,
                                    const Math::Vec2& ndcMax, bool additive, bool subtract) {
    const Entity target = ProMeshTarget();
    if (target == kNullEntity) return;
    auto* comp = ActiveScene().Registry().try_get<ProMeshComponent>(target);
    if (!comp) return;
    const Math::Mat4 model = ActiveScene().Registry().get<TransformComponent>(target).Matrix();
    const Math::Mat4 mvp = viewProj * model;
    const ProMesh::EditableMesh& mesh = comp->mesh;

    auto project = [&](const Math::Vec3& p, Math::Vec2& ndc) -> bool {
        const f32 x = mvp.m[0] * p.x + mvp.m[4] * p.y + mvp.m[8] * p.z + mvp.m[12];
        const f32 y = mvp.m[1] * p.x + mvp.m[5] * p.y + mvp.m[9] * p.z + mvp.m[13];
        const f32 w = mvp.m[3] * p.x + mvp.m[7] * p.y + mvp.m[11] * p.z + mvp.m[15];
        if (w <= 1.0e-5f) return false;  // at or behind the camera plane
        ndc = {x / w, y / w};
        return true;
    };
    auto inRect = [&](const Math::Vec2& n) {
        return n.x >= ndcMin.x && n.x <= ndcMax.x && n.y >= ndcMin.y && n.y <= ndcMax.y;
    };

    const ProMesh::SelectionMode mode = m_proMeshPanel.SelectionMode();
    std::vector<u32> hits;
    Math::Vec2 ndc;
    if (mode == ProMesh::SelectionMode::Vertex) {
        for (u32 i = 0; i < mesh.VertexCount(); ++i)
            if (project(mesh.positions[i], ndc) && inRect(ndc)) hits.push_back(i);
    } else if (mode == ProMesh::SelectionMode::Face) {
        for (u32 f = 0; f < mesh.FaceCount(); ++f)
            if (project(mesh.FaceCenter(f), ndc) && inRect(ndc)) hits.push_back(f);
    } else if (mode == ProMesh::SelectionMode::Edge) {
        const ProMesh::MeshAdjacency adj = ProMesh::BuildAdjacency(mesh);
        for (u32 e = 0; e < adj.edges.size(); ++e) {
            const ProMesh::EdgeKey& k = adj.edges[e].key;
            const Math::Vec3 mid{(mesh.positions[k.a].x + mesh.positions[k.b].x) * 0.5f,
                                 (mesh.positions[k.a].y + mesh.positions[k.b].y) * 0.5f,
                                 (mesh.positions[k.a].z + mesh.positions[k.b].z) * 0.5f};
            if (project(mid, ndc) && inRect(ndc)) hits.push_back(e);
        }
    } else {
        return;  // Object mode has no sub-element box select
    }

    std::vector<u32>& list = mode == ProMesh::SelectionMode::Vertex ? m_proMeshSelection.vertices
                             : mode == ProMesh::SelectionMode::Edge ? m_proMeshSelection.edges
                                                                    : m_proMeshSelection.faces;
    if (!additive && !subtract) list.clear();
    for (u32 h : hits) {
        auto it = std::find(list.begin(), list.end(), h);
        if (subtract) {
            if (it != list.end()) list.erase(it);
        } else if (it == list.end()) {
            list.push_back(h);
        }
    }
    RefreshProMeshPanel();
}

Entity EditorScreen::PickProMeshActor(const Math::Vec3& origin, const Math::Vec3& dir) const {
    auto& reg = const_cast<Scene&>(ActiveScene()).Registry();
    Entity picked = kNullEntity;
    f32 bestT = std::numeric_limits<f32>::max();
    auto view = reg.view<const ProMeshComponent, const TransformComponent>();
    for (Entity e : view) {
        if (reg.all_of<EditorHiddenComponent>(e)) continue;
        const auto& comp = view.get<const ProMeshComponent>(e);
        const Math::Mat4 model = view.get<const TransformComponent>(e).Matrix();
        ProMesh::MeshRayHit h;
        if (ProMesh::RaycastMesh(comp.mesh, model, origin, dir, h) && h.t >= 0.0f && h.t < bestT) {
            bestT = h.t;
            picked = e;
        }
    }
    return picked;
}

void EditorScreen::ProMeshPick(const Math::Vec3& origin, const Math::Vec3& dir, bool additive) {
    const auto mode = m_proMeshPanel.SelectionMode();
    const Entity target = ProMeshTarget();

    // Does the click land on the mesh currently being edited?
    ProMesh::MeshRayHit hit;
    bool hitTarget = false;
    Math::Mat4 model{};
    if (target != kNullEntity) {
        const auto& comp = ActiveScene().Registry().get<ProMeshComponent>(target);
        model = ActiveScene().Registry().get<TransformComponent>(target).Matrix();
        hitTarget = ProMesh::RaycastMesh(comp.mesh, model, origin, dir, hit);
    }

    // A click that is not sub-element editing (Object mode, no target yet, or a
    // ray that misses the current mesh) selects the ProMesh actor under the
    // cursor, so you can choose which mesh to edit straight from the viewport.
    if (mode == ProMesh::SelectionMode::Object || target == kNullEntity || !hitTarget) {
        const Entity picked = PickProMeshActor(origin, dir);
        if (picked != kNullEntity) {
            if (picked != target) m_proMeshSelection.Clear();  // fresh sub-selection
            m_proMeshTarget = picked;
            SelectOnly(picked);
        } else if (!additive) {
            // Clicking empty space deselects: drop the sub-selection and the active
            // mesh so nothing stays highlighted.
            m_proMeshSelection.Clear();
            m_proMeshTarget = kNullEntity;
            SelectOnly(kNullEntity);
        }
        RefreshProMeshPanel();
        return;
    }

    const auto& comp = ActiveScene().Registry().get<ProMeshComponent>(target);
    auto toggle = [&](std::vector<u32>& list, u32 value) {
        if (!additive) {
            list.clear();
            list.push_back(value);
            return;
        }
        auto it = std::find(list.begin(), list.end(), value);
        if (it != list.end())
            list.erase(it);
        else
            list.push_back(value);
    };
    // Object mode and misses were handled above; only sub-element picks reach here.
    if (mode == ProMesh::SelectionMode::Face) {
        toggle(m_proMeshSelection.faces, hit.face);
    } else if (mode == ProMesh::SelectionMode::Vertex) {
        const auto& face = comp.mesh.faces[hit.face];
        u32 best = ProMesh::kInvalid;
        f32 bestDist = std::numeric_limits<f32>::max();
        for (u32 v : face.vertices) {
            const Math::Vec3 world = ProMeshTransformPoint(model, comp.mesh.positions[v]);
            const Math::Vec3 d = world - hit.point;
            const f32 dist = Math::Dot(d, d);
            if (dist < bestDist) {
                bestDist = dist;
                best = v;
            }
        }
        if (best != ProMesh::kInvalid) toggle(m_proMeshSelection.vertices, best);
    } else {
        // Edge: nearest edge of the hit face to the hit point.
        const ProMesh::MeshAdjacency adjacency = ProMesh::BuildAdjacency(comp.mesh);
        const auto& face = comp.mesh.faces[hit.face];
        u32 best = ProMesh::kInvalid;
        f32 bestDist = std::numeric_limits<f32>::max();
        for (usize i = 0; i < face.vertices.size(); ++i) {
            const u32 v0 = face.vertices[i];
            const u32 v1 = face.vertices[(i + 1) % face.vertices.size()];
            const u32 edge = adjacency.FindEdge(ProMesh::EdgeKey::Make(v0, v1));
            if (edge == ProMesh::kInvalid) continue;
            const Math::Vec3 a = ProMeshTransformPoint(model, comp.mesh.positions[v0]);
            const Math::Vec3 b = ProMeshTransformPoint(model, comp.mesh.positions[v1]);
            const f32 dist = DistancePointSegment(hit.point, a, b);
            if (dist < bestDist) {
                bestDist = dist;
                best = edge;
            }
        }
        if (best != ProMesh::kInvalid) toggle(m_proMeshSelection.edges, best);
    }
    RefreshProMeshPanel();
}

void EditorScreen::ProMeshBeginGizmo() {
    const Entity target = ProMeshTarget();
    if (target == kNullEntity) return;
    auto* comp = ActiveScene().Registry().try_get<ProMeshComponent>(target);
    if (!comp) return;
    m_proMeshExtruding = false;
    m_proMeshExtrudeMoved = false;
    m_proMeshParamResize = false;
    // Procedural resize: scaling a parametric primitive in Object mode drives its
    // dimensions, not its vertices (e.g. a longer staircase gains steps).
    if (comp->parametric && !m_pmToolMode &&
        m_proMeshPanel.SelectionMode() == ProMesh::SelectionMode::Object &&
        m_gizmo.Mode() == GizmoMode::Scale) {
        m_proMeshParamResize = true;
        m_proMeshParamBefore = comp->primitiveParams;
        m_proMeshDragStart = comp->mesh;
        m_proMeshDragging = true;
        return;
    }
    // Extrude tool: the first drag creates the extruded geometry (side walls + a
    // duplicated cap at zero offset); the picked face indices keep pointing at the
    // cap, so the ongoing drag slides it through the usual vertex-drag path.
    if (m_pmToolMode && m_pmToolModeTool == Editor::Panels::ProMeshTool::Extrude) {
        const ProMesh::MeshAdjacency adjacency = ProMesh::BuildAdjacency(comp->mesh);
        std::vector<u32> faces;
        ProMeshSelectionFaces(comp->mesh, adjacency, m_proMeshPanel.SelectionMode(),
                              m_proMeshSelection, faces);
        if (!faces.empty()) {
            m_proMeshExtrudeBefore = comp->mesh;
            std::string error;
            if (ProMesh::ExtrudeFacesInPlace(comp->mesh, faces, &error)) {
                m_proMeshExtruding = true;
            } else {
                comp->mesh = m_proMeshExtrudeBefore;
                if (!error.empty()) LUMA_USER_WARN("ProMesh", "{}", error);
            }
        }
    }
    m_proMeshDragStart = comp->mesh;
    m_proMeshDragging = true;
}

void EditorScreen::ProMeshGizmoDrag(const Math::Vec3& position, const Math::Vec3& rotationEuler,
                                    const Math::Vec3& scale, int /*mode*/) {
    using namespace Math;
    const Entity target = ProMeshTarget();
    if (!m_proMeshDragging || target == kNullEntity) return;
    auto* comp = ActiveScene().Registry().try_get<ProMeshComponent>(target);
    if (!comp) return;
    // Procedural resize: map the cumulative scale factor onto the primitive's
    // dimensions and regenerate, so the shape grows (and e.g. adds steps) live.
    if (m_proMeshParamResize) {
        ProMesh::PrimitiveParams params =
            ProMesh::ScalePrimitiveParams(comp->primitiveKind, m_proMeshParamBefore, scale);
        ProMesh::ApplyPrimitiveDerivations(comp->primitiveKind, params);
        ProMesh::EditableMesh rebuilt;
        std::string error;
        if (ProMesh::BuildPrimitive(comp->primitiveKind, params, rebuilt, &error)) {
            if (!comp->mesh.materials.empty()) rebuilt.materials = comp->mesh.materials;
            comp->mesh = std::move(rebuilt);
            comp->primitiveParams = params;
            comp->mesh.Touch();
        }
        return;
    }
    // Restore the snapshot and re-apply the whole delta, so the drag is
    // idempotent and no error accumulates.
    comp->mesh = m_proMeshDragStart;
    const ProMesh::MeshAdjacency adjacency = ProMesh::BuildAdjacency(comp->mesh);
    std::vector<u32> vertices;
    ProMeshSelectionVertices(comp->mesh, adjacency, m_proMeshPanel.SelectionMode(),
                             m_proMeshSelection, vertices);
    const Math::Vec3 localPivot = ProMesh::SelectionPivot(comp->mesh, vertices);
    const Math::Mat4 model = ActiveScene().Registry().get<TransformComponent>(target).Matrix();
    const Math::Vec3 pivotWorld = ProMeshTransformPoint(model, localPivot);
    const Math::Vec3 translation = position - pivotWorld;
    if (m_proMeshExtruding &&
        (Math::Dot(translation, translation) > 1.0e-10f ||
         Math::Dot(rotationEuler, rotationEuler) > 1.0e-8f ||
         std::fabs(scale.x - 1.0f) + std::fabs(scale.y - 1.0f) + std::fabs(scale.z - 1.0f) > 1.0e-5f)) {
        m_proMeshExtrudeMoved = true;  // a real extrude happened; keep it on release
    }
    const Math::Mat4 rotation =
        RotateY(Radians(rotationEuler.y)) * RotateX(Radians(rotationEuler.x)) *
        RotateZ(Radians(rotationEuler.z));
    const Math::Mat4 delta = Translate(translation) * Translate(pivotWorld) * rotation *
                             Scale(scale) * Translate(pivotWorld * -1.0f);
    const Math::Mat4 inverseModel = Inverse(model);
    auto apply = [&](u32 i) {
        const Math::Vec3 world = ProMeshTransformPoint(model, comp->mesh.positions[i]);
        comp->mesh.positions[i] = ProMeshTransformPoint(inverseModel, ProMeshTransformPoint(delta, world));
    };
    if (vertices.empty()) {
        for (u32 i = 0; i < comp->mesh.VertexCount(); ++i) apply(i);
    } else {
        for (u32 v : vertices) {
            if (v < comp->mesh.VertexCount()) apply(v);
        }
    }
    comp->mesh.Touch();
}

void EditorScreen::ProMeshEndGizmo(bool committed) {
    const Entity target = ProMeshTarget();
    auto* comp = target != kNullEntity ? ActiveScene().Registry().try_get<ProMeshComponent>(target)
                                       : nullptr;
    if (!m_proMeshDragging) return;
    // Procedural resize: one non-committing undo step over params + mesh. A drag
    // that never changed the scale is a clean no-op.
    if (m_proMeshParamResize) {
        m_proMeshParamResize = false;
        if (!committed || !comp) {
            if (comp) {
                comp->primitiveParams = m_proMeshParamBefore;
                comp->mesh = m_proMeshDragStart;
                comp->mesh.Touch();
            }
            m_proMeshDragging = false;
            m_proMeshDragStart = {};
            RefreshProMeshPanel();
            return;
        }
        ProMesh::EditableMesh beforeMesh = std::move(m_proMeshDragStart);
        const ProMesh::PrimitiveParams beforeParams = m_proMeshParamBefore;
        const ProMesh::PrimitiveParams afterParams = comp->primitiveParams;
        ProMesh::EditableMesh afterMesh = comp->mesh;
        m_proMeshDragging = false;
        m_proMeshDragStart = {};
        auto previous = std::make_shared<ProMesh::EditableMesh>(std::move(beforeMesh));
        auto next = std::make_shared<ProMesh::EditableMesh>(std::move(afterMesh));
        const Entity e = target;
        m_history.Push(
            std::string("Resize ") + ProMesh::PrimitiveName(comp->primitiveKind),
            [this, e, previous, beforeParams] {
                if (auto* c = ActiveScene().Registry().try_get<ProMeshComponent>(e)) {
                    c->mesh = *previous;
                    c->primitiveParams = beforeParams;
                    c->mesh.Touch();
                }
            },
            [this, e, next, afterParams] {
                if (auto* c = ActiveScene().Registry().try_get<ProMeshComponent>(e)) {
                    c->mesh = *next;
                    c->primitiveParams = afterParams;
                    c->mesh.Touch();
                }
            });
        RefreshProMeshPanel();
        return;
    }
    const bool extruding = m_proMeshExtruding;
    // An extrude where the gizmo was clicked but never dragged out leaves the
    // walls coincident (zero area); treat it as a clean no-op rather than saving
    // degenerate geometry.
    const bool extrudeNoOp = extruding && !m_proMeshExtrudeMoved;
    m_proMeshExtruding = false;
    m_proMeshExtrudeMoved = false;
    if (!committed || !comp || extrudeNoOp) {
        // Revert to the pre-extrude mesh when this drag built the extrusion,
        // otherwise to the pre-drag snapshot.
        if (comp) comp->mesh = extruding ? m_proMeshExtrudeBefore : m_proMeshDragStart;
        m_proMeshDragging = false;
        m_proMeshDragStart = {};
        m_proMeshExtrudeBefore = {};
        RefreshProMeshPanel();
        return;
    }
    ProMesh::EditableMesh before =
        extruding ? std::move(m_proMeshExtrudeBefore) : std::move(m_proMeshDragStart);
    ProMesh::EditableMesh after = comp->mesh;
    m_proMeshDragging = false;
    m_proMeshDragStart = {};
    m_proMeshExtrudeBefore = {};
    // A geometry edit (extrude, or moving/rotating raw vertices) commits a
    // parametric primitive to a free-form mesh. Captured so undo can restore it.
    const bool beforeParametric = comp->parametric;
    const ProMesh::PrimitiveKind beforeKind = comp->primitiveKind;
    const ProMesh::PrimitiveParams beforeParams = comp->primitiveParams;
    if (comp->parametric) {
        LUMA_USER_INFO("ProMesh", "{} is now an editable mesh (parametric properties no longer apply).",
                       ProMesh::PrimitiveName(comp->primitiveKind));
        comp->parametric = false;
    }
    auto previous = std::make_shared<ProMesh::EditableMesh>(std::move(before));
    auto next = std::make_shared<ProMesh::EditableMesh>(std::move(after));
    const Entity e = target;
    m_history.Push(
        extruding ? "Extrude" : "Transform Geometry",
        [this, e, previous, beforeParametric, beforeKind, beforeParams] {
            if (auto* c = ActiveScene().Registry().try_get<ProMeshComponent>(e)) {
                c->mesh = *previous;
                c->parametric = beforeParametric;
                c->primitiveKind = beforeKind;
                c->primitiveParams = beforeParams;
                c->mesh.Touch();
            }
        },
        [this, e, next] {
            if (auto* c = ActiveScene().Registry().try_get<ProMeshComponent>(e)) {
                c->mesh = *next;
                c->parametric = false;
                c->mesh.Touch();
            }
        });
    RefreshProMeshPanel();
}

void EditorScreen::BuildProMeshOverlays() {
    using namespace Math;
    // Create-tool placement ghost: a wireframe box of the armed primitive's
    // bounds at the cursor's scene hit, drawn before (and independently of) any
    // editable target.
    if (m_pmPlaceArmed && m_pmPlaceHoverValid) {
        const ProMesh::MeshBounds b =
            ProMesh::PrimitiveBounds(m_pmPlaceKind, ProMesh::DefaultPrimitiveParams(m_pmPlaceKind));
        Vec3 o = m_pmPlaceHover;
        o.y -= b.min.y;  // rest the base on the surface, matching the drop
        const Vec3 mn = o + b.min;
        const Vec3 mx = o + b.max;
        const Vec3 ghost{0.98f, 0.78f, 0.22f};
        const Vec3 c[8] = {{mn.x, mn.y, mn.z}, {mx.x, mn.y, mn.z}, {mx.x, mn.y, mx.z},
                           {mn.x, mn.y, mx.z}, {mn.x, mx.y, mn.z}, {mx.x, mx.y, mn.z},
                           {mx.x, mx.y, mx.z}, {mn.x, mx.y, mx.z}};
        static const int edges[12][2] = {{0, 1}, {1, 2}, {2, 3}, {3, 0}, {4, 5}, {5, 6},
                                         {6, 7}, {7, 4}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
        for (const auto& ed : edges) {
            m_overlayLines.push_back({c[ed[0]], ghost});
            m_overlayLines.push_back({c[ed[1]], ghost});
        }
    }

    const Entity target = ProMeshTarget();
    if (target == kNullEntity) return;
    const auto* comp = ActiveScene().Registry().try_get<ProMeshComponent>(target);
    if (!comp) return;
    const auto* transform = ActiveScene().Registry().try_get<TransformComponent>(target);
    if (!transform) return;
    const Math::Mat4 model = transform->Matrix();
    const ProMesh::EditableMesh& mesh = comp->mesh;
    const ProMesh::MeshAdjacency adjacency = ProMesh::BuildAdjacency(mesh);

    const Math::Vec3 edgeColor{0.72f, 0.75f, 0.78f};
    const Math::Vec3 selectedColor{1.0f, 0.55f, 0.1f};

    auto selectedEdge = [&](u32 index) {
        return std::find(m_proMeshSelection.edges.begin(), m_proMeshSelection.edges.end(), index) !=
               m_proMeshSelection.edges.end();
    };
    auto selectedVertex = [&](u32 index) {
        return std::find(m_proMeshSelection.vertices.begin(), m_proMeshSelection.vertices.end(),
                         index) != m_proMeshSelection.vertices.end();
    };

    // Front-face culling for the wireframe and vertex handles: an edge or vertex
    // is drawn only when it touches a face that faces the camera, so the far
    // side's edges and points do not show through the solid object. (These are
    // overlay lines, always on top, so depth-testing them against the surface
    // they lie on would z-fight -- culling by facing avoids that entirely.)
    const Math::Mat4 invViewCull = Math::Inverse(m_view);
    const Math::Vec3 eye{invViewCull.m[12], invViewCull.m[13], invViewCull.m[14]};
    auto worldDir = [&](const Math::Vec3& n) {
        return Math::Vec3{model.m[0] * n.x + model.m[4] * n.y + model.m[8] * n.z,
                          model.m[1] * n.x + model.m[5] * n.y + model.m[9] * n.z,
                          model.m[2] * n.x + model.m[6] * n.y + model.m[10] * n.z};
    };
    auto frontFace = [&](u32 f) -> bool {
        if (f >= mesh.faces.size() || mesh.faces[f].vertices.empty()) return false;
        const Math::Vec3 n = worldDir(mesh.FaceNormal(f));
        const Math::Vec3 p = ProMeshTransformPoint(model, mesh.positions[mesh.faces[f].vertices[0]]);
        return Math::Dot(n, eye - p) > 0.0f;
    };
    auto edgeVisible = [&](const auto& e) -> bool {
        for (u32 f : e.faces)
            if (frontFace(f)) return true;
        return e.faces.empty();  // orphan edge: no face to judge by, so show it
    };
    auto vertexVisible = [&](u32 i) -> bool {
        if (i >= adjacency.vertexFaces.size()) return true;
        for (u32 f : adjacency.vertexFaces[i])
            if (frontFace(f)) return true;
        return false;
    };

    if (comp->showWireframe) {
        for (u32 i = 0; i < adjacency.edges.size(); ++i) {
            const auto& edge = adjacency.edges[i];
            const bool on = selectedEdge(i);
            if (!on && !edgeVisible(edge)) continue;  // hide far-side edges
            const Math::Vec3 a = ProMeshTransformPoint(model, mesh.positions[edge.key.a]);
            const Math::Vec3 b = ProMeshTransformPoint(model, mesh.positions[edge.key.b]);
            m_overlayLines.push_back({a, on ? selectedColor : edgeColor});
            m_overlayLines.push_back({b, on ? selectedColor : edgeColor});
        }
    }
    // Selected face boundary loops (the face "highlight").
    for (u32 f : m_proMeshSelection.faces) {
        if (f >= mesh.faces.size()) continue;
        const auto& face = mesh.faces[f];
        for (usize i = 0; i < face.vertices.size(); ++i) {
            const u32 v0 = face.vertices[i];
            const u32 v1 = face.vertices[(i + 1) % face.vertices.size()];
            m_overlayLines.push_back({ProMeshTransformPoint(model, mesh.positions[v0]), selectedColor});
            m_overlayLines.push_back({ProMeshTransformPoint(model, mesh.positions[v1]), selectedColor});
        }
    }
    // Vertex handles only appear in Vertex selection mode, so Face/Edge/Object
    // editing isn't cluttered by a dot on every corner.
    if (comp->showVertices && m_proMeshPanel.SelectionMode() == ProMesh::SelectionMode::Vertex) {
        // Camera-facing square handles (not 3D crosses): orange so they read as
        // editable vertices, brighter when selected. Billboarded to the view so
        // each stays a clean dot from any angle.
        // Camera basis in world space = the first two columns of the inverse
        // view (camera-to-world). The matrix is column-major flat storage, so
        // column 0 is m[0..2] and column 1 is m[4..6]; translation lives in
        // m[12..14] and is irrelevant for these direction vectors.
        const Math::Mat4 invView = Math::Inverse(m_view);
        const Math::Vec3 camRight =
            Math::Normalize(Vec3{invView.m[0], invView.m[1], invView.m[2]});
        const Math::Vec3 camUp =
            Math::Normalize(Vec3{invView.m[4], invView.m[5], invView.m[6]});
        // Small dots: a vertex marker should mark the point, not swamp the mesh.
        const f32 s = std::max(m_gizmoScale * 0.012f, 0.0015f);
        const Math::Vec3 vtxColor{0.96f, 0.60f, 0.16f};    // orange handle
        const Math::Vec3 vtxSelected{1.0f, 0.94f, 0.55f};  // bright highlight
        for (u32 i = 0; i < mesh.VertexCount(); ++i) {
            if (!selectedVertex(i) && !vertexVisible(i)) continue;  // hide far-side points
            const Math::Vec3 p = ProMeshTransformPoint(model, mesh.positions[i]);
            const Math::Vec3 c = selectedVertex(i) ? vtxSelected : vtxColor;
            const Math::Vec3 r = camRight * s;
            const Math::Vec3 u = camUp * s;
            const Math::Vec3 q[4] = {p - r - u, p + r - u, p + r + u, p - r + u};
            // Square outline plus both diagonals so the tiny marker reads as a
            // filled dot rather than a hollow box.
            for (int e = 0; e < 4; ++e) {
                m_overlayLines.push_back({q[e], c});
                m_overlayLines.push_back({q[(e + 1) % 4], c});
            }
            m_overlayLines.push_back({q[0], c});
            m_overlayLines.push_back({q[2], c});
            m_overlayLines.push_back({q[1], c});
            m_overlayLines.push_back({q[3], c});
        }
    }

    // Geometry transform gizmo at the selection pivot. The Extrude tool keeps it
    // visible on the picked faces (drag it to extrude); other interactive tools
    // hide it (pick-then-Done, no transform gizmo to confuse them).
    const auto mode = m_proMeshPanel.SelectionMode();
    const bool hasSelection = mode == ProMesh::SelectionMode::Object || !m_proMeshSelection.Empty();
    const bool extrudeToolActive =
        m_pmToolMode && m_pmToolModeTool == Editor::Panels::ProMeshTool::Extrude;
    if (hasSelection && !m_proMeshDragging && (!m_pmToolMode || extrudeToolActive)) {
        std::vector<u32> vertices;
        ProMeshSelectionVertices(mesh, adjacency, mode, m_proMeshSelection, vertices);
        const Math::Vec3 localPivot = ProMesh::SelectionPivot(mesh, vertices);
        const Math::Vec3 worldPivot = ProMeshTransformPoint(model, localPivot);
        const GizmoTransform gt{worldPivot, Vec3{0.0f, 0.0f, 0.0f}, Vec3{1.0f, 1.0f, 1.0f}};
        const auto& lines = m_gizmo.BuildLines(gt, m_gizmoScale, m_view);
        m_overlayLines.insert(m_overlayLines.end(), lines.begin(), lines.end());
    }
}

void EditorScreen::ProMeshAddMaterialSlot() {
    if (ProMeshEdit("Add Material Slot", [](ProMesh::EditableMesh& mesh, std::string&) {
            mesh.materials.push_back("");
            return true;
        })) {
        RefreshProMeshPanel();
    }
}

void EditorScreen::ProMeshRemoveMaterialSlot(int slot) {
    if (slot < 0) return;
    if (ProMeshEdit("Remove Material Slot", [slot](ProMesh::EditableMesh& mesh, std::string& error) {
            if (static_cast<usize>(slot) >= mesh.materials.size()) {
                error = "The material slot does not exist";
                return false;
            }
            if (mesh.materials.size() == 1) {
                error = "A mesh needs at least one material slot";
                return false;
            }
            mesh.materials.erase(mesh.materials.begin() + slot);
            for (auto& face : mesh.faces) {
                if (face.material == static_cast<u32>(slot))
                    face.material = 0;
                else if (face.material > static_cast<u32>(slot))
                    --face.material;
            }
            return true;
        })) {
        RefreshProMeshPanel();
    }
}

void EditorScreen::ProMeshAssignMaterialSlot(int slot) {
    if (slot < 0) return;
    const Entity target = ProMeshTarget();
    if (target == kNullEntity) return;
    auto* comp = ActiveScene().Registry().try_get<ProMeshComponent>(target);
    if (!comp) return;
    if (static_cast<usize>(slot) >= comp->mesh.materials.size()) return;
    const ProMesh::MeshAdjacency adjacency = ProMesh::BuildAdjacency(comp->mesh);
    std::vector<u32> faces;
    ProMeshSelectionFaces(comp->mesh, adjacency, m_proMeshPanel.SelectionMode(), m_proMeshSelection,
                          faces);
    if (ProMeshEdit("Assign Material", [&](ProMesh::EditableMesh& mesh, std::string&) {
            ProMesh::AssignMaterial(mesh, faces, static_cast<u32>(slot));
            return true;
        })) {
        RefreshProMeshPanel();
    }
}

void EditorScreen::ProMeshSetMaterialPath(int slot, const std::string& path) {
    if (slot < 0) return;
    if (ProMeshEdit("Set Material Slot", [slot, &path](ProMesh::EditableMesh& mesh,
                                                       std::string& error) {
            if (static_cast<usize>(slot) >= mesh.materials.size()) {
                error = "The material slot does not exist";
                return false;
            }
            mesh.materials[slot] = path;
            return true;
        })) {
        RefreshProMeshPanel();
    }
}

void EditorScreen::ProMeshConvertToStaticMesh() {
    const Entity target = ProMeshTarget();
    if (target == kNullEntity) return;
    auto* comp = ActiveScene().Registry().try_get<ProMeshComponent>(target);
    if (!comp) return;
    const MeshData render = ProMesh::BuildRenderMesh(comp->mesh);
    if (render.vertices.empty() || render.indices.empty()) {
        LUMA_USER_WARN("ProMesh", "The mesh has no geometry to convert");
        return;
    }
    std::string base = ActiveScene().Registry().get<NameComponent>(target).name;
    if (base.empty()) base = "ProMesh";
    std::string virtualPath;
    for (int suffix = 0; suffix < 1000; ++suffix) {
        const std::string name = suffix == 0 ? base : base + "_" + std::to_string(suffix);
        const std::string candidate = "/Game/Meshes/" + name;
        if (!m_assetPaths.ToFile(candidate, {"lmesh"}).has_value()) {
            virtualPath = candidate;
            break;
        }
    }
    if (virtualPath.empty()) {
        LUMA_USER_ERROR("ProMesh", "Could not find a free name under /Game/Meshes");
        return;
    }
    const auto file = m_assetPaths.MakeFilePath(virtualPath, "lmesh");
    if (!file) {
        LUMA_USER_ERROR("ProMesh", "Could not resolve '{}'", virtualPath);
        return;
    }
    std::error_code ec;
    std::filesystem::create_directories(file->parent_path(), ec);

    LumaMeshData data;
    data.name = std::filesystem::path(virtualPath).filename().string();
    data.sourceFile = base;
    data.importerVersion = "ProMesh";
    data.vertices.resize(render.vertices.size());
    for (usize i = 0; i < render.vertices.size(); ++i) {
        const MeshVertex& src = render.vertices[i];
        LumaVertex& dst = data.vertices[i];
        dst.position = src.position;
        dst.normal = src.normal;
        dst.tangent = {src.tangent.x, src.tangent.y, src.tangent.z};
        dst.bitangent = Math::Cross(src.normal, {src.tangent.x, src.tangent.y, src.tangent.z}) *
                        src.tangent.w;
        dst.texCoord = src.uv0;
        dst.color = {1.0f, 1.0f, 1.0f, 1.0f};
    }
    data.indices = render.indices;
    for (const MeshSection& section : render.sections) {
        LumaSubmesh submesh{};
        submesh.indexOffset = section.indexOffset;
        submesh.indexCount = section.indexCount;
        submesh.vertexOffset = 0;
        submesh.vertexCount = static_cast<u32>(data.vertices.size());
        submesh.materialName = section.materialName;
        data.submeshes.push_back(std::move(submesh));
    }
    data.ComputeBounds();
    if (!LumaMeshIO::WriteMesh(*file, data)) {
        LUMA_USER_ERROR("ProMesh", "Could not write '{}'", file->string());
        return;
    }
    m_assetRegistry.Scan();

    ProMeshComponent before = *comp;
    MeshRendererComponent after;
    after.mesh = virtualPath;
    after.skeletal = false;
    after.materials = before.mesh.materials;
    after.affectGI = before.affectGI;
    after.emissiveGIBoost = before.emissiveGIBoost;
    const Entity e = target;
    auto previous = std::make_shared<ProMeshComponent>(std::move(before));
    auto next = std::make_shared<MeshRendererComponent>(after);
    m_history.Push(
        "Convert ProMesh to Static Mesh",
        [this, e, previous] {
            if (auto* c = ActiveScene().Registry().try_get<MeshRendererComponent>(e))
                ActiveScene().Registry().remove<MeshRendererComponent>(e);
            ActiveScene().Registry().emplace_or_replace<ProMeshComponent>(e, *previous);
        },
        [this, e, next] {
            if (auto* c = ActiveScene().Registry().try_get<ProMeshComponent>(e))
                ActiveScene().Registry().remove<ProMeshComponent>(e);
            ActiveScene().Registry().emplace_or_replace<MeshRendererComponent>(e, *next);
        });
    ActiveScene().Registry().remove<ProMeshComponent>(e);
    ActiveScene().Registry().emplace_or_replace<MeshRendererComponent>(e, after);
    m_proMeshTarget = kNullEntity;
    m_proMeshSelection.Clear();
    RefreshProMeshPanel();
    LUMA_USER_INFO("ProMesh", "Converted '{}' to '{}'", base, virtualPath);
}

SceneView EditorScreen::BuildSceneView() {
    using namespace Math;
    Vec3 eye{m_camTarget.x + m_camDistance * std::cos(m_camPitch) *
                              std::sin(m_camYaw),
             m_camTarget.y + m_camDistance * std::sin(m_camPitch),
             m_camTarget.z + m_camDistance * std::cos(m_camPitch) *
                              std::cos(m_camYaw)};
    m_view = LookAt(eye, m_camTarget, Vec3(0.0f, 1.0f, 0.0f));
    // Constant on-screen gizmo size: scale with the eye-to-actor distance
    // (the fly camera moves the eye independently of the orbit distance) and
    // the field of view.
    {
        f32 dist = m_camDistance;
        if (ActiveScene().IsValid(m_selected) &&
            ActiveScene().Registry().all_of<TransformComponent>(m_selected)) {
            Vec3 selectedPosition =
                ActiveScene().Registry().get<TransformComponent>(m_selected).position;
            if (ActiveScene().Registry().all_of<SkeletonJointComponent>(m_selected)) {
                const Mat4 world = SkeletonJointWorldMatrix(ActiveScene(), m_selected);
                selectedPosition = {world.m[12], world.m[13], world.m[14]};
            }
            const Vec3 d = selectedPosition - eye;
            dist = std::sqrt(Dot(d, d));
        }
        // ProMesh: the gizmo sits on the selected element, not the actor origin,
        // so size it by the eye-to-pivot distance. Zooming onto a face then keeps
        // the gizmo a comfortable on-screen size instead of overflowing the view.
        if (InProMeshEditor()) {
            const Entity pmTarget = ProMeshTarget();
            if (pmTarget != kNullEntity &&
                ActiveScene().Registry().all_of<TransformComponent, ProMeshComponent>(pmTarget)) {
                const auto& pm = ActiveScene().Registry().get<ProMeshComponent>(pmTarget);
                const auto& tf = ActiveScene().Registry().get<TransformComponent>(pmTarget);
                const ProMesh::MeshAdjacency adjacency = ProMesh::BuildAdjacency(pm.mesh);
                std::vector<u32> verts;
                ProMeshSelectionVertices(pm.mesh, adjacency, m_proMeshPanel.SelectionMode(),
                                         m_proMeshSelection, verts);
                const Vec3 localPivot = ProMesh::SelectionPivot(pm.mesh, verts);
                const Vec3 pivotWorld = ProMeshTransformPoint(tf.Matrix(), localPivot);
                const Vec3 d = pivotWorld - eye;
                dist = std::sqrt(Dot(d, d));
            }
        }
        const f32 fovScale = std::tan(m_viewportPanel.Settings().fovYRadians * 0.5f) /
                             std::tan(0.45f);
        m_gizmoScale = std::max(dist, 0.05f) * 0.16f * fovScale;
    }

    // Materials, textures and mesh assets the scene uses are made resident
    // through the renderer's SceneRenderer; the selection draws normally
    // (the selection outline marks it).
    if (SceneRenderer* sceneRenderer = m_renderer ? m_renderer->GetSceneRenderer() : nullptr) {
        // Keep the landscape height cache resident before materials sync, so an
        // asset material's Landscape Height Sample node resolves to it.
        auto lv = ActiveScene().Registry().view<const LandscapeComponent>();
        if (lv.begin() != lv.end()) {
            const Entity le = *lv.begin();
            SyncLandscapeHeightCache(lv.get<const LandscapeComponent>(le), le, *sceneRenderer);
        } else {
            m_landscapeHeightCacheResident = false;
        }
        m_bridge.SetLandscapeCacheParams(m_landscapeHeightCacheParams, m_landscapeHeightCacheResident,
                                         m_landscapeTerrainSpecValid ? &m_landscapeTerrainSpec : nullptr);
        m_bridge.Sync(ActiveScene(), *sceneRenderer, *m_materials, &m_assetRegistry);
    }
    m_bridge.BuildInstances(ActiveScene(), m_selection, m_instances);
    // CRXSH deformables (cloth, soft bodies): rewrite each one's dynamic mesh
    // from the running simulation and append its draw instance. Play only.
    if (m_runner.PlayScene()) {
        if (SceneRenderer* sr = m_renderer ? m_renderer->GetSceneRenderer() : nullptr) {
            m_crxshDeformables.Sync(ActiveScene(), *sr, m_instances);
        }
    }
    if (SceneRenderer* sr = m_renderer ? m_renderer->GetSceneRenderer() : nullptr) {
        m_waterTime += 1.0 / 60.0;
        // Edit mode: advance the live shallow-water ripple simulation on the
        // authoring scene so the surface is genuinely dynamic and reacts to
        // moving objects in the viewport (Play drives it via FixedUpdate).
        if (!m_runner.PlayScene()) {
            m_waterscapePreviewSystem.StepAuthoring(ActiveScene(), 1.0 / 60.0);
        }
        const f64 t = m_runner.PlayScene()
                          ? (Waterscape::ActiveWaterscapeSystem(ActiveScene())
                                 ? Waterscape::ActiveWaterscapeSystem(ActiveScene())->ElapsedTime(ActiveScene())
                                 : m_waterTime)
                          : m_waterTime;
        MaterialHandle defaultWaterMat = kDefaultMaterialHandle;
        {
            auto waterView = ActiveScene().Registry().view<const Waterscape::WaterBodyComponent>();
            if (waterView.begin() != waterView.end() && m_materials) {
                const auto& wb = waterView.get<const Waterscape::WaterBodyComponent>(*waterView.begin());
                MaterialParameterBlock wp;
                wp.values = {
                    {wb.absorption.x, wb.absorption.y, wb.absorption.z, wb.waterDepth},
                    {wb.scattering.x, wb.scattering.y, wb.scattering.z, wb.refractionIndex},
                    {wb.reflectionIntensity, wb.reflectionRoughness, wb.surfaceTurbulence, wb.flowSpeed},
                    {wb.flowDirection.x, wb.flowDirection.y, wb.shorelineFoamDistance, wb.shorelineBlendDistance},
                    {wb.underwaterFogColor.x, wb.underwaterFogColor.y, wb.underwaterFogColor.z, wb.underwaterFogDensity},
                };
                defaultWaterMat = m_bridge.EnsureWaterscapeLitMaterial(*sr, *m_materials, wp);
            }
        }
        m_waterRender.Sync(ActiveScene(), *sr, m_instances, t, m_selected,
                           [this, defaultWaterMat](std::string_view mat) {
                               return mat.empty() ? defaultWaterMat : m_bridge.HandleFor(std::string(mat));
                           });
    }
    // Landscape (World Partition streaming): components of the proxies within
    // streaming distance of the camera are resident, at distance LODs; the
    // rest are unloaded. Sculpt strokes rebuild only the touched components.
    {
        SceneRenderer* renderer = m_renderer ? m_renderer->GetSceneRenderer() : nullptr;
        m_landscapeSystem.Update(ActiveScene(), renderer, eye);
        // River / lake splines attached to the landscape (after Update: the
        // terrain is in sync with the component).
        UpdateWaterBodyLandscapes();
        auto landscapes = ActiveScene().Registry().view<const LandscapeComponent>();
        if (landscapes.begin() != landscapes.end()) {
            const auto& ls = landscapes.get<const LandscapeComponent>(*landscapes.begin());
            m_landscapeSystem.AppendInstances(ActiveScene(), m_selected, m_bridge.HandleFor(ls.material),
                                              m_instances);
            // The far plane must reach the streamed-in landscape.
            const f32 reach = std::max(ls.streamingDistance, std::max(ls.ExtentX(), ls.ExtentY()) * 0.75f);
            m_farZ = std::max(m_farZ, std::min(reach * 1.5f, 200000.0f));
        }
        Editor::Panels::LandscapePanelStats stats;
        const Editor::LandscapeStats& s = m_landscapeSystem.Stats();
        stats.exists = landscapes.begin() != landscapes.end();
        stats.proxiesTotal = s.proxiesTotal;
        stats.proxiesResident = s.proxiesResident;
        stats.componentsTotal = s.componentsTotal;
        stats.componentsResident = s.componentsResident;
        stats.verticesX = s.verticesX;
        stats.verticesY = s.verticesY;
        stats.rampPoints = m_landscapeSystem.HasRampEnd() ? 2 : m_landscapeSystem.HasRampStart() ? 1 : 0;
        for (const auto& [px, py] : m_landscapeSystem.SelectedProxies()) {
            stats.selectedCells.push_back({px, py, m_landscapeSystem.ProxyResident(px, py)});
        }
        m_landscapePanel.SetStats(stats);
    }
    // Drive root motion: during Play, advance each driven actor by the hips'
    // per-frame travel that BuildInstances just measured (the hips are pinned
    // in place on the actor, so the character walks forward instead of sliding).
    if (m_runner.PlayScene()) m_bridge.ApplyRootMotion(ActiveScene());
    m_sceneInstanceCount = static_cast<u32>(m_instances.size());
    AppendCameraModels();

    // The first directional light is the scene's sun: it drives the sky
    // atmosphere, the sun disk, cascaded shadows and the directional term in
    // every renderer. It is not added to the punctual list (it is rendered as
    // the sun instead). Point/spot lights (and any extra directional lights)
    // go into the punctual list.
    m_lights.clear();
    bool hasSun = false;
    SceneLight sun;
    auto lightView =
        ActiveScene().Registry().view<TransformComponent, LightComponent>();
    for (Entity e : lightView) {
        if (ActiveScene().Registry().all_of<EditorHiddenComponent>(e)) continue;
        const auto& tf = lightView.get<TransformComponent>(e);
        const auto& lc = lightView.get<LightComponent>(e);
        Mat4 mtx = tf.Matrix();
        Vec3 fwd = Normalize(Vec3(-mtx.m[8], -mtx.m[9], -mtx.m[10]));
        SceneLight sl;
        sl.type = static_cast<u32>(lc.type);
        sl.position = tf.position;
        // Emission/focus axis = entity forward (the Inspector Direction field);
        // used for the spot cone and the one-sided hemisphere. A tube's length
        // runs along local X (perpendicular), carried separately as tubeAxis.
        sl.direction = fwd;
        sl.tubeAxis = Normalize(Vec3(mtx.m[0], mtx.m[1], mtx.m[2]));
        sl.oneSided = lc.oneSided;
        // The Inspector edits attenuationRadius/attenuationPower (the physical
        // falloff controls); those drive the light's reach and falloff curve.
        // A tube is a box light: its reach is the box (Length/Width/Height), so
        // range here is just the box's bounding-sphere radius for cluster culling.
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
        // Area / shape (LTC); 0 size => punctual behaviour. The tube is a box
        // emitter: it shades as a soft line along its length (X), with the soft
        // radius taken from the smaller of the Width (Y)/Height (Z) box sides.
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
            // First directional light = sun (drives sky + lighting + shadows).
            hasSun = true;
            sun = sl;
            continue;
        }
        m_lights.push_back(sl);
    }

    SceneView scene;
    auto fogView = ActiveScene().Registry().view<const VolumetricFogComponent, const TransformComponent>();
    for (Entity e : fogView) {
        const auto& fog = fogView.get<const VolumetricFogComponent>(e);
        if (!fog.enabled) continue;
        const float height = fogView.get<const TransformComponent>(e).position.y;
        scene.fog = {fog.scatteringColor, fog.density, height, fog.heightFalloff,
                     fog.anisotropy, fog.maxDistance, fog.steps};
        break;
    }
    auto envView = ActiveScene().Registry().view<const EnvironmentComponent>();
    for (Entity e : envView) {
        const auto& env = envView.get<const EnvironmentComponent>(e);
        // --- Sky (physical atmosphere) ---
        scene.sky.enabled = env.skyEnabled;
        if (hasSun) {
            scene.sky.sunDirection = sun.direction;
            scene.sky.sunColor = sun.color;
            scene.sky.sunIntensity = sun.intensity;
            scene.sky.sunDiskSizeDeg = sun.sunDiskSizeDeg;
            scene.sky.sunDiskIntensity = sun.sunDiskIntensity;
        }
        scene.sky.rayleighScattering = env.rayleighScattering;
        scene.sky.rayleighScaleHeight = env.rayleighScaleHeight;
        scene.sky.mieScattering = env.mieScattering;
        scene.sky.mieAbsorption = env.mieAbsorption;
        scene.sky.mieScaleHeight = env.mieScaleHeight;
        scene.sky.mieAnisotropy = env.mieAnisotropy;
        scene.sky.ozoneScale = env.ozoneScale;
        scene.sky.skyIntensity = env.skyIntensity;
        scene.sky.saturation = env.saturation;
        scene.sky.exposure = env.exposure;
        scene.sky.skyTint = env.skyTint;
        scene.sky.groundColor = env.groundColor;
        // --- Lighting (sun + IBL ambient) ---
        if (hasSun) {
            scene.lighting.sunDirection = sun.direction;
            scene.lighting.sunColor = sun.color;
            scene.lighting.sunIntensity = sun.intensity;
            scene.lighting.sunShadows = sun.castShadows;
            scene.lighting.shadowDistance = sun.shadowDistance;
            scene.lighting.shadowSoftness = sun.shadowSoftness;
            scene.lighting.shadowBias = sun.shadowBias;
            scene.lighting.normalBias = sun.normalBias;
            scene.lighting.cascadeSplitLambda = sun.cascadeSplitLambda;
            scene.lighting.cascadeCount = sun.cascadeCount;
        }
        scene.lighting.groundColor = env.groundColor;
        scene.lighting.iblIntensity = env.iblIntensity;
        // Analytic skylight colours (Unreal-style hemisphere): a deep zenith,
        // a brighter horizon, and the environment ground bounce.
        scene.lighting.skyZenith = Math::Vec3(
            0.14f * env.skyTint.x, 0.30f * env.skyTint.y, 0.64f * env.skyTint.z);
        scene.lighting.skyHorizon = Math::Vec3(
            0.58f * env.skyTint.x, 0.66f * env.skyTint.y, 0.80f * env.skyTint.z);
        break;
    }

    // Post-processing: the highest-priority enabled PostProcessComponent wins.
    // Volume extents/blend radius are not implemented yet, so the winner is
    // applied globally (like Unreal's "Infinite Extent (Unbound)" volumes).
    {
        const PostProcessComponent* active = nullptr;
        auto ppView = ActiveScene().Registry().view<const PostProcessComponent>();
        for (Entity e : ppView) {
            const auto& pp = ppView.get<const PostProcessComponent>(e);
            if (pp.enabled && (!active || pp.priority > active->priority)) active = &pp;
        }
        if (active) {
            const f32 w = std::clamp(active->blendWeight, 0.0f, 1.0f);
            const PostProcessParams defaults{};
            PostProcessParams& out = scene.postProcess;
            out.bloomEnabled = active->bloomEnabled;
            out.bloomIntensity = active->bloomIntensity * w;
            out.bloomThreshold = active->bloomThreshold;
            out.bloomSoftThreshold = active->bloomSoftThreshold;
            out.bloomTint = active->bloomTint;
            out.toneMapper =
                static_cast<PostProcessParams::ToneMapper>(active->toneMapper);
            // blendWeight fades exposure toward the renderer default.
            out.exposure = defaults.exposure +
                           (active->exposure - defaults.exposure) * w;
            out.autoExposure = active->autoExposure;
            out.autoExposureSpeed = active->autoExposureSpeed;
            out.autoExposureMinLuminance = active->autoExposureMin;
            out.autoExposureMaxLuminance = active->autoExposureMax;
            // Color grading (neutral unless enabled; applied before tone mapping).
            out.gradingEnabled = active->colorGradingEnabled;
            out.gradingSaturation = active->colorGradingSaturation;
            out.gradingContrast = active->colorGradingContrast;
            out.gradingGamma = active->colorGradingGamma;
            out.gradingTint = active->colorGradingTint;
            out.gradingTemperature = active->colorGradingTemperature;
            out.gradingTintStrength = active->colorGradingTintStrength;
            // SSAO (modulates ambient in the lighting pass; off = no change).
            out.ssaoEnabled = active->ssaoEnabled;
            out.ssaoRadius = active->ssaoRadius;
            out.ssaoIntensity = active->ssaoIntensity;
            out.ssaoPower = active->ssaoPower;
            out.ssaoBias = active->ssaoBias;
            out.ssaoSamples = active->ssaoSamples;
        }
    }

    // Native Waterscape Underwater post-processing: automatically activates
    // when the active camera enters a Waterscape water body (respecting
    // exclusion volumes and waterline hysteresis).
    if (SceneRenderer* sr = m_renderer ? m_renderer->GetSceneRenderer() : nullptr;
        sr != nullptr && m_materials != nullptr) {
        const Mat4 invView = Math::Inverse(m_view);
        const Vec3 camWorldPos{invView.m[12], invView.m[13], invView.m[14]};
        const f64 uwTime = m_runner.PlayScene()
                               ? (Waterscape::ActiveWaterscapeSystem(ActiveScene())
                                      ? Waterscape::ActiveWaterscapeSystem(ActiveScene())->ElapsedTime(ActiveScene())
                                      : m_waterTime)
                               : m_waterTime;
        Waterscape::UnderwaterCameraState uwState;
        const bool uwActive = Waterscape::WaterscapeSystem::EvaluateCameraUnderwater(
            ActiveScene(), camWorldPos, uwTime, m_cameraUnderwater, uwState);
        m_cameraUnderwater = uwState.submerged;

        if (uwActive && uwState.weight > 0.0f) {
            const auto& s = uwState.settings;
            u32 uwFlags = 0;
            if (s.enableDepthFog) uwFlags |= 1u;
            if (s.enableRippleWarping) uwFlags |= 2u;
            if (s.enableLensDistortion) uwFlags |= 4u;
            if (s.enableEdgeBlur && s.blurQuality != Waterscape::UnderwaterBlurQuality::Disabled) uwFlags |= 8u;
            if (s.enableCaustics) uwFlags |= 16u;
            if (s.enableWaterline) uwFlags |= 32u;
            f32 uwFlagsFloat = 0.0f;
            std::memcpy(&uwFlagsFloat, &uwFlags, sizeof(f32));

            MaterialParameterBlock uwParams;
            uwParams.values = {
                {s.fogColor.x, s.fogColor.y, s.fogColor.z, s.fogStartDistance},
                {s.fogEndDistance, s.fogFalloff, s.opticalDensity, s.scatteringIntensity},
                {s.absorption.x, s.absorption.y, s.absorption.z, uwState.weight},
                {s.scattering.x, s.scattering.y, s.scattering.z, uwState.surfaceY},
                {s.rippleStrength, s.rippleFrequency, s.rippleSpeed, s.secondaryRippleStrength},
                {s.secondaryRippleFrequency, s.lensScale, s.lensStrength, s.edgeFalloff},
                {s.blurStrength, s.blurRadius, static_cast<f32>(static_cast<u8>(s.blurQuality)), s.blurDepthThreshold},
                {s.causticsIntensity, s.causticsScale, s.causticsSpeed, s.waterlineThickness},
                {uwFlagsFloat, uwState.body.waveAmplitude, uwState.body.waveFrequency, uwState.body.waveSpeed},
            };

            const MaterialHandle uwHandle =
                m_bridge.EnsureWaterscapeUnderwaterMaterial(*sr, *m_materials, uwParams);
            if (uwHandle != kInvalidHandle) {
                scene.postProcess.materials.push_back({uwHandle, uwState.weight});
            }
        }
    }

    // Viewport toolbar settings (view mode, show flags, FOV).
    const auto& vp = m_viewportPanel.Settings();
    m_fovY = vp.fovYRadians;
    scene.viewMode = vp.viewMode;

    // Lumenite Global Illumination: step in authoring mode (Play steps via
    // SceneRunner), export probe grid & settings to SceneView::lumenite.
    Lumenite::LumeniteSystem::SetViewPosition(ActiveScene(), eye);
    if (!m_runner.PlayScene()) {
        m_lumeniteSystem.StepScene(ActiveScene(), 1.0 / 60.0);
    }
    Lumenite::LumeniteSystem::BuildRenderData(ActiveScene(), m_lumeniteRenderData);
    scene.lumenite.enabled = m_lumeniteRenderData.enabled;
    scene.lumenite.quality = static_cast<u32>(m_lumeniteRenderData.quality);
    // Keep the cross-module SceneView ABI stable: use a spare high bit in the
    // existing debug field for the reflection toggle. The renderer strips it
    // before selecting a debug visualization.
    constexpr u32 kReflectionsDisabledBit = 0x80000000u;
    constexpr u32 kHardwareBackendBit = 0x40000000u;
    scene.lumenite.debugMode = static_cast<u32>(m_lumeniteRenderData.debugMode);
    if (m_lumeniteRenderData.backend == Lumenite::LumeniteBackend::HardwareRayTracing) {
        scene.lumenite.debugMode |= kHardwareBackendBit;
    }
    if (!Lumenite::LumeniteSystem::IsReflectionsEnabled(ActiveScene())) {
        scene.lumenite.debugMode |= kReflectionsDisabledBit;
    }
    scene.lumenite.indirectIntensity = m_lumeniteRenderData.indirectIntensity;
    scene.lumenite.indirectDistance = m_lumeniteRenderData.indirectDistance;
    scene.lumenite.maxTraceDistance = m_lumeniteRenderData.maxTraceDistance;
    scene.lumenite.emissiveContribution = m_lumeniteRenderData.emissiveContribution;
    scene.lumenite.resolutionScale = m_lumeniteRenderData.resolutionScale;
    scene.lumenite.temporalAccumulation = m_lumeniteRenderData.temporalAccumulation;
    scene.lumenite.historyRejection = m_lumeniteRenderData.historyRejection;
    scene.lumenite.spatialFiltering = m_lumeniteRenderData.spatialFiltering;
    scene.lumenite.probeOrigin = m_lumeniteRenderData.probeOrigin;
    scene.lumenite.probeSpacing = m_lumeniteRenderData.probeSpacing;
    if (scene.viewMode == ViewMode::Lit) {
        switch (m_lumeniteRenderData.debugMode) {
            case Lumenite::LumeniteDebugMode::IndirectLightingOnly: scene.viewMode = ViewMode::IndirectLightingOnly; break;
            case Lumenite::LumeniteDebugMode::ProbeCoverage: scene.viewMode = ViewMode::ProbeCoverage; break;
            case Lumenite::LumeniteDebugMode::RadianceRepresentation: scene.viewMode = ViewMode::RadianceRepresentation; break;
            case Lumenite::LumeniteDebugMode::GIUpdateRegions: scene.viewMode = ViewMode::GIUpdateRegions; break;
            case Lumenite::LumeniteDebugMode::TemporalHistory: scene.viewMode = ViewMode::TemporalHistory; break;
            case Lumenite::LumeniteDebugMode::PerformanceMetrics: scene.viewMode = ViewMode::PerformanceMetrics; break;
            default: break;
        }
    }
    scene.lumenite.probeDimX = m_lumeniteRenderData.probeDimX;
    scene.lumenite.probeDimY = m_lumeniteRenderData.probeDimY;
    scene.lumenite.probeDimZ = m_lumeniteRenderData.probeDimZ;
    scene.lumenite.probeIrradiance = m_lumeniteRenderData.probeIrradiance.data();
    scene.lumenite.probeCount = static_cast<u32>(m_lumeniteRenderData.probeIrradiance.size());

    // LumeX Particles: step preview in authoring mode (Play steps via SceneRunner),
    // then collect all active sprite particles into SceneView.
    m_lumexScratchSprites.clear();
    m_fluidScratchParticles.clear();
    m_fluidDomainSnapshots.clear();
    m_fluidDomainViews.clear();
    m_lumexRenderSprites.clear();
    m_lumexSpriteMaterials.Clear();
    m_lumexMeshParticles.clear();
    m_lumexSegmentParticles.clear();
    m_lumexVolumetricParticles.clear();
    auto* fluidRenderer = m_renderer ? static_cast<Rendering::VulkanDeferredRenderer*>(
        m_renderer->GetVulkanDeferredRenderer()) : nullptr;
    const bool gpuFluid = fluidRenderer && fluidRenderer->FluidComputeAvailable();
    if (!m_runner.PlayScene()) {
        m_lumeXPreviewSystem.StepAuthoring(ActiveScene(), 1.0 / 60.0);
        m_lumeXPreviewSystem.CollectRenderSprites(ActiveScene(), m_lumexScratchSprites);
    } else {
        LumeX::LumeXSceneSystem::CollectActiveSceneSprites(ActiveScene(), m_lumexScratchSprites);
    }
    if (!m_runner.PlayScene()) {
        m_fluidPreviewSystem.SetComputeEnabled(ActiveScene(), gpuFluid);
        m_fluidPreviewSystem.StepAuthoring(ActiveScene(), 1.0 / 60.0);
        if (!gpuFluid)
            m_fluidPreviewSystem.CollectRenderParticles(ActiveScene(), m_fluidScratchParticles);
        m_fluidPreviewSystem.CollectDomainSnapshots(ActiveScene(), m_fluidDomainSnapshots);
    } else if (auto* fluid = Fluid::ActiveFluidSystem(ActiveScene())) {
        fluid->SetComputeEnabled(ActiveScene(), gpuFluid);
        if (!gpuFluid)
            fluid->CollectRenderParticles(ActiveScene(), m_fluidScratchParticles);
        fluid->CollectDomainSnapshots(ActiveScene(), m_fluidDomainSnapshots);
    }
    if (m_fluidColliderScratch.size() < m_fluidDomainSnapshots.size())
        m_fluidColliderScratch.resize(m_fluidDomainSnapshots.size());
    for (usize d = 0; d < m_fluidDomainSnapshots.size(); ++d) {
        const auto& domain = m_fluidDomainSnapshots[d];
        auto& colliders = m_fluidColliderScratch[d];
        colliders.clear();
        CollectFluidColliders(ActiveScene(), domain.boundsMin, domain.boundsMax, colliders);
        AppendFluidFlowRegions(ActiveScene(), domain.boundsMin, domain.boundsMax, colliders);
        FluidDomainView view{domain.initialPositions, domain.count, domain.capacity,
            domain.identity, domain.boundsMin, domain.boundsMax, domain.color, domain.radius,
            domain.spacing, domain.smoothingRadius, domain.mass, domain.restDensity,
            domain.iterations, domain.fixedStep,
            m_materials ? ReadFluidWaterOptics(*m_materials, domain.surfaceMaterial) : FluidWaterOptics{}};
        view.colliders = colliders.data();
        view.colliderCount = static_cast<u32>(colliders.size());
        m_fluidDomainViews.push_back(view);
    }
    // Fluid ocean: GPU spectral wave surface (first enabled FluidOcean).
    // The ocean clock and wave spectrum are owned by the fluid system (shared
    // with buoyancy); the renderer only draws them.
    m_oceanView = OceanView{};
    {
        const Fluid::FluidSceneSystem* fluidSystem =
            m_runner.PlayScene() ? Fluid::ActiveFluidSystem(ActiveScene()) : &m_fluidPreviewSystem;
        const Fluid::FluidOceanService* service = fluidSystem ? fluidSystem->Ocean(ActiveScene()) : nullptr;
        auto oceans = ActiveScene().Registry().view<const Fluid::FluidOceanComponent, const TransformComponent>();
        for (Entity e : oceans) {
            const auto& oc = oceans.get<const Fluid::FluidOceanComponent>(e);
            if (!oc.enabled || !service || service->Spectrum().empty()) continue;
            m_oceanView.enabled = true;
            m_oceanView.waterLevel = service->WaterLevel();
            m_oceanView.time = service->Time();
            m_oceanView.initialSpectrum = service->Spectrum().data();
            m_oceanView.spectrumKey = service->SpectrumKey();
            m_oceanView.spectrumResolution = Fluid::kOceanResolution;
            for (u32 c = 0; c < Fluid::kOceanCascades && c < 4; ++c)
                m_oceanView.cascadeLengths[c] = Fluid::kOceanCascadeLengths[c];
            m_oceanView.depth = std::max(oc.waterDepth, 0.0f);
            m_oceanView.choppiness = std::clamp(oc.choppiness, 0.0f, 2.5f);
            m_oceanView.foamAmount = std::max(oc.whitecaps, 0.0f);
            m_oceanView.reflectionIntensity = oc.reflectionIntensity;
            if (m_materials) {
                WaterMaterialExtras extras;
                m_oceanView.optics = ReadFluidWaterOptics(*m_materials, oc.surfaceMaterial, &extras);
                m_oceanView.contactFoamWidth = extras.contactFoamWidth;
                m_oceanView.contactFoamStrength = extras.contactFoamStrength;
            }
            // Water interaction: impacts (entry rings), then objects cutting
            // the surface (ripples, waterline foam, wakes).
            for (const Fluid::OceanImpact& hit : service->Impacts()) {
                if (m_oceanView.interactorCount >= OceanView::kMaxInteractors) break;
                auto& it = m_oceanView.interactors[m_oceanView.interactorCount++];
                it.positionRadius = {hit.position.x, hit.position.y, hit.position.z, hit.radius};
                it.velocityImmersion = {hit.strength, 0.0f, 0.0f, 0.0f};
                it.params = {0.0f, 0.0f, 0.0f, hit.age};
            }
            for (const Fluid::OceanWakeSource& w : service->WakeSources()) {
                if (m_oceanView.interactorCount >= OceanView::kMaxInteractors) break;
                auto& it = m_oceanView.interactors[m_oceanView.interactorCount++];
                it.positionRadius = {w.position.x, w.position.y, w.position.z, w.radius};
                it.velocityImmersion = {w.velocity.x, w.velocity.y, w.velocity.z, w.immersion};
                it.params = {w.ripple, w.wake, w.foam, -1.0f};
            }
            m_oceanView.foamThreshold = std::clamp(oc.foamThreshold, -1.0f, 1.0f);
            m_oceanView.foamLifetime = std::clamp(oc.foamLifetime, 0.1f, 20.0f);
            m_oceanView.foamColor = oc.foamColor;
            m_oceanView.foamDetailScale = std::clamp(oc.foamDetailScale, 0.1f, 10.0f);
            m_oceanView.sunGlitter = std::max(oc.sunGlitter, 0.0f);
            m_oceanView.subsurface = std::max(oc.subsurfaceScattering, 0.0f);
            m_oceanView.normalStrength = std::clamp(oc.normalStrength, 0.0f, 3.0f);
            m_oceanView.horizonFogDistance = std::max(oc.horizonFogDistance, 100.0f);
            break;
        }
    }
    // Waterscape shallow-water regions: the fluid system prepares grid, bed,
    // sources and clock; the renderer simulates them on the GPU and its
    // read-back (a few frames old) feeds buoyancy / gameplay queries.
    m_shallowWaterViews.clear();
    {
        Fluid::FluidSceneSystem* fluidSystem =
            m_runner.PlayScene() ? Fluid::ActiveFluidSystem(ActiveScene()) : &m_fluidPreviewSystem;
        Fluid::FluidOceanService* service = fluidSystem ? fluidSystem->Water(ActiveScene()) : nullptr;
        SceneRenderer* waterRenderer = m_renderer ? m_renderer->GetSceneRenderer() : nullptr;
        if (service && !service->Shallow().Empty()) {
            for (const Fluid::ShallowWaterRegion& region : service->Shallow().Regions()) {
                u64 readKey = 0;
                if (waterRenderer && waterRenderer->ReadShallowWater(region.identity, m_shallowWaterReadback, readKey))
                    service->Shallow().SetReadback(region.identity, readKey, m_shallowWaterReadback.data(),
                                                   m_shallowWaterReadback.size());
            }
            for (const Fluid::ShallowWaterRegion& region : service->Shallow().Regions()) {
                if (m_shallowWaterViews.size() >= 4) break;
                if (region.grid.nx < 2 || region.grid.nz < 2 || region.bed.size() != region.grid.Cells() ||
                    region.initialState.size() != region.grid.Cells())
                    continue;
                ShallowWaterView view;
                view.identity = region.identity;
                view.resetKey = region.resetKey;
                view.bedKey = region.bedKey;
                view.nx = region.grid.nx;
                view.nz = region.grid.nz;
                view.cellSize = region.grid.cellSize;
                view.origin = region.grid.origin;
                view.initialState = region.initialState.data();
                view.bed = region.bed.data();
                view.guide = region.guide.size() == region.bed.size() ? region.guide.data() : nullptr;
                view.matchSplineRate = region.matchSplineRate;
                view.removeOutsideRate = region.removeOutsideRate;
                view.time = region.time;
                view.maxWaveSpeed = region.maxWaveSpeed;
                view.manning = region.params.manning;
                view.openEdges = region.params.openEdges;
                view.foamAmount = region.foamAmount;
                view.foamColor = region.foamColor;
                if (m_materials) {
                    WaterMaterialExtras extras;
                    view.optics = ReadFluidWaterOptics(*m_materials, region.surfaceMaterial, &extras);
                    view.contactFoamWidth = extras.contactFoamWidth;
                    view.contactFoamStrength = extras.contactFoamStrength;
                }
                for (const Fluid::ShallowWaterSource& s : region.sources) {
                    if (view.sourceCount >= ShallowWaterView::kMaxSources) break;
                    // The GPU covers the same cells as the CPU rule, so it
                    // needs their count (exact inflow volume).
                    bool nearest = false;
                    Fluid::ShallowWaterSourceCells(region.grid, s, m_shallowSourceCells, &nearest);
                    if (m_shallowSourceCells.empty()) continue;
                    auto& out = view.sources[view.sourceCount++];
                    out.centreHalf = {s.centre.x, s.centre.y, s.halfExtents.x, s.halfExtents.y};
                    out.flow = {s.rate, s.velocity.x, s.velocity.y, s.drain ? 1.0f : 0.0f};
                    out.axisCount = {s.axis.x, s.axis.y, static_cast<f32>(m_shallowSourceCells.size()),
                                     nearest ? 1.0f : 0.0f};
                }
                const f32 minX = region.grid.origin.x - 0.5f * region.grid.cellSize;
                const f32 minZ = region.grid.origin.y - 0.5f * region.grid.cellSize;
                const f32 maxX = minX + region.grid.nx * region.grid.cellSize;
                const f32 maxZ = minZ + region.grid.nz * region.grid.cellSize;
                for (const Fluid::OceanWakeSource& w : service->WakeSources()) {
                    if (view.moverCount >= ShallowWaterView::kMaxMovers) break;
                    if (w.position.x + w.radius < minX || w.position.x - w.radius > maxX ||
                        w.position.z + w.radius < minZ || w.position.z - w.radius > maxZ)
                        continue;
                    auto& out = view.movers[view.moverCount++];
                    out.positionRadius = {w.position.x, w.position.y, w.position.z, w.radius};
                    out.velocityImmersion = {w.velocity.x, w.velocity.y, w.velocity.z, w.immersion};
                }
                m_shallowWaterViews.push_back(view);
            }
        }
    }
    if (!m_fluidDomainViews.empty()) {
        static bool reportedFluidScene = false;
        if (!reportedFluidScene) {
            LUMA_LOG_INFO("Editor", "Fluid viewport scene: {} domains, {} particles, GPU compute {}",
                          m_fluidDomainViews.size(), m_fluidDomainViews.front().initialCount,
                          gpuFluid ? "enabled" : "unavailable");
            reportedFluidScene = true;
        }
    }
    m_lumexRenderSprites.reserve(m_lumexScratchSprites.size());
    SceneRenderer* lumeXRenderer = m_renderer ? m_renderer->GetSceneRenderer() : nullptr;
    const auto& lumexGlobal = LumeX::LumeXProjectSettings::Global();
    LumeXVolumetricSettings volSettings;
    volSettings.enabled = lumexGlobal.enableVolumetricEffects;
    volSettings.volumeResolution = lumexGlobal.volumetricMaxResolution;
    volSettings.resolutionScale = lumexGlobal.volumetricResolutionScale;
    volSettings.temporalAccumulation = lumexGlobal.enableVolumetricTemporal;
    volSettings.lodDistance = lumexGlobal.volumetricLodDistance;
    volSettings.memoryBudgetMB = lumexGlobal.volumetricMemoryBudgetMB;
    volSettings.gpuBudgetMs = lumexGlobal.volumetricGpuBudgetMs;
    bool hasVolSettings = false;
    std::map<const LumeX::LumeXEmitterAsset*, std::pair<MeshHandle, MaterialHandle>> meshEmitters;
    u32 meshParticleCount = 0;
    for (const auto& sp : m_lumexScratchSprites) {
        const auto* config = sp.emitterConfig;
        auto resolveEmitter = [&](bool loadMesh) -> std::pair<MeshHandle, MaterialHandle> {
            if (!lumeXRenderer || !config) return {kInvalidHandle, kDefaultMaterialHandle};
            auto [it, inserted] = meshEmitters.try_emplace(config);
            if (inserted) {
                if (loadMesh && !config->meshPath.empty() && config->meshPath != "/Engine/BasicShapes/Cube.lumesh")
                    m_bridge.EnsureMesh(config->meshPath, *lumeXRenderer, m_assetPaths, &m_assetRegistry);
                if (!config->materialPath.empty())
                    m_bridge.EnsureMaterial(config->materialPath, *lumeXRenderer, *m_materials);
                it->second = {(!loadMesh || config->meshPath.empty() || config->meshPath == "/Engine/BasicShapes/Cube.lumesh")
                                  ? kInvalidHandle : m_bridge.MeshHandleFor(config->meshPath),
                              config->materialPath.empty() ? kDefaultMaterialHandle
                                                           : m_bridge.HandleFor(config->materialPath)};
            }
            return it->second;
        };
        if (sp.renderer == LumeX::RendererKind::Mesh) {
            if (!lumeXRenderer || !config || config->meshPath.empty() || meshParticleCount >= 2048)
                continue;
            const auto [mh, math] = resolveEmitter(true);
            const bool builtinCube = config->meshPath == "/Engine/BasicShapes/Cube.lumesh";
            if (!builtinCube && mh == kInvalidHandle) continue;
            LumeXMeshParticle inst;
            const Math::Vec3 scale{std::max(0.005f, sp.size.x),
                                   std::max(0.005f, sp.size.y),
                                   std::max(0.005f, sp.size.x)};
            inst.model = Math::Translate(sp.position) *
                         Math::RotateZ(sp.rotation3D.z) * Math::RotateY(sp.rotation3D.y) * Math::RotateX(sp.rotation3D.x) *
                         Math::Scale(scale);
            inst.mesh = mh;
            inst.primitive = MeshPrimitive::Cube;
            inst.material = math;
            inst.color = sp.color;
            inst.castShadows = config->meshCastShadows;
            inst.receiveLighting = config->meshReceiveLighting;
            m_lumexMeshParticles.push_back(inst);
            ++meshParticleCount;
            continue;
        }
        if (sp.renderer == LumeX::RendererKind::Volumetric && lumexGlobal.enableVolumetricEffects) {
            const auto [mh, math] = resolveEmitter(false);
            LumeXVolumetricParticle volP;
            volP.position = sp.position;
            volP.radius = std::max(0.05f, std::max(sp.size.x, sp.size.y) * 0.5f * (config ? config->volumetricRadiusMultiplier : 1.0f));
            volP.anisotropicScale = sp.anisotropicScale;
            volP.density = sp.density;
            volP.color = sp.color;
            volP.emission = sp.emission;
            volP.temperature = sp.temperature;
            volP.normalizedAge = sp.normalizedAge;
            volP.falloffMode = config ? static_cast<u32>(config->volumetricDensityFalloff) : 0u;
            volP.noiseStrength = config ? config->volumetricNoiseStrength : 0.35f;
            volP.noiseFrequency = config ? config->volumetricNoiseFrequency : 1.5f;
            volP.material = math;
            m_lumexVolumetricParticles.push_back(volP);
            if (config && !hasVolSettings) {
                hasVolSettings = true;
                volSettings.volumeResolution = std::min(lumexGlobal.volumetricMaxResolution, config->volumetricResolution);
                volSettings.rayMarchSteps = config->volumetricRayMarchSteps;
                volSettings.maxRayDistance = config->volumetricMaxRayDistance;
                volSettings.scatteringStrength = config->volumetricScatteringStrength;
                volSettings.absorptionStrength = config->volumetricAbsorptionStrength;
                volSettings.emissionMultiplier = config->volumetricEmissionMultiplier;
                volSettings.anisotropy = config->volumetricAnisotropy;
                volSettings.shadowQuality = static_cast<u32>(config->volumetricShadowQuality);
                volSettings.noiseStrength = config->volumetricNoiseStrength;
                volSettings.noiseFrequency = config->volumetricNoiseFrequency;
                volSettings.temporalAccumulation = config->volumetricTemporalAccumulation && lumexGlobal.enableVolumetricTemporal;
                volSettings.distanceLod = config->volumetricDistanceLod;
                volSettings.lodDistance = config->volumetricLodDistance;
            }
            continue;
        }
        if (sp.renderer == LumeX::RendererKind::Ribbon ||
            sp.renderer == LumeX::RendererKind::Trail ||
            sp.renderer == LumeX::RendererKind::Beam) continue;
        const auto [mh, math] = resolveEmitter(false);
        LumeXSpriteParticle rp;
        rp.position = sp.position;
        rp.normalizedAge = sp.normalizedAge;
        rp.color = sp.color;
        rp.size = sp.size;
        rp.rotation = sp.rotation;
        rp.seed = 0.0f;
        rp.material = math;
        rp.flipbookCols = config ? config->flipbookCols : 1u;
        rp.flipbookRows = config ? config->flipbookRows : 1u;
        rp.flipbookFps = config ? config->flipbookFps : 12.0f;
        rp.subImageIndex = sp.subImageIndex;
        if (config && lumeXRenderer)
            rp.spriteMaterial = m_lumexSpriteMaterials.IndexFor(*config, math, m_bridge, *lumeXRenderer, m_assetPaths);
        m_lumexRenderSprites.push_back(rp);
    }
    m_lumexRenderSprites.reserve(m_lumexRenderSprites.size() + m_fluidScratchParticles.size());
    for (const auto& particle : m_fluidScratchParticles) {
        LumeXSpriteParticle sprite;
        sprite.position = particle.position;
        sprite.normalizedAge = 0.0f;
        sprite.color = Math::Vec4{particle.color.x, particle.color.y, particle.color.z, 0.82f};
        sprite.size = {particle.radius * 2.0f, particle.radius * 2.0f};
        sprite.rotation = 0.0f;
        sprite.seed = 0.0f;
        sprite.material = kDefaultMaterialHandle;
        sprite.flipbookCols = 1;
        sprite.flipbookRows = 1;
        sprite.flipbookFps = 0.0f;
        m_lumexRenderSprites.push_back(sprite);
    }
    std::vector<LumeX::RenderParticleSegment> segs;
    LumeX::BuildRenderSegments(m_lumexScratchSprites, segs);
    for (const auto& s : segs) {
        LumeXSegmentParticle lsp;
        lsp.start = s.start;
        lsp.end = s.end;
        lsp.color = s.color;
        lsp.width = s.width;
        m_lumexSegmentParticles.push_back(lsp);
    }
    // GPU-simulated emitters (SimulationTarget::GPU): the runtime supplies a
    // per-frame parameter block per emitter; the Vulkan backend owns the particle
    // pools and runs the whole simulation on the GPU. v1 renders them with the
    // built-in sprite look (custom per-emitter materials for GPU emitters are a
    // follow-up); flipbook grid is carried through from the emitter config.
    m_lumexScratchGpu.clear();
    LumeX::LumeXSceneSystem::CollectActiveSceneGpuEmitters(ActiveScene(), m_lumexScratchGpu);
    m_lumexRenderGpuEmitters.clear();
    m_lumexRenderGpuEmitters.reserve(m_lumexScratchGpu.size());
    for (const auto& g : m_lumexScratchGpu) {
        LumeXGpuEmitter e;
        e.key = g.key;
        e.capacity = g.capacity;
        e.spawnCount = g.spawnCount;
        e.frameSeed = g.frameSeed;
        e.reset = g.reset;
        e.emitterOrigin = g.origin;
        e.spawnRadius = g.spawnRadius;
        e.baseVelocity = g.baseVelocity;
        e.velocitySpread = g.velocitySpread;
        e.spawnColor = g.color;
        e.minLife = g.minLife;
        e.maxLife = g.maxLife;
        e.sizeX = g.sizeX;
        e.sizeY = g.sizeY;
        e.gravity = g.gravity;
        e.linearDrag = g.linearDrag;
        e.vortexStrength = g.vortexStrength;
        e.curlAmplitude = g.curlAmplitude;
        e.curlFrequency = g.curlFrequency;
        e.wind = g.wind;
        e.enableCollision = g.enableCollision;
        e.collisionPlaneNormal = g.collisionPlaneNormal;
        e.collisionPlaneD = g.collisionPlaneD;
        e.restitution = g.restitution;
        e.friction = g.friction;
        e.collisionRadius = g.collisionRadius;
        e.baseColor = {1.0f, 1.0f, 1.0f, 1.0f};
        e.emissive = {0.0f, 0.0f, 0.0f};
        e.emissiveStrength = 1.0f;
        e.spriteMaterial = kNoSpriteMaterial;  // built-in soft-dot look (v1)
        if (g.emitterConfig != nullptr) {
            e.flipbookCols = std::max(1u, g.emitterConfig->flipbookCols);
            e.flipbookRows = std::max(1u, g.emitterConfig->flipbookRows);
            e.flipbookFps = g.emitterConfig->flipbookFps;
        }
        m_lumexRenderGpuEmitters.push_back(e);
    }
    scene.gpuEmitters = m_lumexRenderGpuEmitters.data();
    scene.gpuEmitterCount = static_cast<u32>(m_lumexRenderGpuEmitters.size());

    scene.particles = m_lumexRenderSprites.data();
    scene.particleCount = static_cast<u32>(m_lumexRenderSprites.size());
    scene.spriteMaterials = m_lumexSpriteMaterials.Materials().data();
    scene.spriteMaterialCount = static_cast<u32>(m_lumexSpriteMaterials.Materials().size());
    scene.fluidDomains = m_fluidDomainViews.data();
    scene.fluidDomainCount = static_cast<u32>(m_fluidDomainViews.size());
    scene.ocean = m_oceanView;
    scene.shallowWater = m_shallowWaterViews.empty() ? nullptr : m_shallowWaterViews.data();
    scene.shallowWaterCount = static_cast<u32>(m_shallowWaterViews.size());
    scene.meshParticles = m_lumexMeshParticles.data();
    scene.meshParticleCount = static_cast<u32>(m_lumexMeshParticles.size());
    scene.segmentParticles = m_lumexSegmentParticles.data();
    scene.segmentParticleCount = static_cast<u32>(m_lumexSegmentParticles.size());
    scene.volumetricParticles = m_lumexVolumetricParticles.data();
    scene.volumetricParticleCount = static_cast<u32>(m_lumexVolumetricParticles.size());
    scene.volumetricSettings = volSettings;
    if (!vp.showBloom) scene.postProcess.bloomEnabled = false;
    if (!vp.showEyeAdaptation) scene.postProcess.autoExposure = false;

    scene.grid.enabled = vp.showGrid;
    scene.grid.cellSize = 1.0f;
    scene.grid.majorEvery = 10;
    scene.grid.fadeStart = m_camDistance * 3.0f;
    scene.grid.fadeEnd = m_camDistance * 60.0f;
    scene.view = m_view;
    scene.fovYRadians = m_fovY;
    scene.nearZ = m_nearZ;
    scene.farZ = m_farZ;
    scene.instances = m_instances.data();
    scene.instanceCount = static_cast<u32>(m_instances.size());
    scene.lights = m_lights.data();
    scene.lightCount = static_cast<u32>(m_lights.size());

    // Viewport Show flags drive CRXSH diagnostics for both authoring and Play
    // scenes. Colliders use serialized component data; deformables use live
    // simulation vertices when a physics session is active and rest data otherwise.
    if (vp.showPhysicsColliders) DrawPhysicsColliders(ActiveScene(), DebugDrawer());
    if (vp.showPhysicsDeformables) DrawPhysicsDeformables(ActiveScene(), DebugDrawer());
    if (vp.showNavigation) {
        DrawNavigationDebug(ActiveScene(), DebugDrawer());

        // The generated navigation preview is a real translucent surface, not
        // a row of debug boxes.  Each quad is placed at the baked cell height,
        // therefore it follows a Landscape (and leaves holes for rejected or
        // obstructed cells) exactly as the navigation data does.
        m_navigationSurface.clear();
        const auto& navigation = ActiveScene().Navigation().Service();
        if (navigation.IsBuilt()) {
            const auto cells = navigation.DebugCells();
            constexpr std::size_t kMaxSurfaceCells = 18000;
            const std::size_t stride = std::max<std::size_t>(
                1, static_cast<std::size_t>(std::ceil(std::sqrt(
                       static_cast<float>(cells.size()) / static_cast<float>(kMaxSurfaceCells)))));
            const f32 cellSize = navigation.CellSize();
            const Vec3 color{0.08f, 0.92f, 0.20f};
            m_navigationSurface.reserve(std::min(cells.size() * 6, kMaxSurfaceCells * 6));
            const int width = cells.empty() ? 0 :
                1 + std::max_element(cells.begin(), cells.end(), [](const Navigation::DebugCell& a,
                                                                      const Navigation::DebugCell& b) {
                    return a.x < b.x;
                })->x;
            const int height = cells.empty() ? 0 :
                1 + std::max_element(cells.begin(), cells.end(), [](const Navigation::DebugCell& a,
                                                                      const Navigation::DebugCell& b) {
                    return a.z < b.z;
                })->z;
            auto cellAt = [&cells, width, height](int x, int z) -> const Navigation::DebugCell* {
                if (x < 0 || z < 0 || x >= width || z >= height) return nullptr;
                const auto& candidate = cells[static_cast<std::size_t>(z) * static_cast<std::size_t>(width) +
                                              static_cast<std::size_t>(x)];
                return candidate.x == x && candidate.z == z ? &candidate : nullptr;
            };
            // Height samples are stored at cell centres.  Derive every mesh
            // vertex from the adjacent walkable samples, rather than drawing a
            // flat quad at each centre.  Adjacent quads therefore share the
            // exact same corners and form one continuous terrain-following
            // surface rather than the striped, stepped triangles seen before.
            auto cornerHeight = [&cellAt](int x, int z) {
                f32 total = 0.0f;
                int count = 0;
                for (int dz = -1; dz <= 0; ++dz) {
                    for (int dx = -1; dx <= 0; ++dx) {
                        const auto* adjacent = cellAt(x + dx, z + dz);
                        if (adjacent && adjacent->walkable) {
                            total += adjacent->center.y;
                            ++count;
                        }
                    }
                }
                return count != 0 ? total / static_cast<f32>(count) : 0.0f;
            };
            const f32 originX = cells.empty() ? 0.0f : cells.front().center.x - cellSize * 0.5f;
            const f32 originZ = cells.empty() ? 0.0f : cells.front().center.z - cellSize * 0.5f;
            auto emitBlock = [&](int x, int z, int spanX, int spanZ) {
                if (m_navigationSurface.size() + 6 > kMaxSurfaceCells * 6) return false;
                // A slight offset avoids z-fighting without changing the
                // actual baked elevation used by navigation queries.
                constexpr f32 kPreviewOffset = 0.03f;
                const int x1 = x + spanX;
                const int z1 = z + spanZ;
                const Vec3 p0{originX + static_cast<f32>(x) * cellSize,
                              cornerHeight(x, z) + kPreviewOffset,
                              originZ + static_cast<f32>(z) * cellSize};
                const Vec3 p1{originX + static_cast<f32>(x1) * cellSize,
                              cornerHeight(x1, z) + kPreviewOffset,
                              originZ + static_cast<f32>(z) * cellSize};
                const Vec3 p2{originX + static_cast<f32>(x1) * cellSize,
                              cornerHeight(x1, z1) + kPreviewOffset,
                              originZ + static_cast<f32>(z1) * cellSize};
                const Vec3 p3{originX + static_cast<f32>(x) * cellSize,
                              cornerHeight(x, z1) + kPreviewOffset,
                              originZ + static_cast<f32>(z1) * cellSize};
                const OverlaySurfaceVertex a{p0, color, 0.38f};
                const OverlaySurfaceVertex b{p1, color, 0.38f};
                const OverlaySurfaceVertex c0{p2, color, 0.38f};
                const OverlaySurfaceVertex d{p3, color, 0.38f};
                m_navigationSurface.insert(m_navigationSurface.end(), {a, b, c0, a, c0, d});
                return true;
            };
            // Coarsen only completely uniform regions.  A block containing an
            // obstacle (or any other rejected cell) is subdivided until its
            // boundary reaches the native bake-cell size, so a small obstacle
            // cannot punch out a giant preview square.
            auto emitAdaptive = [&](auto&& self, int x, int z, int spanX, int spanZ) -> void {
                if (spanX <= 0 || spanZ <= 0 || m_navigationSurface.size() >= kMaxSurfaceCells * 6) return;
                int walkable = 0;
                const int count = spanX * spanZ;
                for (int zz = z; zz < z + spanZ; ++zz) {
                    for (int xx = x; xx < x + spanX; ++xx) {
                        const auto* sample = cellAt(xx, zz);
                        walkable += sample && sample->walkable ? 1 : 0;
                    }
                }
                if (walkable == 0) return;
                if (walkable == count) { emitBlock(x, z, spanX, spanZ); return; }
                if (spanX == 1 && spanZ == 1) return;
                const int left = std::max(1, spanX / 2);
                const int right = spanX - left;
                const int top = std::max(1, spanZ / 2);
                const int bottom = spanZ - top;
                self(self, x, z, left, top);
                if (right > 0) self(self, x + left, z, right, top);
                if (bottom > 0) self(self, x, z + top, left, bottom);
                if (right > 0 && bottom > 0) self(self, x + left, z + top, right, bottom);
            };
            const int previewStride = static_cast<int>(stride);
            for (int z = 0; z < height; z += previewStride) {
                for (int x = 0; x < width; x += previewStride) {
                    emitAdaptive(emitAdaptive, x, z, std::min(previewStride, width - x),
                                 std::min(previewStride, height - z));
                }
            }
            if (!m_navigationSurface.empty()) {
                scene.overlaySurfaces = m_navigationSurface.data();
                scene.overlaySurfaceVertexCount = static_cast<u32>(m_navigationSurface.size());
            }
        }
    } else {
        m_navigationSurface.clear();
    }

    // Ribbon, Trail, and Beam segments are now rendered via scene.segmentParticles
    // on the GPU ParticleRibbon pipeline. Keep overlay surfaces for navmesh only.

    // Overlay lines: the gizmo plus DebugDraw overlay shapes; depth-tested
    // DebugDraw shapes go to SceneView::lines (editor tools and PIE systems).
    m_overlayLines.clear();
    // Landscape mode: brush ring / ramp / partition grid on the surface, or the
    // New Landscape layout preview before one exists (no transform gizmo).
    const bool landscapeMode = m_levelMode == LevelMode::Landscape && !m_runner.PlayScene();
    if (landscapeMode) {
        auto landscapes = ActiveScene().Registry().view<const LandscapeComponent>();
        if (landscapes.begin() == landscapes.end()) {
            if (m_landscapePanel.Tab() == Editor::Panels::LandscapeTab::Manage) DrawNewLandscapePreview();
        } else {
            // Partition grid lines only while managing (Unreal shows them in
            // Manage mode); Sculpt shows just the brush, Paint nothing.
            const bool sculpt = m_landscapePanel.Tab() == Editor::Panels::LandscapeTab::Sculpt;
            const bool manage = m_landscapePanel.Tab() == Editor::Panels::LandscapeTab::Manage;
            const bool selecting = m_landscapePanel.SelectingCells();
            Editor::LandscapeBrushSettings brush = LandscapeBrush();
            if (!sculpt && !selecting) m_landscapeSystem.SetHover(false, {});
            m_landscapeSystem.DrawOverlays(ActiveScene(), brush, manage && m_landscapePanel.ShowComponentGrid(),
                                           manage && m_landscapePanel.ShowProxyGrid(), selecting);
        }
    }
    const bool proMeshMode = InProMeshEditor();
    if (proMeshMode) BuildProMeshOverlays();
    // Editor authoring overlays (transform gizmo, camera/light frustums) belong
    // to the edit view only: during Play the viewport shows the game camera, so
    // they must not be drawn into the game view.
    if (!m_runner.PlayScene() && !landscapeMode && !proMeshMode && ActiveScene().IsValid(m_selected) &&
        ActiveScene().Registry().all_of<TransformComponent>(m_selected)) {
        const auto& tf = ActiveScene().Registry().get<TransformComponent>(m_selected);
        GizmoTransform gt{tf.position, tf.rotationEuler, tf.scale};
        if (ActiveScene().Registry().all_of<SkeletonJointComponent>(m_selected)) {
            const Mat4 world = SkeletonJointWorldMatrix(ActiveScene(), m_selected);
            Vec3 position, scale;
            Quat rotation;
            if (DecomposeTRS(world, position, rotation, scale)) {
                gt = {position, EulerYXZDegrees(rotation), scale};
            }
        }
        // A selected spline point carries the gizmo instead of its actor.
        Vec3 pointWorld;
        if (SelectedSplinePoint(pointWorld)) gt = {pointWorld, {0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f}};
        const auto& lines = m_gizmo.BuildLines(gt, m_gizmoScale, m_view);
        m_overlayLines.assign(lines.begin(), lines.end());

        // Influence/frustum gizmo for the selected camera or light. Drawn as
        // overlay DebugDraw shapes (picked up just below), from the real
        // component data so it matches what the renderer uses.
        const Mat4 world = tf.Matrix();
        const Vec3 pos = tf.position;
        const Vec3 fwd = Normalize(Vec3(-world.m[8], -world.m[9], -world.m[10]));
        const Vec3 right = Normalize(Vec3(world.m[0], world.m[1], world.m[2]));
        auto& dd = DebugDrawer();
        using Overlay = DebugDraw::Mode;
        auto& reg = ActiveScene().Registry();
        if (reg.all_of<CameraComponent>(m_selected)) {
            const auto& cam = reg.get<CameraComponent>(m_selected);
            // Preview aspect: the game camera has no fixed aspect until it
            // renders, so use a 16:9 default (see design doc).
            const Mat4 invVP = world * Inverse(cam.ProjectionMatrix(16.0f / 9.0f));
            dd.Frustum(invVP, Vec3{0.8f, 0.8f, 0.85f}, Overlay::Overlay);
        }
        if (reg.all_of<LightComponent>(m_selected)) {
            const auto& lc = reg.get<LightComponent>(m_selected);
            // Lights shine along the entity's local +Z; the gizmos follow the
            // emitted light, not the camera-style -Z forward.
            const Vec3 aim = fwd * -1.0f;
            switch (lc.type) {
                case LightType::Spot:
                    dd.Cone(pos, aim, lc.range, lc.outerAngleDeg, lc.color, Overlay::Overlay);
                    dd.Cone(pos, aim, lc.range, lc.innerAngleDeg, lc.color, Overlay::Overlay);
                    break;
                case LightType::Point: {
                    dd.Sphere(pos, lc.attenuationRadius, lc.color, Overlay::Overlay);
                    if (lc.oneSided) {
                        // Arrow showing the focused emission (aim) direction.
                        const Vec3 up = Normalize(Vec3(world.m[4], world.m[5], world.m[6]));
                        const Vec3 tip = pos + aim * std::max(lc.attenuationRadius * 0.5f, 0.5f);
                        dd.Line(pos, tip, lc.color, Overlay::Overlay);
                        dd.Line(tip, tip - aim * 0.3f + right * 0.15f, lc.color, Overlay::Overlay);
                        dd.Line(tip, tip - aim * 0.3f - right * 0.15f, lc.color, Overlay::Overlay);
                        dd.Line(tip, tip - aim * 0.3f + up * 0.15f, lc.color, Overlay::Overlay);
                        dd.Line(tip, tip - aim * 0.3f - up * 0.15f, lc.color, Overlay::Overlay);
                    }
                    break;
                }
                case LightType::Tube: {
                    // Length runs along local X (right); the emission focus is
                    // the entity forward (aim), perpendicular to the length.
                    const Vec3 up = Normalize(Vec3(world.m[4], world.m[5], world.m[6]));
                    // Oriented box aligned to the light's axes (X = length).
                    Mat4 obb = Mat4::Identity();
                    obb.m[0] = right.x;  obb.m[1] = right.y;  obb.m[2] = right.z;
                    obb.m[4] = up.x;     obb.m[5] = up.y;     obb.m[6] = up.z;
                    obb.m[8] = fwd.x;    obb.m[9] = fwd.y;    obb.m[10] = fwd.z;
                    obb.m[12] = pos.x;   obb.m[13] = pos.y;   obb.m[14] = pos.z;
                    // The box IS the lit region: Length (X), Width (Y),
                    // Height (Z). Scale it on each axis to fit the space; the
                    // light fills it and stops at the faces (no spherical reach).
                    const f32 halfLen = std::max(lc.length * 0.5f, 0.01f);
                    const f32 halfW = std::max(lc.rectWidth * 0.5f, 0.01f);
                    const f32 halfH = std::max(lc.rectHeight * 0.5f, 0.01f);
                    dd.OrientedBox(obb, Vec3{halfLen, halfW, halfH}, lc.color, Overlay::Overlay);
                    // One-sided: arrow showing the focus (aim) direction.
                    if (lc.oneSided) {
                        const Vec3 tip = pos + aim * std::max(lc.length * 0.5f, 0.5f);
                        dd.Line(pos, tip, lc.color, Overlay::Overlay);
                        dd.Line(tip, tip - aim * 0.3f + right * 0.15f, lc.color, Overlay::Overlay);
                        dd.Line(tip, tip - aim * 0.3f - right * 0.15f, lc.color, Overlay::Overlay);
                    }
                    break;
                }
                case LightType::Rect: {
                    // Rectangle in the light's local X (width) / Y (height) plane.
                    const Vec3 up = Normalize(Vec3(world.m[4], world.m[5], world.m[6]));
                    const Vec3 hw = right * (lc.rectWidth * 0.5f);
                    const Vec3 hh = up * (lc.rectHeight * 0.5f);
                    const Vec3 c0 = pos - hw - hh, c1 = pos + hw - hh;
                    const Vec3 c2 = pos + hw + hh, c3 = pos - hw + hh;
                    dd.Line(c0, c1, lc.color, Overlay::Overlay);
                    dd.Line(c1, c2, lc.color, Overlay::Overlay);
                    dd.Line(c2, c3, lc.color, Overlay::Overlay);
                    dd.Line(c3, c0, lc.color, Overlay::Overlay);
                    break;
                }
                case LightType::Directional: {
                    // Aim arrow: a shaft plus four angled head lines.
                    const f32 len = 2.0f;
                    const Vec3 tip = pos + aim * len;
                    dd.Line(pos, tip, lc.color, Overlay::Overlay);
                    const Vec3 up = Normalize(Vec3(world.m[4], world.m[5], world.m[6]));
                    dd.Line(tip, tip - aim * 0.4f + right * 0.2f, lc.color, Overlay::Overlay);
                    dd.Line(tip, tip - aim * 0.4f - right * 0.2f, lc.color, Overlay::Overlay);
                    dd.Line(tip, tip - aim * 0.4f + up * 0.2f, lc.color, Overlay::Overlay);
                    dd.Line(tip, tip - aim * 0.4f - up * 0.2f, lc.color, Overlay::Overlay);
                    break;
                }
            }
        }
    }
    // Selected spline actor (river, lake, any Spline): its curve, the control
    // points (dragged in the viewport) and, for a river, its banks; while
    // points are being placed, a line to where the next click would land.
    if (!landscapeMode && !m_runner.PlayScene() && ActiveScene().IsValid(m_selected)) {
        const auto& reg = ActiveScene().Registry();
        const auto* spline = reg.try_get<Spline::SplineComponent>(m_selected);
        const auto* stf = reg.try_get<TransformComponent>(m_selected);
        if (spline && stf) {
            auto& dd = DebugDrawer();
            const auto* sw = reg.try_get<Fluid::FluidShallowWaterComponent>(m_selected);
            const bool river = sw && sw->shape == static_cast<u32>(Fluid::ShallowWaterShape::River);
            const bool closed = spline->closed || (sw && sw->shape == static_cast<u32>(Fluid::ShallowWaterShape::Lake));
            std::vector<Vec3> poly = Spline::SplineTessellate(spline->points, stf->position, closed, 12);
            if (closed && poly.size() > 2) poly.push_back(poly.front());
            const Vec3 lineColor{0.25f, 0.8f, 1.0f}, bankColor{0.15f, 0.45f, 0.7f};
            const f32 hw = sw ? 0.5f * std::max(sw->width, 0.2f) : 0.0f;
            for (usize i = 0; i + 1 < poly.size(); ++i) {
                dd.Line(poly[i], poly[i + 1], lineColor, DebugDraw::Mode::Overlay);
                if (!river) continue;
                Vec3 t = poly[i + 1] - poly[i];
                t.y = 0.0f;
                const f32 len = std::sqrt(t.x * t.x + t.z * t.z);
                if (len < 1e-5f) continue;
                const Vec3 side{-t.z / len * hw, 0.0f, t.x / len * hw};
                dd.Line(poly[i] + side, poly[i + 1] + side, bankColor, DebugDraw::Mode::Overlay);
                dd.Line(poly[i] - side, poly[i + 1] - side, bankColor, DebugDraw::Mode::Overlay);
            }
            for (usize i = 0; i < spline->points.size(); ++i) {
                const Vec3 p = stf->position + spline->points[i];
                const bool picked = m_splinePointOwner == m_selected && static_cast<i32>(i) == m_splinePoint;
                const bool hot = picked || static_cast<i32>(i) == m_splineHandleHover;
                const f32 s = hot ? 0.55f : 0.35f;
                const Vec3 c = picked ? Vec3{1.0f, 0.45f, 0.1f}
                             : hot    ? Vec3{1.0f, 1.0f, 1.0f}
                                   : i == 0 && river ? Vec3{0.3f, 1.0f, 0.4f} : Vec3{1.0f, 0.85f, 0.2f};
                dd.Line(p - Vec3{s, 0.0f, 0.0f}, p + Vec3{s, 0.0f, 0.0f}, c, DebugDraw::Mode::Overlay);
                dd.Line(p - Vec3{0.0f, 0.0f, s}, p + Vec3{0.0f, 0.0f, s}, c, DebugDraw::Mode::Overlay);
                dd.Line(p, p + Vec3{0.0f, 2.0f * s, 0.0f}, c, DebugDraw::Mode::Overlay);
            }
            if (m_splinePlacement == m_selected && m_placementHoverValid) {
                const Vec3 h = m_placementHover;
                const Vec3 c{0.4f, 1.0f, 0.6f};
                dd.Line(h - Vec3{0.4f, 0.0f, 0.0f}, h + Vec3{0.4f, 0.0f, 0.0f}, c, DebugDraw::Mode::Overlay);
                dd.Line(h - Vec3{0.0f, 0.0f, 0.4f}, h + Vec3{0.0f, 0.0f, 0.4f}, c, DebugDraw::Mode::Overlay);
                dd.Line(h, h + Vec3{0.0f, 1.0f, 0.0f}, c, DebugDraw::Mode::Overlay);
                if (!spline->points.empty())
                    dd.Line(stf->position + spline->points.back(), h, c, DebugDraw::Mode::Overlay);
            }
        }
    }
    const auto& debugOverlay = DebugDrawer().Lines(DebugDraw::Mode::Overlay);
    m_overlayLines.insert(m_overlayLines.end(), debugOverlay.begin(), debugOverlay.end());
    if (!m_overlayLines.empty()) {
        scene.overlayLines = m_overlayLines.data();
        scene.overlayLineVertexCount = static_cast<u32>(m_overlayLines.size());
    }
    const auto& debugLines = DebugDrawer().Lines(DebugDraw::Mode::DepthTested);
    m_debugLines.assign(debugLines.begin(), debugLines.end());
    if (!m_debugLines.empty()) {
        scene.lines = m_debugLines.data();
        scene.lineVertexCount = static_cast<u32>(m_debugLines.size());
    }
    // Shapes are per frame: everything added since the last view is in this one.
    DebugDrawer().Clear();
    return scene;
}

void EditorScreen::SetEditorIcons(const IconSet& icons) {
    m_icons = icons;
    m_viewportPanel.SetIcons(icons.viewport);
    m_consolePanel.SetBadgeIcons(icons.error, icons.warning);
    const std::pair<const char*, TextureHandle> tabs[] = {
        {"TabOutliner", icons.tabOutliner}, {"TabDetails", icons.tabDetails},
        {"TabViewport", icons.tabViewport}, {"TabContent", icons.tabContent},
        {"TabOutputLog", icons.tabOutputLog},
    };
    for (const auto& [name, texture] : tabs) {
        if (Editor::EditorImages().Contains(name)) continue;  // set once per editor
        m_uiRegistrations.Add(
            Editor::EditorImages().Register(name, texture, Slate::Icon::None, "Engine"));
    }
}

void EditorScreen::TickSimulation(f64 seconds) {
    if (!m_runner.PlayScene()) return;
    // Roll the frame's input (this frame's platform events were already fed in
    // FeedEvent) so gameplay sees fresh pressed-edges and mouse delta, then tick.
    Input::Runtime().NewFrame();
    // Player-controlled characters read the same default bindings as the
    // built-in ControllerSystem (WASD / arrows).
    const Input::KeyActionMap& map = Input::KeyActionMap::Default();
    SetPlayMovementInput(map.Axis(Input::Runtime(), "MoveForward"),
                         map.Axis(Input::Runtime(), "MoveRight"));
    m_runner.Tick(seconds);
}

void EditorScreen::BeginPlay() {
    if (m_runner.PlayScene()) {
        m_runner.SetPaused(false);
        return;
    }
    std::string error;
    // TODO(physics): once Engine/CRXSH lands on main, push m_physics into the
    // runtime here before play starts (after EnsureCrxshPhysics(), which already
    // runs when host.sceneSystems is set):
    //   #include "Luma/CRXSH/PhysicsSystem.h"
    //   auto& g = Luma::PhysicsSettingsGlobal();
    //   g.gravity = m_physics.gravity; g.velocityIterations = m_physics.velocityIterations;
    //   g.baumgarte = m_physics.baumgarte; g.penetrationSlop = m_physics.penetrationSlop;
    //   g.enableSleeping = m_physics.enableSleeping;
    // The settings persist to Config/Physics.json today; only the runtime handoff
    // waits on the CRXSH module.
    if (!m_runner.Begin(m_authoringScene, m_simulation, &error)) {
        LUMA_USER_ERROR("Scene", "Cannot start Play in Editor: {}", error);
        return;
    }
    m_authoringSelected = m_selected;
    m_authoringSelection = m_selection;
    m_authoringClipboard = std::move(m_clipboard);
    m_authoringNextNumber = m_nextNumber;
    m_clipboard.Clear();
    std::erase_if(m_selection, [this](Entity e) { return !ActiveScene().IsValid(e); });
    if (!ActiveScene().IsValid(m_selected)) m_selected = kNullEntity;
    m_inspectorPanel.ClosePopups();
    m_outlinerPanel.ClearSelection();
    m_bridge.ClearPlacementPreview();
    m_bridge.ResetRootMotion();
    SpawnDefaultPlayCamera();
    m_warnedNoGameCamera = false;
    Input::Runtime().Reset();  // no held keys/stale mouse delta leak into the run
    LUMA_LOG_INFO("Scene", "Started Play in Editor");
}

// A scene with no camera still gets a view: Play spawns a transient camera at
// the editor viewpoint (the play copy only; the authored scene is untouched).
// The camera is static — the game view reflects the scene as authored, so
// editor-style fly controls never bleed into it. A scene makes its camera
// movable by authoring a ControllerComponent (or a player-controlled character).
void EditorScreen::SpawnDefaultPlayCamera() {
    using namespace Math;
    Scene* play = m_runner.PlayScene();
    if (play == nullptr) return;
    auto& reg = play->Registry();
    auto cameras = reg.view<const CameraComponent>();
    if (cameras.begin() != cameras.end()) return;

    const Entity e = play->CreateEntity("Play Camera");
    // Pose of the editor's orbit camera (as BuildSceneView builds m_view).
    // Transform = RotateY(yaw) * RotateX(pitch) looks down -Z, so
    // forward = (-cos(p) sin(y), sin(p), -cos(p) cos(y)).
    const Vec3 eye(m_camTarget.x + m_camDistance * std::cos(m_camPitch) * std::sin(m_camYaw),
                   m_camTarget.y + m_camDistance * std::sin(m_camPitch),
                   m_camTarget.z + m_camDistance * std::cos(m_camPitch) * std::cos(m_camYaw));
    const Vec3 forward = Normalize(m_camTarget - eye);
    TransformComponent tf;
    tf.position = eye;
    tf.rotationEuler = Vec3(Degrees(std::asin(std::clamp(forward.y, -1.0f, 1.0f))),
                            Degrees(std::atan2(-forward.x, -forward.z)), 0.0f);
    reg.emplace_or_replace<TransformComponent>(e, tf);
    CameraComponent cam;
    cam.fovYDegrees = Degrees(m_fovY);
    cam.nearZ = m_nearZ;
    cam.farZ = m_farZ;
    cam.primary = true;
    reg.emplace_or_replace<CameraComponent>(e, cam);

    LUMA_LOG_INFO("Scene", "Scene has no camera; Play uses a static transient camera at the editor view");
}

void EditorScreen::StopPlay() {
    if (!m_runner.PlayScene()) return;
    m_inspectorPanel.ClosePopups();
    m_outlinerPanel.ClearSelection();
    m_bridge.ClearPlacementPreview();
    m_bridge.ResetRootMotion();
    if (SceneRenderer* sr = m_renderer ? m_renderer->GetSceneRenderer() : nullptr) {
        m_crxshDeformables.Clear(*sr);  // release the deformables' dynamic GPU meshes
        m_waterRender.Clear(*sr);
    }
    m_runner.End();
    m_selection = std::move(m_authoringSelection);
    std::erase_if(m_selection, [this](Entity e) { return !m_authoringScene.IsValid(e); });
    m_selected = m_authoringScene.IsValid(m_authoringSelected) ? m_authoringSelected : kNullEntity;
    m_clipboard = std::move(m_authoringClipboard);
    m_nextNumber = m_authoringNextNumber;
    Input::Runtime().Reset();
    LUMA_LOG_INFO("Scene", "Stopped Play in Editor");
}

void EditorScreen::SetPlayMovementInput(f32 forward, f32 right) {
    Scene* playScene = m_runner.PlayScene();
    if (!playScene) return;
    for (Entity entity : playScene->Registry().view<CharacterControllerComponent>()) {
        auto& controller = playScene->Registry().get<CharacterControllerComponent>(entity);
        if (!controller.playerControlled) continue;
        // A character driven by an Input asset + controller graph (Add Movement
        // Input) is not fed the default WASD bindings; this stays a fallback for
        // player characters with no input asset authored.
        if (playScene->Registry().all_of<Input::InputComponent>(entity)) continue;
        controller.inputForward = std::clamp(forward, -1.0f, 1.0f);
        controller.inputRight = std::clamp(right, -1.0f, 1.0f);
    }
}

void EditorScreen::RegisterEditorUi() {
    using Editor::MenuEntryDesc;
    using Editor::PanelDesc;
    Editor::MenuRegistry& menus = Editor::Menus();
    Editor::PanelRegistry& panels = Editor::EditorPanels();
    RegistrationSet& reg = m_uiRegistrations;

    // --- Menu bar ---------------------------------------------------------------
    reg.Add(menus.RegisterMenu({"File", "File", 0, "Engine"}));
    reg.Add(menus.RegisterMenu({"Edit", "Edit", 100, "Engine"}));
    reg.Add(menus.RegisterMenu({"Assets", "Assets", 200, "Engine"}));
    reg.Add(menus.RegisterMenu({"Tools", "Tools", 800, "Engine"}));  // plugin tools
    reg.Add(menus.RegisterMenu({"LumeX", "LumeX", 850, "Engine"}));
    reg.Add(menus.RegisterMenu({"Window", "Window", 900, "Engine"}));

    auto entry = [](std::string id, std::string menu, std::string section, std::string label,
                    std::string icon, i32 order, std::function<void()> run) {
        MenuEntryDesc e;
        e.id = std::move(id);
        e.menu = std::move(menu);
        e.section = std::move(section);
        e.label = std::move(label);
        e.icon = std::move(icon);
        e.order = order;
        e.owner = "Engine";
        e.execute = std::move(run);
        return e;
    };
    auto hasProject = [this] { return m_project.has_value(); };
    auto hasSelection = [this] { return ActiveScene().IsValid(m_selected); };

    {
        MenuEntryDesc e = entry("File.NewScene", "File", "Scene", "New Scene", "Plus", -30,
                                [this] { m_showNewSceneDialog = true; });
        e.tooltip = "Create a new scene (choose Empty, Basic or Advanced).";
        e.isEnabled = [this] { return m_project.has_value() && !m_runner.PlayScene(); };
        reg.Add(menus.RegisterEntry(std::move(e)));
    }
    {
        MenuEntryDesc e = entry("File.OpenScene", "File", "Scene", "Open Scene...", "Browse", -20,
                                [this] { OpenSceneDialog(); });
        e.tooltip = "Open an existing .lscene file.";
        e.isEnabled = [this] { return m_project.has_value() && !m_runner.PlayScene(); };
        reg.Add(menus.RegisterEntry(std::move(e)));
    }
    {
        // Open Recent: a submenu rebuilt each time the File menu opens, listing the
        // recently opened scenes that still exist on disk.
        Editor::MenuSectionDesc s;
        s.id = "File.OpenRecent";
        s.menu = "File";
        s.section = "Scene";
        s.owner = "Engine";
        s.order = -10;
        s.fill = [this](Slate::MenuBuilder& b) {
            if (!m_recentScenesLoaded) LoadRecentScenes();
            std::vector<std::filesystem::path> existing;
            for (const auto& p : m_recentScenes) {
                std::error_code ec;
                if (std::filesystem::exists(p, ec)) existing.push_back(p);
            }
            b.AddSubMenu(
                "Open Recent", Slate::Icon::None,
                [this, existing](Slate::MenuBuilder& sub) {
                    if (existing.empty()) {
                        Slate::MenuEntryOptions o;
                        o.enabled = false;
                        sub.AddEntry("(no recent scenes)", Slate::Icon::None, [] {}, o);
                        return;
                    }
                    for (const std::filesystem::path& p : existing) {
                        Slate::MenuEntryOptions o;
                        o.enabled = m_project.has_value() && !m_runner.PlayScene();
                        o.tooltip = p.string();
                        sub.AddEntry(p.filename().string(), Slate::Icon::None,
                                     [this, p] { OpenSceneFile(p); }, o);
                    }
                },
                "Reopen a recently closed scene.");
        };
        reg.Add(menus.RegisterSection(std::move(s)));
    }
    {
        MenuEntryDesc e = entry("File.SaveScene", "File", "Scene", "Save Scene", "Save", 0,
                                [this] { SaveScene(); });
        e.tooltip = "Write the open scene to disk.";
        e.shortcut = "Ctrl+S";
        e.isEnabled = [this] { return m_project.has_value() && !m_runner.PlayScene(); };
        reg.Add(menus.RegisterEntry(std::move(e)));
    }
    {
        MenuEntryDesc e = entry("File.ShowProject", "File", "Project", "Show Project in Explorer",
                                "Browse", 100, [this] {
                                    if (m_project) {
                                        RevealInExplorer(m_project->AssetsDir().parent_path());
                                    }
                                });
        e.isEnabled = hasProject;
        reg.Add(menus.RegisterEntry(std::move(e)));
    }
    {
        MenuEntryDesc e = entry("File.PackageProject", "File", "Project", "Package Project...",
                                "Browse", 110, [this] {
                                    if (!m_project) return;
                                    m_packageStatus.clear();
                                    m_packageOk = false;
                                    LoadPackagingDefaults();
                                    if (m_packageOutputDir.empty()) {
                                        m_packageOutputDir =
                                            (m_project->RootDir().parent_path() /
                                             (m_project->Name() + "_Package"))
                                                .string();
                                    }
                                    m_packageRequested = true;
                                });
        e.tooltip = "Cook this project into a standalone, runnable build.";
        e.isEnabled = [this] { return m_project.has_value() && !m_runner.PlayScene(); };
        reg.Add(menus.RegisterEntry(std::move(e)));
    }
    {
        // Dynamic Undo/Redo labels ("Undo Translate Cube"), rebuilt each time the
        // Edit menu opens so they name the next operation and disable when none.
        Editor::MenuSectionDesc s;
        s.id = "Edit.History";
        s.menu = "Edit";
        s.section = "History";
        s.owner = "Engine";
        s.order = -110;
        s.fill = [this](Slate::MenuBuilder& b) {
            Slate::MenuEntryOptions u;
            u.shortcut = "Ctrl+Z";
            u.enabled = m_history.CanUndo();
            u.tooltip = "Undo the last change.";
            const std::string& ul = m_history.UndoLabel();
            b.AddEntry(ul.empty() ? "Undo" : ("Undo " + ul), Slate::Icon::None,
                       [this] { PerformUndo(); }, u);
            Slate::MenuEntryOptions r;
            r.shortcut = "Ctrl+Y";
            r.enabled = m_history.CanRedo();
            r.tooltip = "Redo the last undone change.";
            const std::string& rl = m_history.RedoLabel();
            b.AddEntry(rl.empty() ? "Redo" : ("Redo " + rl), Slate::Icon::None,
                       [this] { PerformRedo(); }, r);
        };
        reg.Add(menus.RegisterSection(std::move(s)));
    }
    // Cut / Copy keep one-per-scene holders (e.g. the Environment) in the scene.
    auto canCopySelection = [this] {
        return ActiveScene().IsValid(m_selected) && !OnePerSceneComponentOf(ActiveScene(), m_selected);
    };
    {
        MenuEntryDesc e = entry("Edit.Cut", "Edit", "Selection", "Cut", "", -30,
                                [this] { CutEntities(m_selected); });
        e.shortcut = "Ctrl+X";
        e.isEnabled = canCopySelection;
        reg.Add(menus.RegisterEntry(std::move(e)));
    }
    {
        MenuEntryDesc e = entry("Edit.Copy", "Edit", "Selection", "Copy", "", -20,
                                [this] { CopyEntities(m_selected); });
        e.shortcut = "Ctrl+C";
        e.isEnabled = canCopySelection;
        reg.Add(menus.RegisterEntry(std::move(e)));
    }
    {
        MenuEntryDesc e = entry("Edit.Paste", "Edit", "Selection", "Paste", "", -10, [this] {
            PasteEntities(ActiveScene().IsValid(m_selected) ? m_selected : kNullEntity, false);
        });
        e.shortcut = "Ctrl+V";
        e.tooltip = "Paste as a sibling of the selection, or at the scene root.";
        e.isEnabled = [this] { return !m_clipboard.Empty(); };
        reg.Add(menus.RegisterEntry(std::move(e)));
    }
    {
        MenuEntryDesc e = entry("Edit.EditorPreferences", "Edit", "Configuration",
                                "Editor Preferences", "Gear", 190,
                                [this] { m_preferencesOpen = true; });
        e.tooltip = "Your own editor settings (all projects).";
        reg.Add(menus.RegisterEntry(std::move(e)));
    }
    {
        MenuEntryDesc e = entry("Edit.Duplicate", "Edit", "Selection", "Duplicate", "Duplicate", 0,
                                [this] { DuplicateEntity(m_selected); });
        e.shortcut = "Ctrl+D";
        e.isEnabled = [this] {
            return ActiveScene().IsValid(m_selected) && !OnePerSceneComponentOf(ActiveScene(), m_selected);
        };
        reg.Add(menus.RegisterEntry(std::move(e)));
    }
    {
        MenuEntryDesc e = entry("Edit.Delete", "Edit", "Selection", "Delete", "Trash", 10,
                                [this] { DeleteEntity(m_selected); });
        e.shortcut = "Delete";
        e.isEnabled = hasSelection;
        reg.Add(menus.RegisterEntry(std::move(e)));
    }
    {
        MenuEntryDesc e = entry("Edit.Focus", "Edit", "Selection", "Focus in Viewport", "Focus", 20,
                                [this] { FocusEntity(m_selected); });
        e.shortcut = "F";
        e.isEnabled = hasSelection;
        reg.Add(menus.RegisterEntry(std::move(e)));
    }
    {
        MenuEntryDesc e = entry("Assets.Import", "Assets", "Content", "Import...", "Import", 0,
                                [this] { ImportAssetsInto(m_contentBrowser.CurrentFolder()); });
        e.tooltip = "Import files into the open Content Browser folder.";
        e.isEnabled = hasProject;
        reg.Add(menus.RegisterEntry(std::move(e)));
    }
    {
        MenuEntryDesc e = entry("Assets.Refresh", "Assets", "Content", "Refresh Content",
                                "Refresh", 10, [this] {
                                    m_assetRegistry.Scan();
                                    if (m_sourceWatch) m_sourceWatch->InvalidateAll();
                                });
        e.tooltip = "Rescan the project's content from disk.";
        reg.Add(menus.RegisterEntry(std::move(e)));
    }
    {
        MenuEntryDesc e = entry("Edit.ProjectSettings", "Edit", "Configuration",
                                "Project Settings...", "Gear", 200,
                                [this] { m_projectSettings.Open(); });
        e.tooltip = "Settings stored in this project's Config folder.";
        e.isEnabled = hasProject;
        reg.Add(menus.RegisterEntry(std::move(e)));
    }
    auto play = entry("Tools.Play", "Tools", "Simulation", "Play", "Play", 0, [this] { BeginPlay(); });
    play.isEnabled = [this] { return !m_runner.PlayScene() || m_runner.Paused(); };
    reg.Add(menus.RegisterEntry(std::move(play)));
    auto pause = entry("Tools.Pause", "Tools", "Simulation", "Pause / Resume", "Pause", 1,
                       [this] { m_runner.SetPaused(!m_runner.Paused()); });
    pause.isEnabled = [this] { return m_runner.PlayScene() != nullptr; };
    reg.Add(menus.RegisterEntry(std::move(pause)));
    auto step = entry("Tools.Step", "Tools", "Simulation", "Single Step", "Play", 2, [this] { m_runner.Step(); });
    step.isEnabled = [this] { return m_runner.Paused(); };
    reg.Add(menus.RegisterEntry(std::move(step)));
    auto stop = entry("Tools.Stop", "Tools", "Simulation", "Stop", "Stop", 3, [this] { StopPlay(); });
    stop.isEnabled = [this] { return m_runner.PlayScene() != nullptr; };
    reg.Add(menus.RegisterEntry(std::move(stop)));
    {
        MenuEntryDesc e = entry("Tools.GenerateNavigation", "Tools", "Navigation", "Generate Navigation", "Grid", 20,
                                [this] { GenerateNavigation(); });
        e.tooltip = "Build navigation from the placed Nav Mesh Bounds Volumes and obstacles, then show the preview.";
        e.isEnabled = [this] { return !m_runner.PlayScene(); };
        reg.Add(menus.RegisterEntry(std::move(e)));
    }
    {
        MenuEntryDesc e = entry("Tools.TestSelectedNavigationAgent", "Tools", "Navigation", "Test Selected Agent", "Play", 21,
                                [this] { TestSelectedNavigationAgent(); });
        e.tooltip = "In Play mode, sends the selected Navigation Agent to a reachable destination and displays its cyan path.";
        e.isEnabled = [this] { return m_runner.PlayScene() != nullptr; };
        reg.Add(menus.RegisterEntry(std::move(e)));
    }
    reg.Add(Editor::Panels::RegisterGeneralPage(
        Editor::SettingsPages(), m_general,
        [this] { return m_project ? m_project->Name() : std::string{}; },
        [this] { return m_project ? m_project->EngineVersion() : std::string{}; }));
    reg.Add(Editor::Panels::RegisterSimulationPage(Editor::SettingsPages(), m_simulation));
    reg.Add(Editor::Panels::RegisterDisplayPage(Editor::SettingsPages(), m_graphics.display, [this] {
        return m_activePresentMode ? m_activePresentMode() : std::string{};
    }));
    reg.Add(Editor::Panels::RegisterRenderingPage(Editor::SettingsPages(), m_graphics.rendering));
    reg.Add(Editor::Panels::RegisterPhysicsPage(Editor::SettingsPages(), m_physics));
    reg.Add(Editor::Panels::RegisterAudioPage(Editor::SettingsPages(), m_audio));
    reg.Add(Editor::Panels::RegisterInputPage(Editor::SettingsPages(), m_input));
    reg.Add(Editor::Panels::RegisterTimePage(Editor::SettingsPages(), m_time));
    reg.Add(Editor::Panels::RegisterNavigationPage(Editor::SettingsPages(), m_navigation));
    reg.Add(Editor::Panels::RegisterLumeXPage(Editor::SettingsPages()));
    EditorPlugins::RegisterPluginsWindow(reg, menus, [this] { OpenPluginsWindow(); });
    CodeEditor::RegisterCodeEditorWindow(reg, menus, [this] { OpenCodeEditor(); });
    {
        MenuEntryDesc e = entry("Tools.XGraph", "Tools", "Programming", "XGraph", "Graph", 101,
                                [this] { OpenXGraphEditor(); });
        e.tooltip = "Open the XGraph visual-scripting editor.";
        reg.Add(menus.RegisterEntry(std::move(e)));
    }
    {
        MenuEntryDesc e = entry("LumeX.NewEffect", "LumeX", "Create", "New LumeX Effect", "Plus", 0,
                                [this] { CreateLumeXAsset(m_contentBrowser.CurrentFolder()); });
        e.tooltip = "Create a .lumex particle system in the current Content Browser folder.";
        e.isEnabled = hasProject;
        reg.Add(menus.RegisterEntry(std::move(e)));
    }
    {
        MenuEntryDesc e = entry("LumeX.OpenSelected", "LumeX", "Open", "Open Selected Effect", "Browse", 10,
                                [this] {
            if (const AssetData* data = m_assetRegistry.Lookup(m_contentBrowser.Selected())) {
                if (data->extension == ".lumex" || data->extension == ".lmuex")
                    OpenLumeXEditor(data->packagePath);
            }
        });
        e.tooltip = "Open the Content Browser's selected .lumex asset in the LumeX Editor.";
        e.isEnabled = [this] {
            const AssetData* data = m_assetRegistry.Lookup(m_contentBrowser.Selected());
            return data && (data->extension == ".lumex" || data->extension == ".lmuex");
        };
        reg.Add(menus.RegisterEntry(std::move(e)));
    }
    {
        MenuEntryDesc e = entry("LumeX.SaveActive", "LumeX", "Open", "Save Active Effect", "Save", 20,
                                [this] {
            if (auto* editor = ActiveLumeXEditor()) editor->SaveFile();
        });
        e.shortcut = "Ctrl+S";
        e.isEnabled = [this] { return ActiveLumeXEditor() != nullptr; };
        reg.Add(menus.RegisterEntry(std::move(e)));
    }
    {
        MenuEntryDesc e = entry("LumeX.CompileActive", "LumeX", "Open", "Compile Active Effect",
                                "Refresh", 30, [this] {
            if (auto* editor = ActiveLumeXEditor()) editor->CompileNow();
        });
        e.isEnabled = [this] { return ActiveLumeXEditor() != nullptr; };
        reg.Add(menus.RegisterEntry(std::move(e)));
    }
    {
        MenuEntryDesc e = entry("LumeX.PlayActive", "LumeX", "Preview", "Play / Pause Active Effect",
                                "Play", 40, [this] {
            if (auto* editor = ActiveLumeXEditor()) editor->PlayPause();
        });
        e.shortcut = "Space";
        e.isEnabled = [this] { return ActiveLumeXEditor() != nullptr; };
        reg.Add(menus.RegisterEntry(std::move(e)));
    }
    {
        MenuEntryDesc e = entry("LumeX.ResetLayout", "LumeX", "Layout", "Reset Active Layout",
                                "Reset", 50, [this] {
            if (auto* editor = ActiveLumeXEditor()) editor->ResetLayout();
        });
        e.isEnabled = [this] { return ActiveLumeXEditor() != nullptr; };
        reg.Add(menus.RegisterEntry(std::move(e)));
    }
    {
        MenuEntryDesc e = entry("LumeX.OpenExplosion", "LumeX", "Samples", "Open FX_Explosion_LX",
                                "Play", 60, [this] {
            if (!m_project) return;
            const auto sample = m_project->AssetsDir() / "Samples" / "FX_Explosion_LX.lumex";
            if (std::filesystem::exists(sample)) OpenLumeXEditor(sample);
            else LUMA_USER_ERROR("LumeX", "Sample not found: {}", sample.string());
        });
        e.tooltip = "Open the five-emitter reference explosion system.";
        e.isEnabled = hasProject;
        reg.Add(menus.RegisterEntry(std::move(e)));
    }
    m_pluginsWindow.openUrl = [](std::string_view url) { OpenExternal(std::string(url)); };
    reg.Add(Editor::Panels::RegisterMapsAndModesPage(
        Editor::SettingsPages(), m_mapsAndModes, [this] {
            // Every scene file under Assets/, as a project-relative path.
            std::vector<std::string> scenes;
            if (!m_project) return scenes;
            std::error_code ec;
            for (auto it = std::filesystem::recursive_directory_iterator(m_project->AssetsDir(), ec);
                 !ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
                if (it->is_regular_file(ec) && it->path().extension() == Project::kSceneExtension) {
                    scenes.push_back(
                        std::filesystem::relative(it->path(), m_project->RootDir(), ec)
                            .generic_string());
                }
            }
            std::sort(scenes.begin(), scenes.end());
            return scenes;
        }));
    reg.Add(Editor::Panels::RegisterTagsAndLayersPage(Editor::SettingsPages(), m_layers));
    reg.Add(Editor::Panels::RegisterPackagingPage(Editor::SettingsPages(), m_packaging, [this] {
        std::vector<std::string> scenes;
        if (!m_project) return scenes;
        std::error_code ec;
        for (auto it = std::filesystem::recursive_directory_iterator(m_project->AssetsDir(), ec);
             !ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
            if (it->is_regular_file(ec) && it->path().extension() == Project::kSceneExtension) {
                scenes.push_back(
                    std::filesystem::relative(it->path(), m_project->RootDir(), ec).generic_string());
            }
        }
        std::sort(scenes.begin(), scenes.end());
        return scenes;
    }));
    {
        Editor::MenuSectionDesc s;
        s.id = "Window.Panels";
        s.menu = "Window";
        s.section = "Panels";
        s.owner = "Engine";
        s.order = 0;
        s.fill = [this](Slate::MenuBuilder& b) { m_panelHost->FillWindowMenu(b); };
        reg.Add(menus.RegisterSection(std::move(s)));
    }
    {
        MenuEntryDesc e = entry("Window.ResetLayout", "Window", "Layout", "Reset Layout", "Reset",
                                100, [this] {
                                    m_panelHost->ResetLayout();
                                    // Asset editor tabs survive a layout reset.
                                    for (const auto& editor : m_materialEditors) {
                                        DockMaterialEditor(editor.get());
                                    }
                                });
        e.tooltip = "Restore the default panel arrangement.";
        reg.Add(menus.RegisterEntry(std::move(e)));
    }

    // --- Dock panels (registration order = default layout build order) ----------
    auto panel = [](std::string id, std::string title, std::string icon, std::string tooltip,
                    std::string nextTo, Slate::DockDir dir, f32 ratio,
                    std::function<void(Slate::Context&, const Rect&,
                                       Editor::Panels::PanelContext&)> draw) {
        PanelDesc p;
        p.id = std::move(id);
        p.title = std::move(title);
        p.icon = std::move(icon);
        p.tooltip = std::move(tooltip);
        p.owner = "Engine";
        p.dockNextTo = std::move(nextTo);
        p.dockDir = dir;
        p.dockRatio = ratio;
        p.draw = std::move(draw);
        return p;
    };
    {
        PanelDesc viewport = panel("viewport", "Viewport", "TabViewport", "The 3D scene view.", "",
                                   Slate::DockDir::Center, 1.0f,
                                   [this](Slate::Context& c, const Rect& r,
                                          Editor::Panels::PanelContext& ctx) {
                                       m_viewportPanel.Draw(c, r, ctx);
                                   });
        viewport.closable = false;  // the dock root; asset editors tab beside it
        reg.Add(panels.Register(std::move(viewport)));
    }
    reg.Add(panels.Register(panel(
        "console", "Console", "TabOutputLog", "Project messages and engine logs.", "viewport",
        Slate::DockDir::Down, 0.28f,
        [this](Slate::Context& c, const Rect& r, Editor::Panels::PanelContext& ctx) {
            m_consolePanel.Draw(c, r, ctx);
        })));
    reg.Add(panels.Register(panel(
        "outliner", "World Outliner", "TabOutliner", "Every object in the scene.", "viewport",
        Slate::DockDir::Left, 0.2f,
        [this](Slate::Context& c, const Rect& r, Editor::Panels::PanelContext& ctx) {
            if (m_levelMode == LevelMode::Landscape) {
                m_landscapePanel.Draw(c, r, ctx);
                // One-shot panel requests (buttons pressed this frame).
                if (m_landscapePanel.ConsumeSaveMaterial()) SaveLandscapeMaterial();
                if (m_landscapePanel.ConsumeResetRamp()) m_landscapeSystem.ResetRamp();
                if (m_landscapePanel.ConsumeClearSelection()) m_landscapeSystem.ClearProxySelection();
                if (m_landscapePanel.ConsumeApplyRamp()) {
                    LandscapeBeginHeightEdit();
                    if (!m_landscapeSystem.ApplyRamp(ActiveScene(), LandscapeBrush())) {
                        LUMA_USER_WARN("Landscape", "The ramp did not touch the landscape");
                    }
                    LandscapeRecordHeightEdit("Ramp");
                }
            } else {
                m_outlinerPanel.Draw(c, r, ctx);
            }
        })));
    // The ProMesh modelling tools live in the dedicated ProMesh workspace window
    // (OpenProMeshWindow, drawTools = DrawProMeshTools). The old docked "promesh"
    // panel that anchored to the left of the World Outliner has been removed so it
    // no longer appears as a duplicate beside the Outliner when ProMesh opens.
    reg.Add(panels.Register(panel(
        "inspector", "Inspector", "TabDetails", "Components of the selected object.", "viewport",
        Slate::DockDir::Right, 0.24f,
        [this](Slate::Context& c, const Rect& r, Editor::Panels::PanelContext& ctx) {
            m_inspectorPanel.Draw(c, r, ctx);
        })));
    reg.Add(panels.Register(panel(
        "content", "Content Browser", "TabContent", "The project's assets.", "outliner",
        Slate::DockDir::Down, 0.45f,
        [this](Slate::Context& c, const Rect& r, Editor::Panels::PanelContext& ctx) {
            m_contentBrowser.Draw(c, r, ctx);
        })));
    {
        // Transaction History: the scene document's undo/redo timeline. Tabs with
        // the Inspector; closed by default (opened from the Window menu).
        PanelDesc history = panel(
            "history", "History", "TabDetails", "Undo/redo timeline for the scene.", "inspector",
            Slate::DockDir::Center, 0.24f,
            [this](Slate::Context& c, const Rect& r, Editor::Panels::PanelContext&) {
                DrawHistoryPanel(c, r);
            });
        history.openByDefault = false;
        reg.Add(panels.Register(std::move(history)));
    }
}

std::filesystem::path EditorScreen::LayoutStatePath() const {
    if (!m_project) return {};
    return m_project->RootDir() / "Saved" / "Config" / "EditorLayout.json";
}

void EditorScreen::LoadPanelLayout() {
    const std::filesystem::path path = LayoutStatePath();
    std::error_code ec;
    if (path.empty() || !std::filesystem::exists(path, ec)) return;
    std::ifstream in(path, std::ios::binary);
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::string error;
    const auto doc = ParseJson(text, &error);
    if (!doc) {
        LUMA_USER_WARN("Editor", "Ignoring the saved panel layout '{}': {}",
                       ProjectRelative(path), error);
        return;
    }
    if (const SerialValue* panels = doc->Find("panels")) m_panelHost->LoadState(*panels);
}

void EditorScreen::SavePanelLayout() {
    const std::filesystem::path path = LayoutStatePath();
    if (path.empty()) return;
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    SerialValue doc = SerialValue::MakeObject();
    doc["version"] = 1;
    doc["panels"] = m_panelHost->SaveState();
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out || !(out << WriteJson(doc, true))) {
        LUMA_USER_WARN("Editor", "Could not save the panel layout to '{}'",
                       ProjectRelative(path));
    }
}

Renderer2::DeferredSceneView EditorScreen::BuildDeferredSceneView(u32 width,
                                                                u32 height,
                                                                f32 deltaSeconds) {
    using namespace Math;
    
    PollAssetChanges(deltaSeconds);
    UpdateAnimationBlueprintPreviews(std::clamp(static_cast<f64>(deltaSeconds), 0.0, 0.25));
    // Build the RHI scene view first. Store it in a member so its instance /
    // light pointers stay valid for the lifetime of the returned view.
    m_deferredSceneSource = BuildSceneView();
    const SceneView& rhiScene = m_deferredSceneSource;
    
    // Convert to Renderer2 DeferredSceneView
    Renderer2::DeferredSceneView deferredScene;
    deferredScene.cameraPosition = Vec3(m_camTarget.x + m_camDistance * std::cos(m_camPitch) * std::sin(m_camYaw),
                                       m_camTarget.y + m_camDistance * std::sin(m_camPitch),
                                       m_camTarget.z + m_camDistance * std::cos(m_camPitch) * std::cos(m_camYaw));
    deferredScene.cameraDirection = Normalize(m_camTarget - deferredScene.cameraPosition);
    deferredScene.viewMatrix = m_view;

    const u32 vpW = width > 0 ? width : 1;
    const u32 vpH = height > 0 ? height : 1;
    deferredScene.width = vpW;
    deferredScene.height = vpH;
    // Vertical FOV is fixed; aspect comes from the live viewport rect so
    // meshes keep their proportions when the panel is resized.
    deferredScene.projectionMatrix =
        PerspectiveForViewport(m_fovY, static_cast<f32>(vpW),
                               static_cast<f32>(vpH), m_nearZ, m_farZ);
    deferredScene.viewProjectionMatrix =
        deferredScene.projectionMatrix * deferredScene.viewMatrix;
    deferredScene.fov = m_fovY;
    deferredScene.nearPlane = m_nearZ;
    deferredScene.farPlane = m_farZ;
    // Clamp so a hitch (or a long first frame) doesn't jump adaptation or time.
    deferredScene.deltaTime = std::clamp(deltaSeconds, 0.0f, 0.25f);
    m_sceneTime += deferredScene.deltaTime;
    deferredScene.time = static_cast<f32>(m_sceneTime);
    
    // Set pointers to RHI scene data
    deferredScene.sceneData = &rhiScene;
    deferredScene.lightingParams = &rhiScene.lighting;

    // During Play, render through the scene's game camera so the viewport shows
    // the actual game view (the editor fly camera returns on Stop). The camera
    // transform animates as gameplay moves it.
    if (m_runner.PlayScene() && m_viewGameCamera) {
        ApplyGameCameraView(deferredScene, vpW, vpH);
    }

    return deferredScene;
}

bool EditorScreen::ApplyGameCameraView(Renderer2::DeferredSceneView& view, u32 width,
                                       u32 height) {
    using namespace Math;
    Scene* scene = m_runner.PlayScene();
    if (scene == nullptr) return false;
    auto& reg = scene->Registry();

    // The primary camera (first flagged `primary`, else the first camera).
    Entity camera = kNullEntity;
    for (Entity e : reg.view<const CameraComponent, const TransformComponent>()) {
        if (reg.get<const CameraComponent>(e).primary) {
            camera = e;
            break;
        }
        if (camera == kNullEntity) camera = e;
    }
    if (camera == kNullEntity) {
        if (!m_warnedNoGameCamera) {
            LUMA_USER_WARN("Scene",
                           "Play has no camera to view through; showing the editor "
                           "camera. Add a Camera to the scene for the game view.");
            m_warnedNoGameCamera = true;
        }
        return false;
    }

    const auto& tf = reg.get<const TransformComponent>(camera);
    const auto& cam = reg.get<const CameraComponent>(camera);
    const u32 vpW = width > 0 ? width : 1;
    const u32 vpH = height > 0 ? height : 1;
    const f32 aspect = static_cast<f32>(vpW) / static_cast<f32>(vpH);
    const Mat4 world = tf.Matrix();
    const Mat4 viewMatrix = Inverse(world);

    view.cameraPosition = tf.position;
    view.cameraDirection = Normalize(Vec3(-world.m[8], -world.m[9], -world.m[10]));
    view.viewMatrix = viewMatrix;
    view.projectionMatrix = cam.ProjectionMatrix(aspect);
    view.viewProjectionMatrix = view.projectionMatrix * viewMatrix;
    view.fov = Radians(cam.fovYDegrees);
    view.nearPlane = cam.nearZ;
    view.farPlane = cam.farZ;

    // A game view hides editor-only decoration: the grid and the camera gizmo
    // meshes (appended after the real scene instances).
    m_deferredSceneSource.instanceCount = m_sceneInstanceCount;
    m_deferredSceneSource.grid.enabled = false;
    return true;
}

void EditorScreen::EnsureCameraModel() {
    if (m_cameraModelLoaded || !m_renderer) return;
    SceneRenderer* sr = m_renderer->GetSceneRenderer();
    if (!sr) return;  // renderer not ready yet; retry next frame
    m_cameraModelLoaded = true;

    // Content/Editor sits above Fonts/<family>/<file> (staged next to the exe);
    // the camera model lives in Content/Editor/Meshes/SM_Camera.lmesh.
    std::error_code ec;
    std::filesystem::path editorRoot =
        std::filesystem::path(m_uiFontPath).parent_path().parent_path().parent_path();
    std::filesystem::path meshPath = editorRoot / "Meshes" / "SM_Camera.lmesh";
    if (!std::filesystem::exists(meshPath, ec)) meshPath = "Content/Editor/Meshes/SM_Camera.lmesh";

    std::optional<LumaMeshData> lmd = LumaMeshIO::ReadMesh(meshPath);
    if (!lmd) {
        LUMA_LOG_WARN("Editor", "Camera model not found at {}", meshPath.string());
        return;
    }
    MeshData md = ConvertLumaMesh(*lmd);
    m_cameraModelMesh = sr->UploadMesh(0xCA3E4D0D0EULL, md);

    // Each section's material name is an "rrggbb" base colour (baked per colour
    // bucket). Parse them so AppendCameraModels can assign flat materials.
    m_cameraModelSections = static_cast<u32>(md.sections.size());
    m_cameraModelColors.clear();
    for (const MeshSection& s : md.sections) {
        Math::Vec3 c{0.3f, 0.3f, 0.3f};
        if (s.materialName.size() == 6) {
            auto hx = [&](usize i) {
                return static_cast<f32>(std::stoi(s.materialName.substr(i, 2), nullptr, 16)) / 255.0f;
            };
            c = {hx(0), hx(2), hx(4)};
        }
        m_cameraModelColors.push_back(c);
    }
}

void EditorScreen::AppendCameraModels() {
    if (m_runner.PlayScene()) return;  // hidden in game / during play
    EnsureCameraModel();
    if (m_cameraModelMesh == kInvalidHandle) return;
    SceneRenderer* sr = m_renderer ? m_renderer->GetSceneRenderer() : nullptr;
    // Resolve the per-section flat materials once (cached by colour thereafter).
    std::array<MaterialHandle, kMaxSectionMaterials> mats{};
    const u32 slots = std::min(m_cameraModelSections, kMaxSectionMaterials);
    for (u32 s = 0; s < slots; ++s) {
        mats[s] = (sr && m_materials)
                      ? m_bridge.EnsureFlatMaterial(*sr, *m_materials, m_cameraModelColors[s])
                      : kDefaultMaterialHandle;
    }
    auto& reg = ActiveScene().Registry();
    // The source model is ~0.8 m; shrink it to a gizmo-sized object so it
    // doesn't dwarf scene geometry. Scale is applied in the camera's local
    // space (prepended) so it shrinks about the camera origin.
    constexpr f32 kModelScale = 0.25f;
    Math::Mat4 scale = Math::Mat4::Identity();
    scale.m[0] = scale.m[5] = scale.m[10] = kModelScale;
    auto view = reg.view<const TransformComponent, const CameraComponent>();
    for (Entity e : view) {
        if (reg.all_of<EditorHiddenComponent>(e)) continue;
        SceneInstance inst;
        inst.model = reg.get<const TransformComponent>(e).Matrix() * scale;
        inst.mesh = m_cameraModelMesh;
        inst.sectionCount = m_cameraModelSections;
        for (u32 s = 0; s < slots; ++s) inst.sectionMaterials[s] = mats[s];
        inst.selected = std::find(m_selection.begin(), m_selection.end(), e) != m_selection.end();
        m_instances.push_back(inst);
    }
}

bool EditorScreen::BuildCameraPreviewView(Renderer2::DeferredSceneView& out, u32 width,
                                          u32 height, std::string* name) {
    return m_windows.HomeActive() &&
           BuildSceneCameraPreviewView(m_selected, out, width, height, name);
}

CanvasEditor::CanvasEditor* EditorScreen::VisibleCanvasEditor() {
    auto find = [&](const std::string& id) -> CanvasEditor::CanvasEditor* {
        if (!id.starts_with("canvas:")) return nullptr;
        for (const auto& editor : m_canvasEditors)
            if (editor->AssetPath().generic_string() == id.substr(7)) return editor.get();
        return nullptr;
    };
    const auto windows = m_windows.Ids();
    for (auto it = windows.rbegin(); it != windows.rend(); ++it)
        if (m_windows.State(*it) == Editor::AssetWindowState::Floating)
            if (auto* editor = find(*it); editor && editor->WantsCamera()) return editor;
    return find(m_windows.ActiveTab());
}

bool EditorScreen::BuildCanvasCameraPreviewView(Renderer2::DeferredSceneView& out,
                                                u32 width, u32 height, std::string* name) {
    auto* editor = VisibleCanvasEditor();
    if (!editor || !editor->WantsCamera()) return false;
    Entity camera = kNullEntity;
    if (const auto selected = editor->ChosenCamera()) camera = static_cast<Entity>(*selected);
    else {
        const auto view = ActiveScene().Registry().view<const CameraComponent, const TransformComponent>();
        for (const Entity entity : view) {
            if (camera == kNullEntity) camera = entity;
            if (view.get<const CameraComponent>(entity).primary) { camera = entity; break; }
        }
    }
    return BuildSceneCameraPreviewView(camera, out, width, height, name);
}

void EditorScreen::SetCanvasCameraPreview(TextureHandle texture, std::string name, f32 aspect) {
    auto* visible = VisibleCanvasEditor();
    for (const auto& editor : m_canvasEditors)
        editor->SetCameraPreview(editor.get() == visible ? texture : 0,
                                 editor.get() == visible ? name : std::string{}, aspect);
}

bool EditorScreen::BuildSceneCameraPreviewView(Entity camera, Renderer2::DeferredSceneView& out,
                                               u32 width, u32 height, std::string* name) {
    using namespace Math;
    if (!ActiveScene().IsValid(camera)) return false;
    auto& reg = ActiveScene().Registry();
    if (!reg.all_of<TransformComponent, CameraComponent>(camera)) return false;

    const auto& tf = reg.get<TransformComponent>(camera);
    const auto& cam = reg.get<CameraComponent>(camera);

    // Reuse this frame's scene content, but strip the editor grid and overlay/
    // debug lines so the preview reads like the game view. The shallow copy
    // keeps the instance/light pointers (EditorScreen members, valid this frame).
    m_cameraPreviewSceneSource = m_deferredSceneSource;
    // Drop the editor camera models (appended after the real instances) so a
    // camera never sees its own or other cameras' gizmo meshes.
    m_cameraPreviewInstances.assign(m_instances.begin(), m_instances.begin() + m_sceneInstanceCount);
    for (auto& instance : m_cameraPreviewInstances) instance.selected = false;
    m_cameraPreviewSceneSource.instances = m_cameraPreviewInstances.data();
    m_cameraPreviewSceneSource.instanceCount = m_sceneInstanceCount;
    m_cameraPreviewSceneSource.grid.enabled = false;
    m_cameraPreviewSceneSource.overlayLines = nullptr;
    m_cameraPreviewSceneSource.overlayLineVertexCount = 0;
    m_cameraPreviewSceneSource.lines = nullptr;
    m_cameraPreviewSceneSource.lineVertexCount = 0;

    const u32 vpW = width > 0 ? width : 1;
    const u32 vpH = height > 0 ? height : 1;
    const f32 aspect = static_cast<f32>(vpW) / static_cast<f32>(vpH);
    const Mat4 world = tf.Matrix();
    const Mat4 view = Inverse(world);

    out.cameraPosition = tf.position;
    out.cameraDirection = Normalize(Vec3(-world.m[8], -world.m[9], -world.m[10]));
    out.viewMatrix = view;
    out.projectionMatrix = cam.ProjectionMatrix(aspect);
    out.viewProjectionMatrix = out.projectionMatrix * view;
    out.width = vpW;
    out.height = vpH;
    out.fov = Radians(cam.fovYDegrees);
    out.nearPlane = cam.nearZ;
    out.farPlane = cam.farZ;
    // Same clock as the level viewport (it advanced it this frame), so animated
    // materials move in step in the camera preview.
    out.time = static_cast<f32>(m_sceneTime);
    out.deltaTime = 0.0f;
    out.sceneData = &m_cameraPreviewSceneSource;
    out.lightingParams = &m_cameraPreviewSceneSource.lighting;

    if (name != nullptr) {
        *name = reg.all_of<NameComponent>(camera)
                    ? reg.get<NameComponent>(camera).name
                    : std::string("Camera");
    }
    return true;
}

namespace {

std::string FamilyLabel(std::string_view name) {
    if (name.find("Model") != std::string_view::npos) return "Models";
    if (name.find("Image") != std::string_view::npos) return "Images";
    if (name.find("Audio") != std::string_view::npos) return "Audio";
    return std::string(name);
}

std::vector<char> ImportFileFilter(const Import::TranslatorRegistry& registry) {
    std::vector<std::pair<std::string, std::string>> families;
    std::string all;
    for (const std::string& ext : registry.SupportedExtensions()) {
        const Import::ITranslator* translator = registry.Find(std::filesystem::path("import").concat(ext));
        const std::string label = FamilyLabel(translator != nullptr ? translator->Name() : "Other");
        const std::string pattern = "*" + ext;
        if (!all.empty()) all += ";";
        all += pattern;
        auto it = std::find_if(families.begin(), families.end(),
                               [&](const auto& family) { return family.first == label; });
        if (it == families.end()) families.push_back({label, pattern});
        else {
            it->second += ";";
            it->second += pattern;
        }
    }
    std::vector<char> filter;
    auto append = [&](const std::string& text) {
        filter.insert(filter.end(), text.begin(), text.end());
        filter.push_back('\0');
    };
    append("All Supported");
    append(all);
    for (const auto& family : families) {
        append(family.first);
        append(family.second);
    }
    filter.push_back('\0');
    return filter;
}

void CollectImportFiles(const std::filesystem::path& path, const Import::TranslatorRegistry& registry,
                        std::vector<std::filesystem::path>& out) {
    std::error_code error;
    if (std::filesystem::is_directory(path, error)) {
        for (std::filesystem::recursive_directory_iterator it(path, error), end; it != end && !error; it.increment(error)) {
            if (!it->is_regular_file(error)) continue;
            CollectImportFiles(it->path(), registry, out);
        }
        return;
    }
    if (!std::filesystem::is_regular_file(path, error)) return;
    if (registry.Find(path) != nullptr) out.push_back(path);
    else LUMA_USER_WARN("Import", "'{}' is not a supported import format", path.filename().string());
}

}  // namespace

void EditorScreen::HandleInputEvent(Luma::Event& event) {
    const std::vector<std::string> windows = m_windows.Ids();
    for (const auto& editor : m_inputEditors) {
        const std::string id = "input:" + editor->AssetPath().generic_string();
        const bool activeDocked = m_windows.ActiveTab() == id;
        const bool focusedFloating = m_windows.State(id) == Editor::AssetWindowState::Floating &&
            !windows.empty() && windows.back() == id;
        if (activeDocked || focusedFloating) editor->OnInputEvent(event);
    }
}

void EditorScreen::HandleDroppedFiles(const std::vector<std::filesystem::path>& files) {
    if (files.empty() || !m_project) return;
    std::filesystem::path target = m_contentBrowser.ImportDropFolder();
    if (target.empty()) target = m_contentBrowser.CurrentFolder();
    if (target.empty()) target = m_project->AssetsDir();
    auto& registry = Import::Translators();
    std::vector<std::filesystem::path> supported;
    for (const std::filesystem::path& file : files) CollectImportFiles(file, registry, supported);
    OpenImport(supported, target, false);
}

void EditorScreen::ImportAssetsInto(const std::filesystem::path& folder) {
    if (!m_project) return;
    std::filesystem::path target = folder.empty() ? m_project->AssetsDir() : folder;
    auto& registry = Import::Translators();
    const std::vector<char> filter = ImportFileFilter(registry);
    std::vector<std::filesystem::path> picked;
#ifdef _WIN32
    {
        char buffer[16384] = {0};
        OPENFILENAMEA ofn{};
        ofn.lStructSize = sizeof(ofn);
        ofn.lpstrFilter = filter.data();
        ofn.lpstrFile = buffer;
        ofn.nMaxFile = static_cast<DWORD>(sizeof(buffer));
        ofn.Flags = OFN_ALLOWMULTISELECT | OFN_EXPLORER | OFN_FILEMUSTEXIST;
        ofn.lpstrTitle = "Import Assets";
        if (GetOpenFileNameA(&ofn)) {
            const char* p = buffer;
            std::string first(p);
            p += first.size() + 1;
            if (*p == '\0') picked.push_back(first);
            else {
                const std::filesystem::path dir(first);
                while (*p != '\0') {
                    picked.push_back(dir / p);
                    p += std::strlen(p) + 1;
                }
            }
        }
    }
#endif
    std::vector<std::filesystem::path> supported;
    for (const std::filesystem::path& file : picked) CollectImportFiles(file, registry, supported);
    OpenImport(supported, target, false);
}

struct EditorScreen::PendingTranslate {
    std::unique_ptr<Import::ImportSession> session;
    std::string error;
    std::filesystem::path folder;
    bool reimport = false;
    std::atomic<bool> done{false};
    Tasks::TaskToken token;
};

void EditorScreen::SetBackgroundServices(Jobs::JobSystem* jobs, Tasks::TaskManager* tasks) {
    m_jobs = jobs;
    m_tasks = tasks;
    m_sourceWatch = std::make_unique<Import::SourceWatch>(jobs, tasks);
    // Mesh LODs for the level viewport, built in the background and cached
    // per project (derived data; safe to delete).
    if (m_project) m_bridge.EnableMeshLods(jobs, m_project->RootDir() / "Intermediate" / "MeshLods");
}

void EditorScreen::BeginTranslate(std::string title, std::filesystem::path folder, bool reimport,
                                  std::function<std::unique_ptr<Import::ImportSession>(std::string*)> work) {
    if (m_translate) {
        LUMA_USER_WARN("Import", "Still reading the previous files; try again when it finishes");
        return;
    }
    if (m_importSession && m_importSession->Running()) {
        LUMA_USER_WARN("Import", "An import is already running");
        return;
    }
    auto pending = std::make_shared<PendingTranslate>();
    pending->folder = std::move(folder);
    pending->reimport = reimport;
    if (m_jobs == nullptr) {
        pending->session = work(&pending->error);
        pending->done = true;
        m_translate = std::move(pending);
        PollTranslate();
        return;
    }
    if (m_tasks != nullptr) {
        Tasks::TaskDesc desc;
        desc.title = std::move(title);
        desc.category = "Import";
        pending->token = m_tasks->Begin(std::move(desc));
    }
    Jobs::JobDesc desc;
    desc.name = "Import: read source";
    desc.priority = Jobs::Priority::High;
    m_jobs->Schedule(std::move(desc), [pending, work = std::move(work)] {
        try {
            pending->session = work(&pending->error);
        } catch (const std::exception& e) {
            pending->session.reset();
            pending->error = e.what();
        }
        pending->done = true;
    });
    m_translate = std::move(pending);
}

void EditorScreen::PollTranslate() {
    if (!m_translate || !m_translate->done) return;
    std::shared_ptr<PendingTranslate> pending = std::move(m_translate);
    if (!pending->session) {
        const std::string message = pending->error.empty() ? "Could not read the selected files" : pending->error;
        if (pending->token.IsValid()) pending->token.Fail(message);
        LUMA_USER_ERROR("Import", "{}", message);
        return;
    }
    if (pending->token.IsValid()) pending->token.Complete();
    if (!m_project) return;  // project closed while reading
    FinishOpenImport(std::move(pending->session), pending->folder, pending->reimport);
}

void EditorScreen::OpenImport(const std::vector<std::filesystem::path>& files,
                              const std::filesystem::path& folder, bool reimport) {
    if (!m_project || files.empty()) return;
    std::string title = files.size() == 1 ? "Reading " + files.front().filename().string()
                                          : "Reading " + std::to_string(files.size()) + " files";
    BeginTranslate(std::move(title), folder, reimport, [files](std::string* err) {
        auto session = std::make_unique<Import::ImportSession>();
        if (!session->Translate(files, err)) return std::unique_ptr<Import::ImportSession>{};
        return session;
    });
}

void EditorScreen::FinishOpenImport(std::unique_ptr<Import::ImportSession> session,
                                    const std::filesystem::path& folder, bool reimport) {
    m_importDest = folder.empty() ? m_project->AssetsDir() : folder;
    std::error_code io;
    std::filesystem::create_directories(m_importDest, io);
    if (auto virtualPath = m_assetPaths.ToVirtual(m_importDest)) m_importVirtual = *virtualPath;
    else m_importVirtual = "/Game";
    // A reimport keeps the settings recorded in the .meta (presets would
    // overwrite them) and replaces the existing assets.
    const SerialValue restored = reimport ? session->Settings().ToJson() : SerialValue{};
    m_importSession = std::move(session);
    std::vector<Editor::Panels::ImportDialog::SkeletonAssetOption> skeletonOptions;
    std::unordered_map<std::string, size_t> skeletonOptionByPath;
    for (const AssetData* asset : m_assetRegistry.FilterByType(AssetType::Skeleton)) {
        if (!asset) continue;
        if (const auto path = m_assetPaths.ToVirtual(asset->packagePath)) {
            skeletonOptionByPath.emplace(*path, skeletonOptions.size());
            skeletonOptions.push_back({asset->assetName + " [" +
                                           asset->packagePath.parent_path().filename().string() + "]",
                                       *path,
                                       {}});
        }
    }
    // Let users choose a rig through a familiar character mesh, but always store
    // the referenced .lskeleton path expected by the animation importer.
    for (const AssetData* mesh : m_assetRegistry.FilterByType(AssetType::SkeletalMesh)) {
        if (!mesh) continue;
        const auto skinned = LumaSkinnedMeshIO::ReadSkinnedMesh(mesh->packagePath);
        if (!skinned) continue;
        const AssetData* skeleton = m_assetRegistry.LookupByMetadataGuid(skinned->skin.skeletonAsset);
        if (!skeleton) skeleton = m_assetRegistry.Lookup(skinned->skin.skeletonAsset);
        if (!skeleton || skeleton->type != AssetType::Skeleton) continue;
        const auto skeletonPath = m_assetPaths.ToVirtual(skeleton->packagePath);
        if (!skeletonPath) continue;
        const auto option = skeletonOptionByPath.find(*skeletonPath);
        if (option == skeletonOptionByPath.end()) continue;
        auto& aliases = skeletonOptions[option->second].aliases;
        aliases.push_back(mesh->packagePath.string());
        aliases.push_back(mesh->packagePath.generic_string());
        if (const auto meshVirtualPath = m_assetPaths.ToVirtual(mesh->packagePath))
            aliases.push_back(*meshVirtualPath);
    }
    std::sort(skeletonOptions.begin(), skeletonOptions.end(), [](const auto& a, const auto& b) {
        return a.label == b.label ? a.path < b.path : a.label < b.label;
    });
    m_importDialog.SetSkeletonAssets(std::move(skeletonOptions));
    m_importDialog.Open(m_importSession.get(), m_importDest, m_importVirtual, reimport);
    m_importDialog.LoadPresets(m_project->ConfigDir());
    if (reimport) {
        m_importSession->Settings().FromJson(restored);
        m_importSession->Settings().Common().Set("conflict", std::string("Overwrite"));
    }
}

void EditorScreen::ReimportAsset(const std::filesystem::path& asset) {
    if (!m_project) return;
    // Source relocation: when the recorded source has moved or been deleted, let
    // the user locate a replacement (same format) so the asset keeps its GUID and
    // references. An empty override reimports from the recorded source as usual.
    std::filesystem::path overrideSource;
    if (const auto meta = Import::ReadMetadata(asset)) {
        std::error_code io;
        if (!meta->sourceFile.empty() && !std::filesystem::exists(meta->sourceFile, io)) {
            const std::string ext = std::filesystem::path(meta->sourceFile).extension().string();
#ifdef _WIN32
            char buffer[2048] = {0};
            // OPENFILENAME filter: null-separated pairs, double-null terminated.
            std::string filter;
            filter += "Original format (*" + ext + ")";
            filter.push_back('\0');
            filter += "*" + ext;
            filter.push_back('\0');
            filter += "All Files (*.*)";
            filter.push_back('\0');
            filter += "*.*";
            filter.push_back('\0');
            filter.push_back('\0');
            OPENFILENAMEA ofn{};
            ofn.lStructSize = sizeof(ofn);
            ofn.lpstrFilter = filter.c_str();
            ofn.lpstrFile = buffer;
            ofn.nMaxFile = static_cast<DWORD>(sizeof(buffer));
            ofn.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST;
            const std::string title = "Locate source for " + asset.filename().string();
            ofn.lpstrTitle = title.c_str();
            if (GetOpenFileNameA(&ofn)) {
                overrideSource = std::filesystem::path(buffer);
            } else {
                LUMA_USER_WARN("Import", "Reimport of '{}' cancelled: source not located",
                               asset.filename().string());
                return;
            }
#else
            LUMA_USER_ERROR("Import", "Source for '{}' is missing and cannot be located on this "
                                      "platform", asset.filename().string());
            return;
#endif
        }
    }
    BeginTranslate("Reading source of " + asset.filename().string(), asset.parent_path(), true,
                   [asset, overrideSource](std::string* err) {
                       return Import::ImportSession::ForReimport(asset, err, overrideSource);
                   });
}

void EditorScreen::OnImportDialog(Editor::Panels::ImportDialog::Action action) {
    if (!m_importSession || action == Editor::Panels::ImportDialog::Action::None) return;
    if (action == Editor::Panels::ImportDialog::Action::Cancel) {
        m_importSession.reset();
        m_importActive = false;
        return;
    }
    Import::FactoryContext context{m_importSession->Scene(), m_importSession->Settings(), m_materials.get(),
                                   m_assetPaths, {}};
    const Import::ImportPlan plan = m_importSession->Plan(m_importDest);
    m_importSession->Start(plan, context);
    m_importActive = true;
    // Progress and Cancel live in the Background Tasks indicator / panel,
    // like every other long-running editor job.
    if (m_tasks != nullptr) {
        Tasks::TaskDesc desc;
        desc.title = "Importing into " + m_importVirtual;
        desc.unit = "assets";
        desc.total = plan.requests.size();
        desc.cancellable = true;
        desc.category = "Import";
        m_importTotal = plan.requests.size();
        m_importTask = m_tasks->Begin(std::move(desc));
    }
}

void EditorScreen::PollImport() {
    if (!m_importSession || !m_importActive) return;
    if (m_importSession->Running()) {
        if (m_importTask.IsValid()) {
            if (m_importTask.CancelRequested()) m_importSession->Cancel();
            // "37 / 120 assets" in the indicator, same as other counted tasks.
            const f64 total = static_cast<f64>(m_importTask.IsValid() ? m_importTotal : 0);
            m_importTask.SetDone(static_cast<u64>(std::lround(total * m_importSession->Progress())));
        }
        return;
    }
    const auto result = m_importSession->TakeResult();
    m_importActive = false;
    if (m_importTask.IsValid()) {
        // Complete() reports Cancelled when Cancel was pressed in the panel.
        if (result && result->failed > 0 && !m_importTask.CancelRequested()) {
            m_importTask.Fail(std::to_string(result->failed) + " assets failed (see the Console)");
        } else {
            m_importTask.Complete();
        }
        m_importTask = Tasks::TaskToken{};
    }
    if (!result) {
        m_importSession.reset();
        return;
    }
    m_assetRegistry.Scan();
    if (m_sourceWatch) m_sourceWatch->InvalidateAll();
    if (std::any_of(result->files.begin(), result->files.end(), [](const auto& file) {
            return file.extension() == ".lskmesh" || file.extension() == ".lskeleton";
        })) {
        m_skeletonPreviewMeshIndexBuilt = false;
        m_skeletonPreviewMeshesByAsset.clear();
    }
    for (const std::filesystem::path& file : result->files) {
        const AssetData* data = m_assetRegistry.LookupByPath(file);
        const AssetId id = data != nullptr ? data->id : MakeAssetIdFromKey(file.string());
        ThumbnailManager::Get().DirtyThumbnail(id);
        m_contentBrowser.InvalidateThumbnail(id);
        if (file.extension() == ".lskmesh") {
            const auto skinned = LumaSkinnedMeshIO::ReadSkinnedMesh(file);
            const AssetData* skeleton = skinned ? m_assetRegistry.Lookup(skinned->skin.skeletonAsset) : nullptr;
            if (skeleton) {
                ThumbnailManager::Get().DirtyThumbnail(skeleton->id);
                m_contentBrowser.InvalidateThumbnail(skeleton->id);
            }
        }
    }
    const u32 imported = result->created + result->overwritten;
    LUMA_USER_INFO("Import", "Imported {} assets into {} ({} skipped, {} failed, {} warnings)", imported,
                   m_importVirtual, result->skipped, result->failed, result->warnings.size());
    for (const std::string& message : result->warnings) LUMA_USER_WARN("Import", "{}", message);
    for (const std::string& message : result->messages) LUMA_USER_ERROR("Import", "{}", message);
    m_importSession.reset();
}

bool EditorScreen::SettingsOpen(SettingsKind kind) const {
    return kind == SettingsKind::Project ? m_projectSettings.IsOpen() : m_preferencesOpen;
}

void EditorScreen::CloseSettings(SettingsKind kind) {
    if (kind == SettingsKind::Project) m_projectSettings.Close();
    else {
        m_preferences.SaveChanges();
        m_preferencesOpen = false;
    }
}

void EditorScreen::DrawSettings(SettingsKind kind, Slate::Context& ui, f32 width, f32 height) {
    if (kind == SettingsKind::Project) m_projectSettings.Draw(ui, width, height);
    else {
        m_preferencesOpen = m_preferences.Draw(ui, width, height);
        if (!ui.isMouseDown(0) || !m_preferencesOpen) m_preferences.SaveChanges();
    }
}

void EditorScreen::Draw(Slate::Context& ui, f32 width, f32 height) {
    ui.drawList().SetAntiAliased(true);       // smooth (anti-aliased) edges across the editor UI
    m_uiFontPath = ui.theme().type.uiRegular;  // the material editors load extra sizes of it
    PollTranslate();
    PollImport();
    if (m_sourceWatch) m_sourceWatch->Update();

    // Free editors closed last frame now, at the frame's start before anything
    // draws (ids: "mated:" / "instance:" / "material:" / "labg:" / "canvas:" +
    // path). Deferring a frame matters for a floating editor closed by its own
    // title-bar X: its window and preview were drawn into last frame's list, so
    // freeing its GPU snapshot here -- not mid-frame right after DrawFloating --
    // keeps that list from referencing a destroyed texture (a close-time crash).
    for (const std::string& key : m_editorsToDelete) {
        const auto colon = key.find(':');
        const std::string kind = key.substr(0, colon), path = key.substr(colon + 1);
        auto same = [&](const auto& e) { return e->AssetPath() == path; };
        if (kind == "mated") std::erase_if(m_materialEditors, same);
        if (kind == "material") std::erase_if(m_graphEditors, same);
        if (kind == "instance") std::erase_if(m_instanceEditors, same);
        if (kind == "labg") std::erase_if(m_animationBlueprintEditors, same);
        if (kind == "input") {
            std::erase_if(m_inputEditors, [&](const auto& editor) {
                return editor->AssetPath().generic_string() == path;
            });
        }
        if (kind == "canvas") {
            std::erase_if(m_canvasEditors, [&](const auto& editor) {
                return editor->AssetPath().generic_string() == path;
            });
        }
        if (kind == "lumex") {
            std::erase_if(m_lumexEditors, [&](const auto& editor) {
                return editor->AssetPath().generic_string() == path;
            });
        }
        if (kind == "mixer") {
            std::erase_if(m_mixerEditors, [&](const auto& editor) {
                return editor->AssetPath().generic_string() == path;
            });
        }
    }
    m_editorsToDelete.clear();

    Slate::Theme& t = ui.theme();
    if (!m_layoutBuilt) {
        m_panelHost->BuildLayout();
        m_layoutBuilt = true;
    }
    ui.Panel({0, 0, width, height}, t.windowBg);

    Rect menu{0, 0, width, 32};
    ui.GradientRect(menu, t.surface2, t.surface1);
    ui.Panel({0, 31, width, 1}, t.separator);

    ui.LogoMark({20, 16}, 12.0f);
    f32 mx = 42.0f;

    // Main menu bar (Unreal-style): every registered menu with entries, in
    // order; each title drops a Slate menu built from the menu registry.
    std::vector<const Editor::MenuDesc*> barMenus;
    for (const Editor::MenuDesc* m : Editor::Menus().Menus()) {
        if (Editor::Menus().HasEntries(m->id)) barMenus.push_back(m);
    }
    const int menuCount = static_cast<int>(barMenus.size());
    std::vector<u64> ids(barMenus.size());
    std::vector<Rect> rects(barMenus.size());
    int openIndex = -1;
    for (int i = 0; i < menuCount; ++i) {
        f32 w = ui.uiFont().Measure(barMenus[i]->label).x + 22.0f;
        ids[i] = Slate::Context::ID("menubar." + barMenus[i]->id) ^ 0x4D454E55ull;
        rects[i] = {mx, 4, w, 24};
        if (ui.IsMenuOpen(ids[i])) openIndex = i;
        mx += w + 2.0f;
    }
    // While one bar menu is open, hovering another title switches to it
    // (the bar reads the raw pointer: widgets are input-blocked by the menu).
    if (openIndex >= 0) {
        for (int i = 0; i < menuCount; ++i) {
            if (i != openIndex && rects[i].Contains(ui.rawMouse())) {
                const Rect& r = rects[i];
                ui.OpenMenuBelow(ids[i], {r.x, r.y, r.w, r.h + 2.0f},
                                 Editor::Menus().Build(barMenus[i]->id));
                openIndex = i;
                break;
            }
        }
    }
    for (int i = 0; i < menuCount; ++i) {
        const Rect& r = rects[i];
        if (ui.MenuButton(ids[i], r, barMenus[i]->label)) {
            ui.OpenMenuBelow(ids[i], {r.x, r.y, r.w, r.h + 2.0f},
                             Editor::Menus().Build(barMenus[i]->id));
        }
        if (i == openIndex) {
            ui.drawList().AddRectFilledRounded(r, t.menu.hoverFill, t.radius.sm);
            ui.LabelIn(r, barMenus[i]->label, t.text, Slate::Align::Center);
        }
    }

    std::string projName = m_project ? m_project->Name() : "(no project)";
    f32 nameW = ui.uiFont().Measure(projName).x;
    // [dot][name] pill: 24px lead-in for the dot, 12px trailing padding.
    f32 pillW = nameW + 36.0f;
    Rect pill{width - pillW - 10.0f, 5, pillW, 22};
    ui.PanelRoundedBordered(pill, t.surface1, t.outline,
                            t.radius.pill, t.border.hairline);
    ui.PanelRounded({pill.x + 11.0f, pill.y + 7.0f, 7.0f, 7.0f}, t.accent, 3.5f);
    // Heading insets its text by space.lg, so start the rect that much
    // earlier and give it room for the whole name.
    ui.Heading({pill.x + 24.0f - t.space.lg, pill.y, nameW + t.space.lg * 2.0f, pill.h},
               projName, t.text);

    // Window row (asset editor windows dock here; Home = the level editor).
    constexpr f32 kRowH = Editor::AssetWindowManager::kRowH;
    constexpr f32 kStatusBarH = 24.0f;
    const Rect windowRow{0, 32, width, kRowH};
    const f32 top = windowRow.Bottom();  // toolbar starts under the row
    m_windowWorkArea = {0, top, width, height - top - kStatusBarH};
    m_windows.DrawRow(ui, windowRow);
    // A floating window over the editor below it owns the pointer.
    const Slate::Vec2 realMouse = ui.mouse();
    const bool covered = m_windows.CapturesPointer(realMouse);
    const bool suspendedHomeInput = covered && ui.SuspendInput();
    const bool home = !m_windows.DrawDocked(ui, m_windowWorkArea);
    if (home) {
    Rect toolbar{0, top, width, 36};
    ui.GradientRect(toolbar, t.surface1, t.surface0);
    ui.Panel({0, top + 35.0f, width, 1}, t.separator);
    // Left side of the main toolbar: Save (Ctrl+S), like Unreal's toolbar.
    if (m_icons.save) {
        const Rect saveR{10, top + 3.0f, 30, 28};
        if (ui.IconButton(Slate::Context::ID("toolbar.save"), saveR, m_icons.save)) {
            SaveScene();
        }
        ui.Tooltip(Slate::Context::ID("tip.save"), saveR,
                   "Save Scene (Ctrl+S)\nWrite the open scene to disk.");
    }
    const Rect generateNavigationR{48.0f, top + 4.0f, 142.0f, 27.0f};
    if (ui.Button(Slate::Context::ID("toolbar.generateNavigation"), generateNavigationR,
                  "Generate Navigation")) {
        GenerateNavigation();
    }
    ui.Tooltip(Slate::Context::ID("tip.generateNavigation"), generateNavigationR,
               "Generate Navigation\nBuild the current scene's navigation preview and show it in the viewport.");
    const Rect modeR{198.0f, top + 4.0f, 154.0f, 27.0f};
    const u64 modeId = Slate::Context::ID("toolbar.levelmode");
    const char* modeLabel = m_levelMode == LevelMode::Landscape ? "Landscape Mode" : "Selection Mode";
    const bool modeOpen = ui.IsMenuOpen(modeId);
    const Slate::Icon modeIcon =
        m_levelMode == LevelMode::Landscape ? Slate::Icon::Plane : Slate::Icon::UseSelected;
    if (ui.IconTextButton(modeId, modeR, modeIcon, modeLabel, t.textDim, modeOpen, 15.0f)) {
        Slate::MenuBuilder modeMenu;
        modeMenu.BeginSection("Editor Mode");
        Slate::MenuEntryOptions selection;
        selection.checked = m_levelMode == LevelMode::Selection;
        selection.shortcut = "Shift+1";
        modeMenu.AddEntry("Selection", Slate::Icon::UseSelected,
                          [this] { SetLevelMode(LevelMode::Selection); }, selection);
        Slate::MenuEntryOptions landscape;
        landscape.checked = m_levelMode == LevelMode::Landscape;
        landscape.shortcut = "Shift+2";
        modeMenu.AddEntry("Landscape", Slate::Icon::Plane,
                          [this] { SetLevelMode(LevelMode::Landscape); }, landscape);
        modeMenu.EndSection();
        // ProMesh is no longer in the mode dropdown: it ships as a plugin (off by
        // default) and, when enabled, appears under the Tools menu instead.
        Slate::MenuOptions options;
        options.minWidth = 220.0f;
        ui.OpenMenuBelow(modeId, modeR, modeMenu.Build(), options);
    }
    Slate::DrawIcon(ui, {modeR.Right() - 20.0f, modeR.y + 7.0f, 13.0f, 13.0f},
                    modeOpen ? Slate::Icon::ChevronUp : Slate::Icon::ChevronDown, t.textDim);
    ui.Tooltip(Slate::Context::ID("tip.levelmode"), modeR,
               "Switch between actor selection and terrain editing.");
    const Rect playR{width / 2 - 46, top + 3.0f, 30, 28};
    const Rect pauseR{width / 2 - 14, top + 3.0f, 30, 28};
    const Rect stopR{width / 2 + 18, top + 3.0f, 30, 28};
    if (ui.IconButton(Slate::Context::ID("play"), playR, m_iconPlay)) BeginPlay();
    if (ui.IconButton(Slate::Context::ID("pause"), pauseR, m_iconPause)) m_runner.SetPaused(!m_runner.Paused());
    if (ui.IconButton(Slate::Context::ID("stop"), stopR, m_iconStop)) StopPlay();
    ui.Tooltip(Slate::Context::ID("tip.play"), playR, "Play in Editor");
    ui.Tooltip(Slate::Context::ID("tip.pause"), pauseR, m_runner.Paused() ? "Resume" : "Pause");
    ui.Tooltip(Slate::Context::ID("tip.stop"), stopR, "Stop and restore the authoring scene");
    if (m_runner.PlayScene()) {
        const Rect status{stopR.Right() + 6.0f, stopR.y, 64.0f, stopR.h};
        if (m_runner.Paused()) {
            if (ui.Button(Slate::Context::ID("play.step"), status, "Step")) m_runner.Step();
        } else {
            ui.LabelIn(status, "Playing", t.textDim);
        }
    }

    for (const auto& editor : m_materialEditors) {
        m_dock.SetTitle("mated:" + editor->AssetPath(), editor->Title());
    }
    m_dock.SetTitle("outliner", m_levelMode == LevelMode::Landscape ? "Landscape" : "World Outliner");
    for (const auto& editor : m_materialEditors) editor->BeginFrame();
    BeginPropertyEditFrame();  // snapshot selection before the Inspector draws
    m_dock.Draw(ui, {0, top + 36.0f, width, height - top - 36.0f - kStatusBarH});
    }  // home
    ui.ResumeInput(suspendedHomeInput);
    m_panelHost->Sync();  // follow panel (un)registrations; after the dock applied closes
    // Status bar: the latest Output Log message and background tasks.
    const Rect statusBar{0, height - kStatusBarH, width, kStatusBarH};
    ui.Panel(statusBar, t.surface1);
    ui.Panel({0, statusBar.y, width, 1.0f}, t.separator);
    f32 messageLeft = statusBar.x + 10.0f;
    if (m_plugins.RestartRequired()) {
        ui.LabelIn({statusBar.x + 10.0f, statusBar.y, width * 0.45f, statusBar.h},
                   "Restart required to apply plugin changes", t.warning);
        const Rect now{statusBar.x + width * 0.47f, statusBar.y + 2.0f, 110.0f, statusBar.h - 4.0f};
        if (ui.Button(Slate::Context::ID("plugins.statusbar.restart"), now, "Restart Now")) {
            RequestRelaunch();
        }
        messageLeft = now.Right() + 8.0f;
    }
    if (m_pluginsWindow.TakeRestartNow()) RequestRelaunch();
    if (m_tasks) m_backgroundTasks.DrawStatusIndicator(ui, statusBar, *m_tasks);
    f32 messageRight = statusBar.Right() - 10.0f;
    const Rect& taskIndicator = m_backgroundTasks.IndicatorRect();
    if (taskIndicator.w > 0.0f) messageRight = taskIndicator.x - 8.0f;
    if (messageRight > messageLeft + 40.0f) {
        if (auto entry = m_consolePanel.LatestStatusEntry()) {
            const bool error = entry->level == LogLevel::Error || entry->level == LogLevel::Fatal;
            const Color color = error ? t.error : entry->level == LogLevel::Warning ? t.warning : t.textDim;
            const std::string message = std::string(ToString(entry->level)) + "  " +
                                        entry->category + ": " + entry->message;
            const Rect messageRect{messageLeft, statusBar.y + 1.0f,
                                   messageRight - messageLeft, statusBar.h - 1.0f};
            ui.LabelIn(messageRect, message, color);
            ui.Tooltip(Slate::Context::ID("statusbar.log"), messageRect, message);
        }
    }
    // Floating asset editor windows sit above the level editor.
    m_windows.DrawFloating(ui, m_windowWorkArea);
    // ProMesh placement: the Accept / Cancel bar over the viewport (the shared
    // viewport panel, whether it is in Home or the ProMesh workspace window).
    DrawProMeshPlaceOverlay(ui, m_viewportPanel.Rect());
    DrawProMeshToolOverlay(ui, m_viewportPanel.Rect());
    HandleShortcuts(ui);

    // Content Browser double-click: open the right editor for the activated
    // asset. Materials open the Material Editor (docked lazily on first use).
    {
        AssetId activated = m_contentBrowser.Activated();
        m_contentBrowser.ClearActivated();
        if (const AssetData* data = activated.IsValid() ? m_assetRegistry.Lookup(activated)
                                                        : nullptr) {
            const auto desc = AssetTypes().FindByExtension(data->extension);
            if (desc && desc->open) {
                AssetOpenContext context;
                context.openMaterial = [this](const auto& file) {
                    if (file.extension() == ".lxgraph") {
                        OpenXGraphEditor(file);
                    } else if (auto path = m_assetPaths.ToVirtual(file)) {
                        if (file.extension() == ".labg") OpenAnimationBlueprintEditor(*path);
                        else OpenMaterialEditor(*path);
                    }
                };
                context.openCanvas = [this](const auto& file) { OpenCanvasEditor(file); };
                context.openLumeX = [this](const auto& file) { OpenLumeXEditor(file); };
                context.openXGraph = [this](const auto& file) { OpenXGraphEditor(file); };
                context.openAudioMixer = [this](const auto& file) { OpenMixerEditor(file); };
                desc->open(data->packagePath, context);
            }
        }
    }

    // Floating color pickers — drawn after the dock so the panels aren't
    // clipped to the inspector column (the dock scissor-clips every panel).
    {
        auto ctx = BuildPanelContext();
        m_inspectorPanel.DrawFloatingPickers(ui, ctx);
        if (m_levelMode == LevelMode::Landscape) m_landscapePanel.DrawFloatingPickers(ui);
        for (const auto& editor : m_materialEditors) editor->DrawFloatingPickers(ui);
    }
    EndPropertyEditFrame(ui);  // record one undo step when an Inspector edit ends
    if (m_tasks) m_backgroundTasks.DrawPanel(ui, *m_tasks);
    DrawMaterialEditorClosePrompt(ui);
    DrawClosePrompt(ui);
    DrawPackagePrompt(ui);
    DrawAnimationBlueprintCreationDialog(ui);
    DrawCanvasCreationDialog(ui);
    DrawNewSceneDialog(ui);
    UpdateSceneThumbnailCapture();  // finalize a pending viewport->scene preview
    if (m_importDialog.IsOpen()) {
        OnImportDialog(m_importDialog.Draw(ui, width, height));
    }
}

Entity EditorScreen::PickEntity(const Math::Vec3& origin, const Math::Vec3& dir) const {
    using namespace Math;
    auto& reg = const_cast<Scene&>(ActiveScene()).Registry();
    // Nearest object the ray enters ahead of the camera (tEnter >= 0). An object
    // that merely encloses the camera (tEnter < 0 <= tExit) must not win over a
    // properly hovered one, so it is only kept as a fallback for when nothing is
    // hit ahead; otherwise a big nearby/enclosing mesh steals every click.
    Entity best = kNullEntity;
    f32 bestT = 1e30f;
    Entity bestInside = kNullEntity;
    f32 bestInsideT = 1e30f;
    // Slab test of a ray against an AABB. Reports the entry/exit parameters and
    // returns false only when the whole box lies behind the ray origin.
    auto rayBox = [](const Vec3& o, const Vec3& d, const Vec3& lo, const Vec3& hi,
                     f32& tEnter, f32& tExit) {
        f32 tmin = -1e30f, tmax = 1e30f;
        const f32 os[3] = {o.x, o.y, o.z}, ds[3] = {d.x, d.y, d.z};
        const f32 los[3] = {lo.x, lo.y, lo.z}, his[3] = {hi.x, hi.y, hi.z};
        for (int i = 0; i < 3; ++i) {
            if (std::fabs(ds[i]) < 1e-9f) {
                if (os[i] < los[i] || os[i] > his[i]) return false;
                continue;
            }
            f32 t0 = (los[i] - os[i]) / ds[i], t1 = (his[i] - os[i]) / ds[i];
            if (t0 > t1) std::swap(t0, t1);
            tmin = std::max(tmin, t0);
            tmax = std::min(tmax, t1);
            if (tmin > tmax) return false;
        }
        if (tmax < 0.0f) return false;
        tEnter = tmin;
        tExit = tmax;
        return true;
    };
    auto transformPoint = [](const Mat4& m, const Vec3& p) {
        return Vec3(m.m[0] * p.x + m.m[4] * p.y + m.m[8] * p.z + m.m[12],
                    m.m[1] * p.x + m.m[5] * p.y + m.m[9] * p.z + m.m[13],
                    m.m[2] * p.x + m.m[6] * p.y + m.m[10] * p.z + m.m[14]);
    };
    auto transformDir = [](const Mat4& m, const Vec3& v) {
        return Vec3(m.m[0] * v.x + m.m[4] * v.y + m.m[8] * v.z,
                    m.m[1] * v.x + m.m[5] * v.y + m.m[9] * v.z,
                    m.m[2] * v.x + m.m[6] * v.y + m.m[10] * v.z);
    };

    auto view = reg.view<const TransformComponent>();
    for (Entity e : view) {
        if (reg.all_of<EditorHiddenComponent>(e)) continue;
        const auto& tf = view.get<const TransformComponent>(e);
        f32 tEnter = 0.0f, tExit = 0.0f;
        bool hit = false;
        if (const auto* pm = reg.try_get<ProMeshComponent>(e)) {
            // ProMesh actors carry no MeshRenderer; pick against the real mesh so
            // a click lands on the geometry instead of a tiny origin sphere (which
            // let the ground plane win every click).
            ProMesh::MeshRayHit mh;
            if (ProMesh::RaycastMesh(pm->mesh, tf.Matrix(), origin, dir, mh) && mh.t >= 0.0f) {
                tEnter = mh.t;
                tExit = mh.t;
                hit = true;
            }
        } else if (const auto* mr = reg.try_get<MeshRendererComponent>(e)) {
            // Local-space bounds, tested against the ray in local space (the
            // unnormalized local direction keeps t in world ray units).
            Vec3 lo{-0.5f, -0.5f, -0.5f}, hi{0.5f, 0.5f, 0.5f};
            if (mr->UsesMeshAsset()) {
                bool foundBounds = false;
                auto includeBounds = [&](std::string_view path) {
                    if (const SceneRender::MeshBounds* bounds = m_bridge.Bounds(path)) {
                        if (!foundBounds) {
                            lo = bounds->min;
                            hi = bounds->max;
                            foundBounds = true;
                        } else {
                            lo.x = std::min(lo.x, bounds->min.x);
                            lo.y = std::min(lo.y, bounds->min.y);
                            lo.z = std::min(lo.z, bounds->min.z);
                            hi.x = std::max(hi.x, bounds->max.x);
                            hi.y = std::max(hi.y, bounds->max.y);
                            hi.z = std::max(hi.z, bounds->max.z);
                        }
                    }
                };
                includeBounds(mr->mesh);
                if (mr->skeletal) {
                    for (const std::string& part : mr->additionalSkeletalMeshes) {
                        includeBounds(part);
                    }
                }
            } else if (mr->primitive == MeshPrimitive::Plane) {
                lo.y = -0.02f;
                hi.y = 0.02f;
            }
            const Mat4 inv = Inverse(tf.Matrix());
            hit = rayBox(transformPoint(inv, origin), transformDir(inv, dir), lo, hi, tEnter, tExit);
        } else {
            // Non-mesh actors (lights, cameras, volumes...): a small sphere.
            constexpr f32 kRadius = 0.35f;
            const Vec3 oc = origin - tf.position;
            const f32 b = Dot(oc, dir);
            const f32 c = Dot(oc, oc) - kRadius * kRadius;
            const f32 disc = b * b - c;
            if (disc >= 0.0f) {
                const f32 s = std::sqrt(disc);
                tEnter = -b - s;
                tExit = -b + s;
                hit = tExit >= 0.0f;
            }
        }
        if (!hit) continue;
        if (tEnter >= 0.0f) {
            // Entered ahead of the camera: the usual nearest-surface pick.
            if (tEnter < bestT) {
                bestT = tEnter;
                best = e;
            }
        } else if (tExit < bestInsideT) {
            // Camera sits inside this volume; keep only as a last resort.
            bestInsideT = tExit;
            bestInside = e;
        }
    }
    return best != kNullEntity ? best : bestInside;
}

std::string EditorScreen::ProjectRelative(const std::filesystem::path& path) const {
    if (!m_project) return path.string();
    std::error_code ec;
    const std::filesystem::path root = m_project->AssetsDir().parent_path();
    std::filesystem::path rel = std::filesystem::relative(path, root, ec);
    if (ec || rel.empty() || rel.native().rfind(L"..", 0) == 0) return path.string();
    return rel.generic_string();
}

void EditorScreen::HandleShortcuts(Slate::Context& ui) {
    // Editor-wide shortcuts. Text entry owns the keyboard while focused, and
    // an open menu hides key presses from this pass entirely.
    if (ui.textFieldFocused() || ui.AnyMenuOpen()) return;
    if (m_windows.ActiveTab().starts_with("canvas:") ||
        (m_windows.CapturesPointer(ui.mouse()) && std::any_of(m_canvasEditors.begin(), m_canvasEditors.end(),
             [&](const auto& editor) { return editor->Hovered(ui.mouse()); }))) return;
    constexpr int kKeyS = 83, kKeyD = 68, kKeyF = 70, kKeyC = 67, kKeyX = 88, kKeyV = 86;
    constexpr int kKeyZ = 90, kKeyY = 89;
    const bool ctrl = ui.ctrlDown();
    // A selected spline point: Esc goes back to moving the whole actor.
    if (m_splinePoint >= 0 && m_splinePlacement == kNullEntity && ui.keyEscape()) {
        m_splinePoint = -1;
        return;
    }
    // Spline point placement: Enter / Esc finish, Backspace drops the last
    // point, and Delete never removes the actor being drawn.
    if (m_splinePlacement != kNullEntity && !ctrl) {
        constexpr int kKeyBackspace = 259;
        if (ui.enterPressed() || ui.keyEscape()) {
            EndSplinePlacement();
            return;
        }
        if (ui.keyPressed(kKeyBackspace)) {
            if (auto* spline = ActiveScene().Registry().try_get<Spline::SplineComponent>(m_splinePlacement))
                if (!spline->points.empty()) spline->points.pop_back();
            return;
        }
        if (ui.keyDelete()) return;
    }
    // Undo / redo (Ctrl+Z, Ctrl+Shift+Z, Ctrl+Y). A focused text field keeps its
    // own in-field editing; the Material/Graph editors drive their own history
    // when hovered, so the global stack stays out of their way.
    if (ctrl && !ui.textFieldFocused()) {
        const bool overGraphEditor =
            std::any_of(m_materialEditors.begin(), m_materialEditors.end(),
                        [&](const auto& e) { return e->Hovered(ui); });
        if (!overGraphEditor) {
            if (ui.keyPressed(kKeyZ)) {
                if (ui.shiftDown()) PerformRedo(); else PerformUndo();
                return;
            }
            if (ui.keyPressed(kKeyY)) { PerformRedo(); return; }
        }
    }
    if (!ctrl && ui.shiftDown()) {
        if (ui.keyPressed(49)) { SetLevelMode(LevelMode::Selection); return; }
        if (ui.keyPressed(50)) { SetLevelMode(LevelMode::Landscape); return; }
        if (ui.keyPressed(51) && ProMeshEnabled()) {
            OpenProMeshWindow();
            return;
        }
    }
    if (ctrl && ui.keyPressed(kKeyS)) {
        const bool overMaterialEditor =
            std::any_of(m_materialEditors.begin(), m_materialEditors.end(),
                        [&](const auto& e) { return e->Hovered(ui); });
        if (!overMaterialEditor) SaveScene();
        return;
    }
    // Transform tools (Unreal W / E / R). While the right mouse button is
    // held these keys fly the camera instead (handled by the viewport).
    constexpr int kKeyW = 87, kKeyE = 69, kKeyR = 82;
    if (!ctrl && !ui.isMouseDown(1)) {
        if (ui.keyPressed(kKeyW)) m_gizmo.SetMode(GizmoMode::Translate);
        if (ui.keyPressed(kKeyE)) m_gizmo.SetMode(GizmoMode::Rotate);
        if (ui.keyPressed(kKeyR)) m_gizmo.SetMode(GizmoMode::Scale);
    }
    const bool overContent = m_contentBrowser.Hovered();
    if (ctrl && ui.keyPressed(kKeyC) && !overContent && ActiveScene().IsValid(m_selected)) {
        CopyEntities(m_selected);
        return;
    }
    if (ctrl && ui.keyPressed(kKeyX) && !overContent && ActiveScene().IsValid(m_selected)) {
        CutEntities(m_selected);
        return;
    }
    if (ctrl && ui.keyPressed(kKeyV) && !overContent && !m_clipboard.Empty()) {
        PasteEntities(ActiveScene().IsValid(m_selected) ? m_selected : kNullEntity, false);
        return;
    }
    if (!ActiveScene().IsValid(m_selected)) return;
    if (ctrl && ui.keyPressed(kKeyD)) {
        DuplicateEntity(m_selected);
    } else if (!ctrl && ui.keyPressed(kKeyF)) {
        FocusEntity(m_selected);
    } else if (ui.keyDelete() && !overContent) {
        // Over the Content Browser, Delete belongs to assets, not actors.
        DeleteEntity(m_selected);
    }
}

void EditorScreen::SelectOnly(Entity entity) {
    m_inspectAsset = false;  // a viewport pick shows the entity again
    m_selection.clear();
    m_selected = entity;
    if (ActiveScene().IsValid(entity)) m_selection.push_back(entity);
}

std::vector<Entity> EditorScreen::ActionRoots(Entity clicked) const {
    const bool inSelection = std::find(m_selection.begin(), m_selection.end(), clicked) != m_selection.end();
    if (inSelection && m_selection.size() > 1) return SelectionRoots(ActiveScene(), m_selection);
    if (!ActiveScene().IsValid(clicked)) return {};
    return {clicked};
}

bool EditorScreen::IsHidden(Entity entity) const {
    return ActiveScene().IsValid(entity) && ActiveScene().Registry().all_of<EditorHiddenComponent>(entity);
}

void EditorScreen::DuplicateEntity(Entity e) {
    std::vector<Entity> created;
    for (Entity root : ActionRoots(e)) {
        // A one-per-scene holder (e.g. the Environment) stays unique.
        if (const ComponentDesc* single = OnePerSceneComponentOf(ActiveScene(), root)) {
            LUMA_USER_WARN("Scene", "A scene has a single {}; it can't be duplicated",
                           single->displayName);
            continue;
        }
        const std::string base = ActiveScene().Registry().get<NameComponent>(root).name;
        Entity copy = DuplicateSubtree(ActiveScene(), root);
        if (copy == kNullEntity) continue;
        DetachDuplicatedPrefabObjects(ActiveScene(), copy);  // a copied part of a prefab copy is plain
        auto renameTree = [&](auto&& self, Entity entity) -> void {
            auto& name = ActiveScene().Registry().get<NameComponent>(entity).name;
            name = UniqueEntityName(ActiveScene(), name);
            for (Entity child : ChildrenOf(ActiveScene(), entity)) self(self, child);
        };
        renameTree(renameTree, copy);
        created.push_back(copy);
        LUMA_USER_INFO("Scene", "Duplicated '{}' as '{}'", base,
                       ActiveScene().Registry().get<NameComponent>(copy).name);
    }
    if (created.empty()) return;
    m_selection = created;
    m_selected = created.back();
    RecordCreatedEntities(created, created.size() > 1
                                       ? ("Duplicate " + std::to_string(created.size()) + " Objects")
                                       : "Duplicate Object");
}

void EditorScreen::DeleteEntity(Entity e) {
    const std::vector<Entity> roots = ActionRoots(e);
    if (roots.empty()) return;
    m_inspectorPanel.ClosePopups();
    const bool record = !m_history.Applying();
    if (record) {
        m_history.BeginTransaction(
            roots.size() > 1
                ? ("Delete " + std::to_string(roots.size()) + " Objects")
                : ("Delete '" + ActiveScene().Registry().get<NameComponent>(roots.front()).name + "'"));
    }
    for (Entity root : roots) {
        if (!ActiveScene().IsValid(root)) continue;
        const bool selectedInSubtree = m_selected == root || IsDescendantOf(ActiveScene(), root, m_selected);
        const std::string name = ActiveScene().Registry().get<NameComponent>(root).name;
        // A landscape is a single actor with an embedded heightmap: record it so
        // deletion is undoable (Landscape owns this restore path).
        if (record && ActiveScene().Registry().all_of<LandscapeComponent>(root)) {
            const TransformComponent tf = ActiveScene().Registry().get<TransformComponent>(root);
            const LandscapeComponent ls = ActiveScene().Registry().get<LandscapeComponent>(root);
            m_history.Push(
                "Delete Landscape", [this, name, tf, ls] { RestoreLandscape(name, tf, ls); },
                [this] { RemoveCurrentLandscape(); });
            DestroySubtree(ActiveScene(), root);
        } else {
            // Generic subtree: snapshot by value before destroying so undo can
            // paste it back under its original parent, and redo removes the
            // restored copy. A one-per-scene holder (Environment) can't snapshot;
            // it is still deleted but not restorable (documented limitation).
            std::shared_ptr<ActorClipboard> clip;
            Entity parent = kNullEntity;
            if (record) {
                parent = ParentOf(ActiveScene(), root);
                clip = std::make_shared<ActorClipboard>();
                if (!clip->Copy(ActiveScene(), {root})) clip.reset();
            }
            DestroySubtree(ActiveScene(), root);
            if (clip) {
                auto live = std::make_shared<Entity>(kNullEntity);
                m_history.Push(
                    "Delete",
                    [this, clip, parent, live] {
                        auto pasted = clip->Paste(
                            ActiveScene(), ActiveScene().IsValid(parent) ? parent : kNullEntity, {});
                        *live = pasted.empty() ? kNullEntity : pasted.front();
                    },
                    [this, live] {
                        if (ActiveScene().IsValid(*live)) {
                            if (m_selected == *live || IsDescendantOf(ActiveScene(), *live, m_selected))
                                m_selected = kNullEntity;
                            DestroySubtree(ActiveScene(), *live);
                        }
                        *live = kNullEntity;
                    });
            }
        }
        if (selectedInSubtree) m_selected = kNullEntity;
        LUMA_USER_INFO("Scene", "Deleted '{}'", name);
    }
    if (record) m_history.CommitTransaction();
    std::vector<Entity> still;
    for (Entity entity : m_selection) {
        if (ActiveScene().IsValid(entity)) still.push_back(entity);
    }
    m_selection = std::move(still);
    if (!ActiveScene().IsValid(m_selected)) m_selected = m_selection.empty() ? kNullEntity : m_selection.back();
}

void EditorScreen::FocusEntity(Entity e) {
    if (!ActiveScene().IsValid(e) || !ActiveScene().Registry().all_of<TransformComponent>(e)) return;
    const auto& tf = ActiveScene().Registry().get<TransformComponent>(e);
    m_camTarget = tf.position;
    // Frame by the entity's largest scale axis (unit primitives).
    const f32 extent = std::max({std::fabs(tf.scale.x), std::fabs(tf.scale.y),
                                 std::fabs(tf.scale.z), 1.0f});
    m_camDistance = std::clamp(extent * 4.0f, 3.0f, m_farZ * 0.5f);
    SelectOnly(e);
}

void EditorScreen::CopyEntities(Entity clicked) {
    if (!m_clipboard.Copy(ActiveScene(), ActionRoots(clicked))) {
        LUMA_USER_WARN("Scene", "Nothing to copy");
    }
}

void EditorScreen::CutEntities(Entity clicked) {
    if (!m_clipboard.Cut(ActiveScene(), ActionRoots(clicked))) {
        LUMA_USER_WARN("Scene", "Nothing to cut");
        return;
    }
    LUMA_USER_INFO("Scene", "Cut {} actor(s)", m_clipboard.CutSources().size());
}

void EditorScreen::PasteEntities(Entity clicked, bool asChild) {
    if (m_clipboard.Empty()) return;
    Entity parent = kNullEntity;
    if (asChild) {
        parent = clicked;
    } else if (ActiveScene().IsValid(clicked)) {
        parent = ParentOf(ActiveScene(), clicked);
    }
    if (m_clipboard.IsCut()) {
        for (Entity source : m_clipboard.CutSources()) {
            if (!ActiveScene().IsValid(source)) continue;
            if (parent == source || IsDescendantOf(ActiveScene(), source, parent)) {
                LUMA_USER_WARN("Scene", "Can't paste a cut actor into itself");
                return;
            }
        }
    }
    const bool cut = m_clipboard.IsCut();
    const std::vector<Entity> ignore = cut ? m_clipboard.CutSources() : std::vector<Entity>{};
    const bool record = !m_history.Applying();
    // A cut-paste moves actors: snapshot the sources before they are destroyed so
    // the whole move is one reversible step (undo restores the sources and
    // removes the pasted copies).
    struct SourceSnapshot {
        std::shared_ptr<ActorClipboard> clip;
        Entity parent = kNullEntity;
    };
    std::vector<SourceSnapshot> cutSnaps;
    if (record && cut) {
        for (Entity source : m_clipboard.CutSources()) {
            if (!ActiveScene().IsValid(source)) continue;
            auto clip = std::make_shared<ActorClipboard>();
            if (clip->Copy(ActiveScene(), {source}))
                cutSnaps.push_back({clip, ParentOf(ActiveScene(), source)});
        }
    }
    const std::vector<Entity> created = m_clipboard.Paste(ActiveScene(), parent, ignore);
    if (created.empty()) return;
    for (Entity e : created) DetachDuplicatedPrefabObjects(ActiveScene(), e);

    if (record) m_history.BeginTransaction(cut ? "Move Objects" : ("Paste " + std::to_string(created.size()) + " Objects"));
    if (cut) {
        for (Entity source : m_clipboard.CutSources()) DestroySubtree(ActiveScene(), source);
        m_clipboard.Clear();
        for (auto& snap : cutSnaps) {
            auto live = std::make_shared<Entity>(kNullEntity);
            m_history.Push(
                "Move Objects",
                [this, snap, live] {
                    auto r = snap.clip->Paste(
                        ActiveScene(), ActiveScene().IsValid(snap.parent) ? snap.parent : kNullEntity, {});
                    *live = r.empty() ? kNullEntity : r.front();
                },
                [this, live] {
                    if (ActiveScene().IsValid(*live)) DestroySubtree(ActiveScene(), *live);
                    *live = kNullEntity;
                });
        }
    }
    m_selection = created;
    m_selected = created.back();
    LUMA_USER_INFO("Scene", "Pasted {} actor(s)", created.size());
    // Record the pasted entities (inside the same transaction when cutting).
    RecordCreatedEntities(created, cut ? "Move Objects"
                                       : ("Paste " + std::to_string(created.size()) + " Objects"));
    if (record) m_history.CommitTransaction();
}

void EditorScreen::CreateEmptyChild(Entity parent) {
    if (!ActiveScene().IsValid(parent)) return;
    Entity child = ActiveScene().CreateEntity(UniqueEntityName(ActiveScene(), "Empty Actor"));
    SetParent(ActiveScene(), child, parent);
    SelectOnly(child);
    RecordCreatedEntities({child}, "Create Child");
}

void EditorScreen::RenameEntity(Entity e, const std::string& newName) {
    if (!ActiveScene().IsValid(e) || newName.empty()) return;
    auto* nc = ActiveScene().Registry().try_get<NameComponent>(e);
    if (!nc) return;
    const std::string before = nc->name;
    if (before == newName) return;  // no-op
    nc->name = newName;
    LUMA_USER_INFO("Scene", "Renamed '{}' to '{}'", before, newName);
    if (m_history.Applying()) return;
    m_history.Push(
        "Rename '" + newName + "'",
        [this, e, before] {
            if (ActiveScene().IsValid(e))
                if (auto* n = ActiveScene().Registry().try_get<NameComponent>(e)) n->name = before;
        },
        [this, e, newName] {
            if (ActiveScene().IsValid(e))
                if (auto* n = ActiveScene().Registry().try_get<NameComponent>(e)) n->name = newName;
        });
}

void EditorScreen::AddComponentUndoable(Entity e, const std::string& id, int variant) {
    const ComponentDesc* d = Components().Find(id);
    if (!d || !ActiveScene().IsValid(e) || !d->has || d->has(ActiveScene(), e)) return;
    if (variant < 0 || static_cast<usize>(variant) >= d->variants.size())
        d->add(ActiveScene(), e);
    else
        d->variants[static_cast<usize>(variant)].apply(ActiveScene(), e);
    LUMA_USER_INFO("Scene", "Added {}", d->displayName);
    if (m_history.Applying()) return;
    // Snapshot the added component so redo restores the same values.
    SerialValue payload;
    if (d->write) d->write(ActiveScene(), e, payload);
    m_history.Push(
        "Add " + d->displayName,
        [this, e, id] {
            const ComponentDesc* dd = Components().Find(id);
            if (dd && ActiveScene().IsValid(e) && dd->has(ActiveScene(), e))
                dd->remove(ActiveScene(), e);
        },
        [this, e, id, payload] {
            const ComponentDesc* dd = Components().Find(id);
            if (!dd || !ActiveScene().IsValid(e) || dd->has(ActiveScene(), e)) return;
            dd->add(ActiveScene(), e);
            if (dd->read) {
                SerialValue p = payload;
                dd->read(ActiveScene(), e, p);
            }
        });
}

void EditorScreen::RemoveComponentUndoable(Entity e, const std::string& id) {
    const ComponentDesc* d = Components().Find(id);
    if (!d || !ActiveScene().IsValid(e) || !d->has || !d->has(ActiveScene(), e)) return;
    SerialValue payload;
    if (d->write) d->write(ActiveScene(), e, payload);
    d->remove(ActiveScene(), e);
    LUMA_USER_INFO("Scene", "Removed {}", d->displayName);
    if (m_history.Applying()) return;
    m_history.Push(
        "Remove " + d->displayName,
        [this, e, id, payload] {
            const ComponentDesc* dd = Components().Find(id);
            if (!dd || !ActiveScene().IsValid(e) || dd->has(ActiveScene(), e)) return;
            dd->add(ActiveScene(), e);
            if (dd->read) {
                SerialValue p = payload;
                dd->read(ActiveScene(), e, p);
            }
        },
        [this, e, id] {
            const ComponentDesc* dd = Components().Find(id);
            if (dd && ActiveScene().IsValid(e) && dd->has(ActiveScene(), e))
                dd->remove(ActiveScene(), e);
        });
}

void EditorScreen::ResetComponentUndoable(Entity e, const std::string& id) {
    const ComponentDesc* d = Components().Find(id);
    if (!d || !ActiveScene().IsValid(e) || !d->has || !d->has(ActiveScene(), e)) return;
    SerialValue before, after;
    if (d->write) d->write(ActiveScene(), e, before);
    d->reset(ActiveScene(), e);
    if (d->write) d->write(ActiveScene(), e, after);
    LUMA_USER_INFO("Scene", "Reset {}", d->displayName);
    if (m_history.Applying() || WriteJson(before, false) == WriteJson(after, false)) return;
    m_history.Push(
        "Reset " + d->displayName,
        [this, e, id, before] {
            const ComponentDesc* dd = Components().Find(id);
            if (dd && dd->read && ActiveScene().IsValid(e) && dd->has(ActiveScene(), e)) {
                SerialValue p = before;
                dd->read(ActiveScene(), e, p);
            }
        },
        [this, e, id, after] {
            const ComponentDesc* dd = Components().Find(id);
            if (dd && dd->read && ActiveScene().IsValid(e) && dd->has(ActiveScene(), e)) {
                SerialValue p = after;
                dd->read(ActiveScene(), e, p);
            }
        });
}

void EditorScreen::SelectChildren(Entity parent) {
    const std::vector<Entity> descendants = DescendantsOf(ActiveScene(), parent);
    if (descendants.empty()) return;
    m_selection = descendants;
    m_selected = descendants.front();
}

void EditorScreen::MoveToRoot(Entity entity) {
    for (Entity root : ActionRoots(entity)) {
        if (ParentOf(ActiveScene(), root) == kNullEntity) continue;
        SetParent(ActiveScene(), root, kNullEntity);
    }
}

void EditorScreen::ReparentEntity(Entity dragged, Entity newParent) {
    Scene& scene = ActiveScene();
    if (newParent != kNullEntity && !scene.IsValid(newParent)) return;
    // Drag normalizes to the selection roots when the dragged actor is part of a
    // multi-selection, so dropping several actors parents them all. Transforms
    // are world-space, so SetParent does not move anything; it also rejects
    // self-parenting and cycles (dropping a parent onto its own descendant).
    // Record (root, previous parent) for each actor that actually moves so the
    // change is a single undoable entry.
    std::vector<std::pair<Entity, Entity>> moved;  // (root, old parent)
    for (Entity root : ActionRoots(dragged)) {
        if (root == newParent) continue;
        if (newParent != kNullEntity && IsDescendantOf(scene, root, newParent)) continue;
        const Entity oldParent = ParentOf(scene, root);
        if (oldParent == newParent) continue;
        if (SetParent(scene, root, newParent)) moved.emplace_back(root, oldParent);
    }
    if (moved.empty()) return;
    if (newParent == kNullEntity)
        LUMA_USER_INFO("Scene", "Moved {} actor(s) to the scene root", moved.size());
    else
        LUMA_USER_INFO("Scene", "Parented {} actor(s) under '{}'", moved.size(),
                       scene.Registry().get<NameComponent>(newParent).name);

    m_history.Push(
        newParent == kNullEntity ? "Unparent" : "Reparent",
        [this, moved] {
            Scene& s = ActiveScene();
            for (const auto& [root, oldParent] : moved)
                if (s.IsValid(root)) SetParent(s, root, s.IsValid(oldParent) ? oldParent : kNullEntity);
        },
        [this, moved, newParent] {
            Scene& s = ActiveScene();
            if (newParent != kNullEntity && !s.IsValid(newParent)) return;
            for (const auto& [root, oldParent] : moved)
                if (s.IsValid(root)) SetParent(s, root, newParent);
        });
}

void EditorScreen::CreateParentForSelection(Entity clicked) {
    Scene& scene = ActiveScene();
    const std::vector<Entity> roots = ActionRoots(clicked);
    if (roots.empty()) return;

    // The new parent sits under the roots' common parent when they share one,
    // otherwise at the scene root; its position is the roots' average so the
    // group reads as centred. Transforms are world-space, so parenting the
    // roots under it leaves every actor exactly where it was.
    Entity commonParent = ParentOf(scene, roots.front());
    Math::Vec3 pivot{0.0f, 0.0f, 0.0f};
    int counted = 0;
    for (Entity root : roots) {
        if (ParentOf(scene, root) != commonParent) commonParent = kNullEntity;
        if (const auto* tf = scene.Registry().try_get<TransformComponent>(root)) {
            pivot = pivot + tf->position;
            ++counted;
        }
    }
    if (counted > 0) pivot = pivot * (1.0f / static_cast<f32>(counted));

    // Capture each root's previous parent so undo can detach them again before
    // the group is destroyed.
    std::vector<std::pair<Entity, Entity>> reparented;  // (root, old parent)
    reparented.reserve(roots.size());
    for (Entity root : roots) reparented.emplace_back(root, ParentOf(scene, root));

    const std::string groupName = UniqueEntityName(scene, "Group");
    Entity group = scene.CreateEntity(groupName);
    scene.Registry().get<TransformComponent>(group).position = pivot;
    if (commonParent != kNullEntity) SetParent(scene, group, commonParent);
    for (Entity root : roots) SetParent(scene, root, group);

    SelectOnly(group);
    m_outlinerPanel.BeginRename(group);
    LUMA_USER_INFO("Scene", "Grouped {} actor(s) under a new parent", roots.size());

    // Undo detaches the roots to their old parents and deletes the group; redo
    // recreates the group (a fresh id, tracked through `groupId`) and re-parents
    // the roots under it. Transforms are world-space, so nothing moves either way.
    auto groupId = std::make_shared<Entity>(group);
    m_history.Push(
        "Create Parent",
        [this, groupId, reparented] {
            Scene& s = ActiveScene();
            for (const auto& [root, oldParent] : reparented)
                if (s.IsValid(root)) SetParent(s, root, s.IsValid(oldParent) ? oldParent : kNullEntity);
            if (s.IsValid(*groupId)) {
                if (m_selected == *groupId) SelectOnly(kNullEntity);
                s.DestroyEntity(*groupId);
            }
            *groupId = kNullEntity;
        },
        [this, groupId, reparented, pivot, commonParent] {
            Scene& s = ActiveScene();
            Entity g = s.CreateEntity(UniqueEntityName(s, "Group"));
            *groupId = g;
            s.Registry().get<TransformComponent>(g).position = pivot;
            if (commonParent != kNullEntity && s.IsValid(commonParent)) SetParent(s, g, commonParent);
            for (const auto& [root, oldParent] : reparented)
                if (s.IsValid(root)) SetParent(s, root, g);
            SelectOnly(g);
        });
}

void EditorScreen::HideEntities(Entity clicked) {
    // Per-actor visibility toggle: if the clicked actor is currently hidden,
    // show it (and its subtree) again; otherwise hide it. The Outliner labels
    // the menu entry "Hide Actor" / "Show Actor" from the same state, so a
    // hidden actor always has a way back without needing "Show All Actors".
    const bool makeHidden = !IsHidden(clicked);
    auto& reg = ActiveScene().Registry();
    // Record only the entities whose flag actually flips, so undo restores the
    // exact prior visibility (descendants that were already hidden stay hidden).
    std::vector<Entity> changed;
    auto apply = [&reg](Entity e, bool hide) {
        if (hide)
            reg.emplace_or_replace<EditorHiddenComponent>(e);
        else
            reg.remove<EditorHiddenComponent>(e);
    };
    for (Entity root : ActionRoots(clicked)) {
        std::vector<Entity> subtree{root};
        const std::vector<Entity> kids = DescendantsOf(ActiveScene(), root);
        subtree.insert(subtree.end(), kids.begin(), kids.end());
        for (Entity e : subtree) {
            const bool wasHidden = reg.all_of<EditorHiddenComponent>(e);
            if (wasHidden == makeHidden) continue;
            apply(e, makeHidden);
            changed.push_back(e);
        }
    }
    if (changed.empty()) return;

    m_history.Push(
        makeHidden ? "Hide Actor" : "Show Actor",
        [this, changed, makeHidden] {
            auto& r = ActiveScene().Registry();
            for (Entity e : changed)
                if (ActiveScene().IsValid(e)) {
                    if (makeHidden) r.remove<EditorHiddenComponent>(e);
                    else r.emplace_or_replace<EditorHiddenComponent>(e);
                }
        },
        [this, changed, makeHidden] {
            auto& r = ActiveScene().Registry();
            for (Entity e : changed)
                if (ActiveScene().IsValid(e)) {
                    if (makeHidden) r.emplace_or_replace<EditorHiddenComponent>(e);
                    else r.remove<EditorHiddenComponent>(e);
                }
        });
}

void EditorScreen::BeginTransformEdit() {
    // Snapshot the transforms the viewport is about to manipulate (the whole
    // selection, which the gizmo moves together) so the drag becomes one
    // reversible step. Nested begins keep the earliest snapshot.
    if (m_history.Applying() || m_transformEditing) return;
    m_transformEdit.clear();
    // Snapshot the selection and all descendants (the viewport moves the whole
    // subtree). Entities that do not actually change are dropped at commit, so a
    // superset here is safe; each entity is captured once.
    std::unordered_set<Entity> seen;
    auto snapshot = [&](Entity e) {
        if (!ActiveScene().IsValid(e) || !seen.insert(e).second) return;
        if (const auto* tf = ActiveScene().Registry().try_get<TransformComponent>(e))
            m_transformEdit.push_back({e, *tf});
    };
    for (Entity e : m_selection) {
        snapshot(e);
        for (Entity d : DescendantsOf(ActiveScene(), e)) snapshot(d);
    }
    m_transformEditing = !m_transformEdit.empty();
}

void EditorScreen::EndTransformEdit(bool committed) {
    if (!m_transformEditing) return;
    m_transformEditing = false;
    std::vector<std::pair<Entity, TransformComponent>> before;
    before.swap(m_transformEdit);
    if (!committed) return;  // the viewport already restored the originals

    auto equalTf = [](const TransformComponent& a, const TransformComponent& b) {
        auto eq = [](const Math::Vec3& u, const Math::Vec3& v) {
            return u.x == v.x && u.y == v.y && u.z == v.z;
        };
        return eq(a.position, b.position) && eq(a.rotationEuler, b.rotationEuler) &&
               eq(a.scale, b.scale);
    };
    // Keep only entities that still exist and actually changed.
    struct Change {
        Entity e;
        TransformComponent before, after;
    };
    std::vector<Change> changes;
    for (auto& [e, start] : before) {
        if (!ActiveScene().IsValid(e)) continue;
        const auto* tf = ActiveScene().Registry().try_get<TransformComponent>(e);
        if (!tf || equalTf(*tf, start)) continue;
        changes.push_back({e, start, *tf});
    }
    if (changes.empty()) return;  // a click or a drag that returned to the start

    m_history.Push(
        "Transform",
        [this, changes] {
            for (const auto& c : changes)
                if (ActiveScene().IsValid(c.e))
                    if (auto* tf = ActiveScene().Registry().try_get<TransformComponent>(c.e))
                        *tf = c.before;
        },
        [this, changes] {
            for (const auto& c : changes)
                if (ActiveScene().IsValid(c.e))
                    if (auto* tf = ActiveScene().Registry().try_get<TransformComponent>(c.e))
                        *tf = c.after;
        });
}

std::vector<EditorScreen::PropSnapshotEntity> EditorScreen::CapturePropertySnapshot() const {
    std::vector<PropSnapshotEntity> out;
    // The entities the Inspector can edit this frame: the multi-selection, or the
    // single selected entity. (Asset-inspector edits touch no entity component,
    // so they diff empty and record nothing.)
    std::vector<Entity> entities;
    if (!m_selection.empty())
        entities = m_selection;
    else if (ActiveScene().IsValid(m_selected))
        entities.push_back(m_selected);

    const Scene& scene = ActiveScene();
    for (Entity e : entities) {
        if (!scene.IsValid(e)) continue;
        PropSnapshotEntity snap;
        snap.entity = e;
        for (const ComponentDesc* desc : Components().All()) {
            if (!desc->has || !desc->write) continue;
            // The Landscape component serializes its whole base64 heightmap; it
            // has its own sculpt undo, so never snapshot it per frame.
            if (desc->id == "Landscape") continue;
            if (!desc->has(scene, e)) continue;
            SerialValue payload;
            desc->write(scene, e, payload);
            snap.components.push_back({desc->id, std::move(payload)});
        }
        out.push_back(std::move(snap));
    }
    return out;
}

void EditorScreen::BeginPropertyEditFrame() {
    m_propEdit = {};
    m_propFrameCaptured = false;
    // Only track while editing a scene selection (not in Landscape mode, which
    // has its own undo) and not while an undo/redo is being applied.
    if (m_history.Applying() || m_levelMode != LevelMode::Selection || InProMeshEditor()) return;
    if (m_selection.empty() && !ActiveScene().IsValid(m_selected)) return;
    m_propFrameBefore = CapturePropertySnapshot();
    m_propFrameCaptured = true;
}

void EditorScreen::EndPropertyEditFrame(Slate::Context& ui) {
    const Editor::Panels::PropertyEditSignal sig = m_propEdit;
    m_propEdit = {};
    if (!m_propFrameCaptured || m_history.Applying()) {
        m_propSessionOpen = false;
        m_propSpinDrag = false;
        return;
    }
    // A numeric scrub spans frames: track it from its start/end pulses.
    if (sig.dragStarted) m_propSpinDrag = true;
    if (sig.dragEnded) m_propSpinDrag = false;
    // An edit is in progress while a scrub drags, a field has keyboard focus, or
    // a colour picker is open; the session stays open until all of that clears.
    const bool editActive = m_propSpinDrag || ui.textFieldFocused() || sig.active;

    if (!m_propSessionOpen) {
        if (sig.changed || editActive) {
            m_propSessionBefore = m_propFrameBefore;  // state before this frame's edit
            m_propSessionOpen = true;
        }
    }
    if (m_propSessionOpen && !editActive) {
        PushPropertyEditUndo(m_propSessionBefore);
        m_propSessionBefore.clear();
        m_propSessionOpen = false;
    }
}

void EditorScreen::PushPropertyEditUndo(const std::vector<PropSnapshotEntity>& before) {
    const std::vector<PropSnapshotEntity> after = CapturePropertySnapshot();
    auto payloadEqual = [](const SerialValue& a, const SerialValue& b) {
        return WriteJson(a, false) == WriteJson(b, false);
    };
    auto findEntity = [](const std::vector<PropSnapshotEntity>& v, Entity e) -> const PropSnapshotEntity* {
        for (const auto& s : v)
            if (s.entity == e) return &s;
        return nullptr;
    };
    auto findComp = [](const PropSnapshotEntity& s, const std::string& id) -> const SerialValue* {
        for (const auto& c : s.components)
            if (c.id == id) return &c.payload;
        return nullptr;
    };

    struct Change {
        Entity entity;
        std::string id;
        SerialValue before, after;
    };
    std::vector<Change> changes;
    for (const PropSnapshotEntity& b : before) {
        const PropSnapshotEntity* a = findEntity(after, b.entity);
        if (!a) continue;
        for (const PropComponent& bc : b.components) {
            const SerialValue* ac = findComp(*a, bc.id);
            if (!ac || payloadEqual(bc.payload, *ac)) continue;
            changes.push_back({b.entity, bc.id, bc.payload, *ac});
        }
    }
    if (changes.empty()) return;

    std::string label;
    bool sameComponent = true;
    for (const Change& c : changes)
        if (c.id != changes.front().id) sameComponent = false;
    if (sameComponent) {
        const ComponentDesc* d = Components().Find(changes.front().id);
        label = "Edit " + (d ? d->displayName : changes.front().id);
    } else {
        label = "Edit Properties";
    }

    auto apply = [this](const std::vector<Change>& cs, bool redo) {
        for (const Change& c : cs) {
            const ComponentDesc* d = Components().Find(c.id);
            if (!d || !d->read || !d->has) continue;
            if (!ActiveScene().IsValid(c.entity) || !d->has(ActiveScene(), c.entity)) continue;
            d->read(ActiveScene(), c.entity, redo ? c.after : c.before);
        }
    };
    m_history.Push(
        std::move(label), [apply, changes] { apply(changes, false); },
        [apply, changes] { apply(changes, true); });
}

void EditorScreen::PerformUndo() {
    if (!m_history.CanUndo()) return;
    const std::string label = m_history.UndoLabel();  // captured before the cursor moves
    m_history.Undo();
    SyncSelectionToScene();
    if (label.empty())
        LUMA_USER_INFO("Editor", "Undo");
    else
        LUMA_USER_INFO("Editor", "Undo: {}", label);
}

void EditorScreen::PerformRedo() {
    if (!m_history.CanRedo()) return;
    const std::string label = m_history.RedoLabel();
    m_history.Redo();
    SyncSelectionToScene();
    if (label.empty())
        LUMA_USER_INFO("Editor", "Redo");
    else
        LUMA_USER_INFO("Editor", "Redo: {}", label);
}

void EditorScreen::HistoryJumpTo(usize position) {
    if (position == m_history.Cursor()) return;
    m_history.JumpTo(position);
    SyncSelectionToScene();
    LUMA_USER_INFO("Editor", "History -> {}", position);
}

void EditorScreen::DrawHistoryPanel(Slate::Context& ui, const Slate::Rect& body) {
    using Slate::Rect;
    Slate::Theme& t = ui.theme();
    ui.Panel(body, t.surface0);
    const f32 pad = 8.0f;
    const f32 btnH = 24.0f;
    const f32 gap = 6.0f;
    const f32 btnW = (body.w - pad * 2.0f - gap * 2.0f) / 3.0f;
    const f32 y0 = body.y + pad;
    f32 bx = body.x + pad;
    if (ui.Button(Slate::Context::ID("hist.undo"), {bx, y0, btnW, btnH}, "Undo")) {
        if (m_history.CanUndo()) PerformUndo();
    }
    bx += btnW + gap;
    if (ui.Button(Slate::Context::ID("hist.redo"), {bx, y0, btnW, btnH}, "Redo")) {
        if (m_history.CanRedo()) PerformRedo();
    }
    bx += btnW + gap;
    if (ui.Button(Slate::Context::ID("hist.clear"), {bx, y0, btnW, btnH}, "Clear")) {
        if (m_history.Count() > 0) {
            m_history.ClearHistory();
            LUMA_USER_INFO("Editor", "Cleared the undo history");
        }
    }

    // Rows: position 0 is the baseline ("Scene Opened"), then one per committed
    // entry (position i+1 = the state after entry i). The current cursor row is
    // highlighted; redoable rows (ahead of the cursor) are dimmed; the saved
    // position carries a marker. Clicking a row jumps the document there.
    const Rect list{body.x, y0 + btnH + pad, body.w, body.Bottom() - (y0 + btnH + pad)};
    if (list.h <= 0.0f) return;
    ui.PushClip(list);
    const std::vector<std::string>& labels = m_history.Labels();
    const usize count = labels.size();
    const usize cursor = m_history.Cursor();
    const isize saved = m_history.SavedCursor();
    constexpr f32 rowH = 22.0f;
    const f32 contentH = rowH * static_cast<f32>(count + 1);
    m_historyScroll = ui.VerticalScroll(Slate::Context::ID("hist.scroll"), list, contentH, m_historyScroll);
    f32 ry = list.y - m_historyScroll;
    auto row = [&](usize pos, const std::string& label, bool redoable) {
        const Rect r{list.x, ry, list.w, rowH};
        ry += rowH;
        if (r.Bottom() < list.y || r.y > list.Bottom()) return;  // clipped
        const bool current = pos == cursor;
        std::string text = label;
        if (saved >= 0 && static_cast<usize>(saved) == pos) text += "   (saved)";
        if (ui.Selectable(Slate::Context::ID("hist.row." + std::to_string(pos)), r, text, current)) {
            HistoryJumpTo(pos);
        }
        if (redoable && !current) {  // overlay a dim tint on redoable rows
            ui.drawList().AddRectFilled(r, t.surface0.WithAlpha(120));
        }
    };
    row(0, "Scene Opened", 0 > cursor);
    for (usize i = 0; i < count; ++i) row(i + 1, labels[i], (i + 1) > cursor);
    ui.PopClip();
}

void EditorScreen::SyncSelectionToScene() {
    // An undo/redo may have destroyed or recreated the selected entity; drop any
    // dangling ids so the Inspector/gizmo never reference a dead entity.
    m_selection.erase(std::remove_if(m_selection.begin(), m_selection.end(),
                                     [this](Entity e) { return !ActiveScene().IsValid(e); }),
                      m_selection.end());
    if (!ActiveScene().IsValid(m_selected))
        m_selected = m_selection.empty() ? kNullEntity : m_selection.front();
}

void EditorScreen::ShowAllActors() {
    std::vector<Entity> hidden;
    auto view = ActiveScene().Registry().view<EditorHiddenComponent>();
    for (Entity entity : view) hidden.push_back(entity);
    for (Entity entity : hidden) ActiveScene().Registry().remove<EditorHiddenComponent>(entity);
}

void EditorScreen::CreateSceneAsset(const std::filesystem::path& folder) {
    if (folder.empty()) return;
    std::error_code ec;
    std::filesystem::path path = folder / "NewScene.lscene";
    for (int n = 1; std::filesystem::exists(path, ec); ++n) {
        path = folder / ("NewScene" + std::to_string(n) + ".lscene");
    }
    Scene empty;
    std::string err;
    if (!SceneSerializer::SaveToFile(empty, path, &err)) {
        LUMA_USER_ERROR("Content", "Could not create scene '{}': {}", ProjectRelative(path), err);
        return;
    }
    m_assetRegistry.RefreshPath(path);
    LUMA_USER_INFO("Content", "Created scene '{}'", ProjectRelative(path));
}

void EditorScreen::PopulateScene(SceneTemplate type) {
    auto spawn = [&](const char* id) {
        if (const EntityTemplate* t = EntityTemplates().Find(id))
            Instantiate(ActiveScene(), *t, {1});
    };
    switch (type) {
        case SceneTemplate::Empty:
            break;  // nothing — the user adds their own actors
        case SceneTemplate::Basic:
            spawn("Environment");
            spawn("DirectionalLight");
            break;
        case SceneTemplate::Advanced: {
            spawn("Environment");
            spawn("DirectionalLight");
            spawn("PostProcessVolume");
            // A camera actor (no dedicated template): an empty actor carrying a
            // Camera component.
            Entity cam = ActiveScene().CreateEntity(UniqueEntityName(ActiveScene(), "Camera"));
            if (const ComponentDesc* d = Components().Find("Camera")) d->add(ActiveScene(), cam);
            break;
        }
    }
}

void EditorScreen::NewScene(SceneTemplate type) {
    if (!m_project) {
        LUMA_USER_WARN("Scene", "Open a project before creating a scene");
        return;
    }
    if (m_runner.PlayScene()) {
        LUMA_USER_WARN("Scene", "Stop play before creating a new scene");
        return;
    }
    // Reset the authoring scene + editor state (mirrors LoadScene's teardown).
    ActiveScene().Registry().clear();
    m_waterLandscape.clear();
    m_splinePlacement = kNullEntity;
    m_selected = kNullEntity;
    m_selection.clear();
    m_history.Clear();
    m_landscapeEditCapturing = false;
    m_outlinerPanel.ClearSelection();
    m_inspectorPanel.ClosePopups();
    m_bridge.ClearPlacementPreview();

    PopulateScene(type);

    // Write the new scene to a fresh file under the project's Scenes folder and
    // make it the active scene path.
    std::error_code ec;
    const std::filesystem::path dir = m_project->ScenesDir();
    std::filesystem::create_directories(dir, ec);
    std::filesystem::path path = dir / "NewScene.lscene";
    for (int n = 1; std::filesystem::exists(path, ec); ++n)
        path = dir / ("NewScene" + std::to_string(n) + ".lscene");

    std::string err;
    if (!SceneSerializer::SaveToFile(ActiveScene(), path, &err)) {
        LUMA_USER_ERROR("Scene", "Could not create scene '{}': {}", ProjectRelative(path), err);
        return;
    }
    m_scenePath = path;
    m_history.Clear();  // the populate steps are not an undoable edit of a fresh scene
    m_assetRegistry.RefreshPath(path);
    RegisterRecentScene(path);
    CaptureSceneThumbnail();  // next-frame render of the new scene becomes its preview
    SyncScenePrefabs();
    const char* kind = type == SceneTemplate::Empty ? "empty"
                     : (type == SceneTemplate::Basic ? "basic" : "advanced");
    LUMA_USER_INFO("Scene", "Created {} scene '{}'", kind, ProjectRelative(path));
}

void EditorScreen::OpenSceneFile(const std::filesystem::path& path) {
    if (m_runner.PlayScene()) {
        LUMA_USER_WARN("Scene", "Stop play before opening another scene");
        return;
    }
    std::error_code ec;
    if (path.empty() || !std::filesystem::exists(path, ec)) {
        LUMA_USER_ERROR("Scene", "Scene not found: '{}'", path.string());
        return;
    }
    m_scenePath = path;
    if (LoadScene()) RegisterRecentScene(path);
}

void EditorScreen::OpenSceneDialog() {
    if (!m_project) {
        LUMA_USER_WARN("Scene", "Open a project before opening a scene");
        return;
    }
#ifdef _WIN32
    char buffer[2048] = {0};
    const std::string initialDir = m_project->ScenesDir().string();
    OPENFILENAMEA ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.lpstrFilter = "Luma Scene (*.lscene)\0*.lscene\0All Files\0*.*\0";
    ofn.lpstrFile = buffer;
    ofn.nMaxFile = static_cast<DWORD>(sizeof(buffer));
    ofn.lpstrInitialDir = initialDir.c_str();
    ofn.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    ofn.lpstrTitle = "Open Scene";
    if (GetOpenFileNameA(&ofn)) OpenSceneFile(std::filesystem::path(buffer));
#else
    LUMA_USER_WARN("Scene", "Open Scene dialog is only available on Windows");
#endif
}

std::filesystem::path EditorScreen::RecentScenesStorePath() {
    const char* local = std::getenv("LOCALAPPDATA");
    std::filesystem::path base =
        local ? std::filesystem::path(local) : std::filesystem::temp_directory_path();
    return base / "LumaEngine" / "RecentScenes.json";
}

void EditorScreen::LoadRecentScenes() {
    m_recentScenesLoaded = true;
    m_recentScenes.clear();
    const std::filesystem::path store = RecentScenesStorePath();
    std::error_code ec;
    if (!std::filesystem::exists(store, ec)) return;
    std::ifstream in(store, std::ios::binary);
    if (!in) return;
    std::string contents((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::string parseError;
    auto doc = ParseJson(contents, &parseError);
    if (!doc || !doc->IsArray()) return;
    for (const SerialValue& e : doc->Elements()) {
        if (e.IsString()) m_recentScenes.emplace_back(e.AsString());
    }
}

void EditorScreen::SaveRecentScenes() const {
    const std::filesystem::path store = RecentScenesStorePath();
    std::error_code ec;
    std::filesystem::create_directories(store.parent_path(), ec);
    SerialValue arr = SerialValue::MakeArray();
    for (const std::filesystem::path& p : m_recentScenes) arr.PushBack(SerialValue{p.string()});
    const std::filesystem::path temp = store.string() + ".tmp";
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        if (!out || !(out << WriteJson(arr, true))) return;
    }
    std::filesystem::rename(temp, store, ec);
    if (ec) std::filesystem::remove(temp, ec);
}

void EditorScreen::RegisterRecentScene(const std::filesystem::path& path) {
    if (!m_recentScenesLoaded) LoadRecentScenes();
    std::error_code ec;
    const std::filesystem::path abs = std::filesystem::absolute(path, ec);
    // Move to front, de-duplicating by normalized path.
    m_recentScenes.erase(std::remove_if(m_recentScenes.begin(), m_recentScenes.end(),
                                        [&](const std::filesystem::path& p) {
                                            return std::filesystem::absolute(p, ec).lexically_normal() ==
                                                   abs.lexically_normal();
                                        }),
                         m_recentScenes.end());
    m_recentScenes.insert(m_recentScenes.begin(), abs);
    if (m_recentScenes.size() > 15) m_recentScenes.resize(15);
    SaveRecentScenes();
}

void EditorScreen::DrawSceneThumb(Slate::Context& ui, const Rect& r, SceneTemplate type) {
    auto& dl = ui.drawList();
    ui.PushClip(r);
    const bool lit = type != SceneTemplate::Empty;
    if (lit) {
        // Sky gradient + a ground strip: reads as a tiny 3D scene preview.
        dl.AddRectFilledGradient(r, Color{92, 132, 186, 255}, Color{188, 206, 224, 255});
        const f32 horizon = r.y + r.h * 0.64f;
        dl.AddRectFilled({r.x, horizon, r.w, r.Bottom() - horizon}, Color{74, 92, 68, 255});
        dl.AddRectFilled({r.x, horizon, r.w, 2.0f}, Color{60, 74, 56, 255});
        // Sun / directional light, top-right.
        dl.AddCircleFilled({r.Right() - r.w * 0.22f, r.y + r.h * 0.26f}, r.h * 0.11f,
                           Color{255, 236, 170, 255});
    } else {
        // Empty: a flat dark panel with a faint grid.
        dl.AddRectFilled(r, Color{34, 36, 42, 255});
        const Color grid{255, 255, 255, 20};
        for (int i = 1; i < 4; ++i) {
            const f32 gx = r.x + r.w * static_cast<f32>(i) / 4.0f;
            const f32 gy = r.y + r.h * static_cast<f32>(i) / 4.0f;
            dl.AddLine({gx, r.y}, {gx, r.Bottom()}, grid);
            dl.AddLine({r.x, gy}, {r.Right(), gy}, grid);
        }
    }
    const f32 cx = r.x + r.w * 0.5f, cy = r.y + r.h * 0.5f;
    const f32 glyph = std::min(r.w, r.h) * 0.3f;
    auto iconBox = [&](f32 ox, f32 oy) {
        return Rect{cx + ox - glyph * 0.5f, cy + oy - glyph * 0.5f, glyph, glyph};
    };
    switch (type) {
        case SceneTemplate::Empty:
            Slate::DrawIcon(ui, iconBox(0, 0), Slate::Icon::Plus, Color{255, 255, 255, 120});
            break;
        case SceneTemplate::Basic:
            // A ground sphere (environment) centred on the horizon.
            Slate::DrawIcon(ui, iconBox(0, r.h * 0.08f), Slate::Icon::Sphere, Color{230, 236, 244, 255});
            break;
        case SceneTemplate::Advanced:
            Slate::DrawIcon(ui, iconBox(-r.w * 0.16f, r.h * 0.08f), Slate::Icon::Sphere,
                            Color{230, 236, 244, 255});
            Slate::DrawIcon(ui, iconBox(r.w * 0.18f, r.h * 0.10f), Slate::Icon::Camera,
                            Color{40, 44, 52, 255});
            break;
    }
    ui.PopClip();
}

void EditorScreen::DrawNewSceneDialog(Slate::Context& ui) {
    if (!m_showNewSceneDialog) return;
    const auto id = Slate::Context::ID("scene.new.modal");
    const Rect content = ui.BeginModal(id, "New Scene", {760.0f, 460.0f}, m_icons.tabDetails,
                                       true, false);
    Slate::Theme& t = ui.theme();

    struct Option {
        SceneTemplate type;
        const char* title;
        const char* desc;
        const char* contents[4];  // null-terminated list of contents
    };
    static const Option kOptions[3] = {
        {SceneTemplate::Empty, "Empty Scene",
         "A blank scene with nothing in it. Start from scratch and add your own "
         "actors, lights and environment.",
         {"No actors", nullptr, nullptr, nullptr}},
        {SceneTemplate::Basic, "Basic Scene",
         "A ready-to-light starting point: a sky & environment actor and a "
         "directional light so your objects are lit immediately.",
         {"Environment (sky)", "Directional Light", nullptr, nullptr}},
        {SceneTemplate::Advanced, "Advanced Scene",
         "A fuller setup for cinematic work: a camera, directional light, "
         "environment and a post-process volume for grading and effects.",
         {"Camera", "Directional Light", "Environment (sky)", "Post Process Volume"}},
    };

    // --- Left: a column of selectable scene thumbnails with names underneath. ---
    const f32 gap = 16.0f;
    const f32 leftW = content.w * 0.54f;
    const f32 availH = content.h;
    const f32 cardGap = 12.0f;
    const f32 cardH = (availH - cardGap * 2.0f) / 3.0f;
    const f32 nameH = 24.0f;
    for (int i = 0; i < 3; ++i) {
        const Option& o = kOptions[i];
        const Rect card{content.x, content.y + static_cast<f32>(i) * (cardH + cardGap), leftW, cardH};
        const bool selected = m_newSceneSelection == o.type;
        const bool hovered = card.Contains(ui.mouse());
        ui.PanelRoundedBordered(card, hovered || selected ? t.cardHover : t.cardBg,
                                selected ? t.accent : t.panelBorder, t.rounding);
        const Rect thumb{card.x + 8.0f, card.y + 8.0f, card.h - 16.0f, card.h - 16.0f};
        DrawSceneThumb(ui, thumb, o.type);
        ui.LabelIn({thumb.Right() + 12.0f, card.y, card.Right() - thumb.Right() - 20.0f,
                    card.h - nameH},
                   o.title, selected ? t.text : t.text, Align::Left, true);
        ui.LabelIn({thumb.Right() + 12.0f, card.Bottom() - nameH - 6.0f,
                    card.Right() - thumb.Right() - 20.0f, nameH},
                   o.type == SceneTemplate::Empty ? "Empty" : (o.type == SceneTemplate::Basic ? "Basic" : "Advanced"),
                   t.textDim, Align::Left);
        // Clicking the card selects it (Create commits the selection).
        if (hovered && ui.mousePressed(0)) m_newSceneSelection = o.type;
    }

    // --- Right: detail panel for the selected scene (large preview + details). ---
    const Option& sel = kOptions[static_cast<int>(m_newSceneSelection)];
    const Rect detail{content.x + leftW + gap, content.y, content.w - leftW - gap, content.h};
    ui.PanelRoundedBordered(detail, t.surface0, t.panelBorder, t.rounding);
    const f32 pad = 14.0f;
    const Rect preview{detail.x + pad, detail.y + pad, detail.w - pad * 2.0f,
                       (detail.w - pad * 2.0f) * 0.56f};
    ui.PanelRounded(preview, t.surface2, t.rounding);
    DrawSceneThumb(ui, preview.Inset(1.0f, 1.0f), m_newSceneSelection);
    f32 dy = preview.Bottom() + 12.0f;
    ui.LabelIn({detail.x + pad, dy, detail.w - pad * 2.0f, 24.0f}, sel.title, t.text, Align::Left,
               true);
    dy += 30.0f;
    // Word-wrapped description (Slate has no paragraph widget; wrap by metrics).
    {
        const Slate::Font& f = ui.uiFont();
        const f32 wrapW = detail.w - pad * 2.0f;
        const f32 lineH = f.LineHeight();
        std::string line, word;
        std::istringstream words(sel.desc);
        auto flush = [&] {
            if (!line.empty()) {
                ui.LabelIn({detail.x + pad, dy, wrapW, lineH}, line, t.textDim, Align::Left);
                dy += lineH;
                line.clear();
            }
        };
        while (words >> word) {
            const std::string candidate = line.empty() ? word : line + " " + word;
            if (f.Measure(candidate).x > wrapW && !line.empty()) {
                flush();
                line = word;
            } else {
                line = candidate;
            }
        }
        flush();
    }
    dy += 8.0f;
    ui.LabelIn({detail.x + pad, dy, detail.w - pad * 2.0f, 20.0f}, "Includes:", t.text);
    dy += 24.0f;
    for (const char* item : sel.contents) {
        if (!item) break;
        ui.LabelIn({detail.x + pad + 6.0f, dy, detail.w - pad * 2.0f - 6.0f, 20.0f},
                   std::string("- ") + item, t.textDim, Align::Left);
        dy += 22.0f;
    }

    // --- Footer buttons: Create (commits the selection) + Cancel. ---
    constexpr f32 buttonW = 110.0f, buttonH = Slate::Context::kModalButtonH;
    const f32 buttonY = content.Bottom() + ui.theme().space.lg +
                        (Slate::Context::kModalFooterH - buttonH) * 0.5f;
    const Rect create{content.Right() - buttonW, buttonY, buttonW, buttonH};
    const Rect cancel{create.x - buttonW - 8.0f, buttonY, buttonW, buttonH};
    if (ui.Button(id ^ 0x55u, cancel, "Cancel") || ui.ModalDismissed(id)) {
        m_showNewSceneDialog = false;
        ui.CloseModal();
    } else if (ui.PrimaryButton(id ^ 0x54u, create, "Create")) {
        const SceneTemplate chosen = m_newSceneSelection;
        m_showNewSceneDialog = false;
        ui.CloseModal();
        NewScene(chosen);
    }
    ui.EndModal();
}

void EditorScreen::DeleteAssetPath(const std::filesystem::path& path) {
    std::error_code ec;
    if (path.empty() || !std::filesystem::exists(path, ec)) return;
#ifdef _WIN32
    // Recycle Bin (recoverable), never a permanent delete. SHFileOperation
    // wants a double-NUL-terminated wide path list.
    std::wstring from = std::filesystem::absolute(path, ec).wstring();
    from.push_back(L'\0');
    from.push_back(L'\0');
    SHFILEOPSTRUCTW op{};
    op.wFunc = FO_DELETE;
    op.pFrom = from.c_str();
    op.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI;
    const int rc = SHFileOperationW(&op);
    if (rc != 0 || op.fAnyOperationsAborted) {
        LUMA_USER_ERROR("Content", "Could not delete '{}' (code {})",
                        ProjectRelative(path), rc);
        return;
    }
    LUMA_USER_INFO("Content", "Deleted '{}' (moved to the Recycle Bin)", ProjectRelative(path));
#else
    LUMA_USER_ERROR("Content", "Delete is only supported on Windows (no recycle bin)");
    return;
#endif
    m_assetRegistry.RemoveUnder(path.parent_path());
    m_assetRegistry.RefreshPath(path.parent_path());
    m_assetRegistry.Scan();
}

void EditorScreen::RevealInExplorer(const std::filesystem::path& path) {
#ifdef _WIN32
    std::error_code ec;
    const std::filesystem::path abs = std::filesystem::absolute(path, ec);
    std::wstring args = std::filesystem::is_directory(abs, ec)
                            ? L"\"" + abs.wstring() + L"\""
                            : L"/select,\"" + abs.wstring() + L"\"";
    ShellExecuteW(nullptr, L"open", L"explorer.exe", args.c_str(), nullptr,
                  SW_SHOWNORMAL);
#else
    (void)path;
#endif
}

}  // namespace Luma
