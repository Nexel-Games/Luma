#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <optional>
#include "Luma/Graphics/GraphicsSettings.h"
#include "Luma/Profiling/FrameLimiter.h"
#include <string>
#include <thread>
#include <vector>

#include "Luma/Core/Application.h"
#include "Luma/Core/Config.h"
#include "Luma/Core/EngineLoop.h"
#include "Luma/Core/Events.h"
#include "Luma/Core/Log.h"
#include "Luma/Core/Types.h"
#include "Luma/Core/Version.h"
#include "Luma/Material/MaterialLibrary.h"
#include "Luma/Math/MathUtils.h"
#include "Luma/Platform/Window.h"
#include "Luma/Renderer/DeferredSceneView.h"
#include "Luma/RHI/Renderer.h"
#include "Luma/RHI/VulkanRenderer.h"
#include "Luma/SceneRender/RuntimeSceneView.h"
#include "Luma/API/Context.h"
#include "Luma/Asset/AssetPath.h"
#include "Luma/Asset/AssetRegistry.h"
#include "Luma/Asset/LumaMesh.h"
#include "Luma/CRXSH/Engine/PhysicsRegistration.h"
#include "Luma/Input/Engine/InputComponent.h"
#include "Luma/Input/Engine/InputSceneSystem.h"
#include "Luma/Audio/AudioEngine.h"
#include "Luma/Audio/AudioSceneSystem.h"
#include "Luma/Input/Runtime/CursorControl.h"
#include "Luma/Input/Runtime/InputState.h"
#include "Luma/Input/Runtime/KeyActionMap.h"
#include "Luma/Packaging/BootConfig.h"
#include "Luma/Platform/Process.h"
#include "Luma/Plugins/ModuleManager.h"
#include "Luma/Plugins/PluginManager.h"
#include "Luma/Project/Project.h"
#include "Luma/Scene/AnimationBlueprintSystem.h"
#include "Luma/Scene/ComponentRegistry.h"
#include "Luma/Scene/Components.h"
#include "Luma/Scene/SceneSerializer.h"
#include "Luma/Scene/SceneSystems.h"
#include "Luma/XGraph/Runtime/XGraphSceneSystem.h"
#include "Luma/Project/Project.h"
#include "Luma/VFS/Path.h"
#include "Luma/VFS/VFS.h"
#include "Luma/Asset/LumaTextureFormat.h"
#include "Luma/Scene/Scene.h"
#include "Luma/UI/CanvasAsset.h"
#include "Luma/UI/CanvasRenderer.h"
#include "Luma/UI/RuntimeFontProvider.h"
#include "Luma/UI/Scene/CanvasSceneRegistration.h"
#include "Luma/UI/Scene/CanvasSceneSystem.h"

#include <fstream>
#include <string_view>
#include <unordered_map>

#include "SandboxLayer.h"

using namespace Luma;

namespace {

// Loads Engine.ini through the VFS. The Engine root is auto-detected at
// startup (env var, exe parent, or by walking up from CWD looking for the
// repo's CMakeLists.txt). Returns a default Config if the file is missing.
Config LoadEngineConfig() {
    Config cfg;
    auto& vfs = VFS::VFS::Global();
    Luma::VFS::Path iniPath(Luma::VFS::Root::Config, "Engine.ini");
    if (auto text = vfs.ReadText(iniPath)) {
        if (cfg.LoadFromString(*text)) {
            LUMA_LOG_INFO("Boot", "loaded config: {}", iniPath.ToString());
            return cfg;
        }
        LUMA_LOG_WARN("Boot", "failed to parse {}; using built-in defaults",
                      iniPath.ToString());
    } else {
        LUMA_LOG_WARN("Boot", "{} not found; using built-in defaults",
                      iniPath.ToString());
    }
    return cfg;
}

}  // namespace

int main(int argc, char** argv) {
    Log::Init(LogLevel::Trace);

    // Packaged build: when launched with no --project, a cooked boot manifest
    // (LumaBoot.json) next to the exe makes this a standalone game. Pin the
    // engine root to the exe directory BEFORE the VFS bootstraps, so Engine/,
    // Config/ and Content/ mount from the package instead of a source tree.
    std::optional<Packaging::BootConfig> bootConfig;
    std::filesystem::path bootProjectFile;
    if (argc == 1) {
        const std::filesystem::path exeDir = Luma::ExecutablePath().parent_path();
        const std::filesystem::path manifest = exeDir / Packaging::kBootManifestName;
        if (std::filesystem::is_regular_file(manifest)) {
            std::string bootErr;
            bootConfig = Packaging::ReadBootConfigFile(manifest, &bootErr);
            if (bootConfig) {
                bootProjectFile = exeDir / bootConfig->project;
#if defined(_WIN32)
                _putenv_s("LUMA_ENGINE_ROOT", exeDir.string().c_str());
#else
                setenv("LUMA_ENGINE_ROOT", exeDir.string().c_str(), 1);
#endif
            } else {
                LUMA_LOG_ERROR("Boot", "invalid boot manifest ({}); ignoring", bootErr);
            }
        }
    }

    // Touch the VFS first so it mounts Engine/ before anything else needs it.
    auto& vfs = Luma::VFS::VFS::Global();
    LUMA_LOG_INFO("Boot", "engine root: {}",
                  vfs.IsMounted(Luma::VFS::Root::Engine)
                      ? vfs.RootPath(Luma::VFS::Root::Engine).string()
                      : "<unmounted>");

    // Make sure the log directory exists under the Saved root.
    if (vfs.IsMounted(Luma::VFS::Root::Saved)) {
        vfs.CreateDirectories(Luma::VFS::Path(Luma::VFS::Root::Saved, "Logs"));
    }
    Log::AddSink(Log::MakeFileSink("Saved/Logs/Luma.log"));

    LUMA_LOG_INFO("Boot", "starting {}", EngineVersionString());

    Graphics::GraphicsSettings graphics;
    std::optional<Project> project;
    if (argc > 1) {
        if (argc != 3 || std::string_view(argv[1]) != "--project" ||
            !std::filesystem::is_regular_file(argv[2])) {
            LUMA_LOG_ERROR("Boot", "Expected --project <existing project file>");
            return 2;
        }
        std::string projectError;
        project = Project::Load(std::filesystem::absolute(argv[2]), &projectError);
        if (!project) {
            LUMA_LOG_ERROR("Boot", "Could not load project '{}': {}", argv[2], projectError);
            return 3;
        }
        const auto root = project->RootDir();
        vfs.Mount(VFS::Root::Project, root);
        std::string error;
        if (!Graphics::LoadFromConfigDir(root / "Config", graphics, &error))
            LUMA_LOG_WARN("Graphics", "{}", error);
    } else if (bootConfig && !bootProjectFile.empty()) {
        // Standalone game: mount the cooked project and load its graphics config.
        const auto root =
            VFS::ProjectRootFromFile(std::filesystem::absolute(bootProjectFile));
        vfs.Mount(VFS::Root::Project, root);
        std::string gfxError;
        if (!Graphics::LoadFromConfigDir(root / "Config", graphics, &gfxError))
            LUMA_LOG_WARN("Graphics", "{}", gfxError);
        std::string projError;
        project = Project::Load(bootProjectFile, &projError);
        if (project) {
            LUMA_LOG_INFO("Boot", "packaged project '{}'; startup scene: {}", project->Name(),
                          project->StartupScenePath().string());
        } else {
            LUMA_LOG_ERROR("Boot", "cannot load packaged project {}: {}",
                           bootProjectFile.string(), projError);
        }
    }

    Plugins::PluginManager plugins(Plugins::CompiledPluginTable::Global());
    Plugins::ModuleManager modules;
    AssetPathResolver assetPaths;
    {
        std::vector<std::filesystem::path> roots;
        if (vfs.IsMounted(VFS::Root::Engine)) {
            roots.push_back(vfs.RootPath(VFS::Root::Engine).parent_path() / "Plugins");
        }
        plugins.Discover(roots);
        std::vector<std::string> enabled;
        for (const auto& status : plugins.Statuses()) {
            if (status.manifest.enabledByDefault) enabled.push_back(status.manifest.id);
        }
        plugins.RestrictEnabled(enabled);
        if (vfs.IsMounted(VFS::Root::Content)) {
            if (auto real = vfs.TryResolve(VFS::Path(VFS::Root::Content, "Engine"))) {
                assetPaths.SetEngineRoot(*real);
            }
        }
        Plugins::PluginHostServices host;
        host.components = &Components();
        host.sceneSystems = &SceneSystems();
        plugins.SetHostServices(host);
        plugins.MountContentAndConfig(&assetPaths, nullptr);
        plugins.StartAll(Plugins::PluginHostKind::Runtime);
        modules.SetHostServices(host);
        modules.SetTarget(Plugins::PluginTarget::Game);
        modules.SetActivePlugins(plugins.LoadableDescriptors());
        modules.LoadAllPhases();
        plugins.ApplyModuleStatuses(modules);
    }

    // Asset registry over the project's Assets/ folder: XGraph and the Animation
    // Blueprint system resolve virtual paths and skeleton GUIDs through it, the
    // same way the editor does, so a standalone run drives gameplay identically.
    AssetRegistry assetRegistry;
    if (project) {
        // Resolve /Game/ virtual paths against the project's Assets/ folder (the
        // editor does the same); without this, meshes/animations/graphs the scene
        // references by /Game/... cannot be found.
        assetPaths.SetGameRoot(project->AssetsDir());
        std::error_code ec;
        if (std::filesystem::exists(project->AssetsDir(), ec))
            assetRegistry.AddRoot(project->AssetsDir());
        if (!assetRegistry.Roots().empty()) {
            assetRegistry.Scan();
            LUMA_LOG_INFO("Boot", "asset registry: {} entries", assetRegistry.Size());
        }
    }

    // Gameplay scene systems the runtime host owns, mirroring the editor's Play
    // registrations (join the next play session; register before SceneRunner::Begin).
    // XGraph drives every actor's Blueprint (BeginPlay/Tick/EndPlay), including the
    // pure-XGraph third-person spring-arm camera rig.
    XGraph::XGraphSystemServices xgraphServices;
    xgraphServices.resolveGraph = [&assetPaths](std::string_view virtualPath) {
        return assetPaths.ToFile(virtualPath, {"lxgraph"});
    };
    xgraphServices.configureApi = [&assetRegistry, &project](API::ApiContext& api) {
        api.SetAssetRegistry(&assetRegistry);
        api.SetProject(project ? &*project : nullptr);
    };
    RegistrationToken xgraphSystem =
        XGraph::RegisterXGraphSystem(SceneSystems(), std::move(xgraphServices));

    // Animation Blueprint: compiles each actor's ABP, feeds Speed/IsMoving from its
    // CharacterController, and writes the pose override — the same engine code the
    // editor runs for Play.
    AnimationBlueprintSystemServices animServices;
    animServices.resolveSkeletalMesh = [&assetPaths](std::string_view p) { return assetPaths.ToFile(p, {"lskmesh"}); };
    animServices.resolveBlueprint = [&assetPaths](std::string_view p) { return assetPaths.ToFile(p, {"labg"}); };
    animServices.resolveAnimation = [&assetPaths](std::string_view p) { return assetPaths.ToFile(p, {"lanim"}); };
    animServices.resolveSkeletonAsset =
        [&assetRegistry](const AssetId& id) -> std::optional<std::filesystem::path> {
        const AssetData* asset = assetRegistry.LookupByMetadataGuid(id);
        if (asset == nullptr) asset = assetRegistry.Lookup(id);
        if (asset == nullptr) return std::nullopt;
        return asset->packagePath;
    };
    RegistrationToken animSystem =
        RegisterAnimationBlueprintSystem(SceneSystems(), std::move(animServices));

    // Native Input: register the Input component (so the scene deserializes it)
    // and the play-mode input system that loads each entity's .linput, evaluates
    // it from the real devices, and publishes actions for the controller graph.
    RegistrationToken inputComponentReg = Input::RegisterInputComponent(Components());
    Input::InputSceneSystemServices inputServices;
    inputServices.resolveInputAsset = [&assetPaths](std::string_view p) {
        return assetPaths.ToFile(p, {"linput"});
    };
    RegistrationToken inputSystem =
        Input::RegisterInputSceneSystem(SceneSystems(), std::move(inputServices));

    // Native Audio: the process-wide runtime engine (device + mixer) and the
    // play-mode system that starts Play-On-Wake AudioSources, spatializes 3D
    // voices against the listener, applies the project mixer, and stops voices on
    // end — the same engine code the editor runs in PIE. The engine degrades
    // gracefully to silent no-ops when no audio device is available.
    Audio::AudioEngine audioEngine;
    {
        std::string audioError;
        if (!audioEngine.Init(Audio::AudioEngineConfig{}, &audioError)) {
            LUMA_LOG_WARN("Audio", "Runtime audio engine unavailable: {}", audioError);
        }
    }
    Audio::AudioSceneSystemServices audioServices;
    audioServices.engine = &audioEngine;
    audioServices.resolveSound = [&assetPaths](std::string_view p)
        -> std::optional<std::filesystem::path> {
        return assetPaths.ToFile(p, {"wav", "ogg", "mp3", "flac", "laudio"});
    };
    audioServices.resolveMixer = [&assetPaths](std::string_view p)
        -> std::optional<std::filesystem::path> {
        return assetPaths.ToFile(p, {"lmix"});
    };
    RegistrationToken audioSystem =
        Audio::RegisterAudioSceneSystem(SceneSystems(), std::move(audioServices));

    // Native Physics (CRXSH): register the physics components (so the scene
    // deserializes RigidBody and colliders) and the play-mode scene system that
    // builds kernel bodies/colliders and steps the world — the same engine code
    // the editor runs in PIE, so a standalone run simulates identically. The
    // mesh resolver loads imported static meshes (.lmesh) for mesh colliders
    // (convex-hull and concave triangle-mesh).
    auto physicsMeshResolver = [&assetPaths](const std::string& virtualPath,
                                             std::vector<Math::Vec3>& outPositions,
                                             std::vector<u32>& outIndices) -> bool {
        const auto file = assetPaths.ToFile(virtualPath, {"lmesh"});
        if (!file) return false;
        std::optional<LumaMeshData> md = LumaMeshIO::ReadMesh(*file);
        if (!md || md->vertices.empty() || md->indices.empty()) return false;
        outPositions.clear();
        outPositions.reserve(md->vertices.size());
        for (const LumaVertex& v : md->vertices) outPositions.push_back(v.position);
        outIndices = md->indices;
        return true;
    };
    RegistrationSet physicsRegistrations =
        RegisterCrxshPhysics(Math::Vec3{0.0f, -9.81f, 0.0f}, std::move(physicsMeshResolver));

    // Components must be registered by runtime plugins before deserializing;
    // otherwise the serializer correctly preserves them as unresolved data but
    // the game cannot execute their systems.
    Scene authoringScene;
    if (project) {
        const auto startupScene = project->StartupScenePath();
        std::string sceneError;
        if (!std::filesystem::is_regular_file(startupScene) ||
            !SceneSerializer::LoadFromFile(authoringScene, startupScene, &sceneError)) {
            LUMA_LOG_ERROR("Boot", "Could not load startup scene '{}': {}", startupScene.string(), sceneError);
            return 4;
        }
        LUMA_LOG_INFO("Boot", "loaded startup scene '{}'", startupScene.string());
    }

    Config cfg = LoadEngineConfig();

    ApplicationSpec spec;
    spec.name = cfg.GetString("Application.name", "Luma Engine");
    spec.width = static_cast<u32>(cfg.GetInt("Window.width", 1280));
    spec.height = static_cast<u32>(cfg.GetInt("Window.height", 720));

    Application app(spec);

    WindowProps props;
    props.title = cfg.GetString("Window.title", spec.name);
    props.width = spec.width;
    props.height = spec.height;

    std::unique_ptr<Window> window = Window::Create(props);

    RendererConfig rendererConfig;
    rendererConfig.appName = spec.name;
    if (argc == 1 && !bootConfig) graphics.display.vsync = cfg.GetBool("Window.vsync", true);
    rendererConfig.presentMode = Graphics::EffectivePresentMode(graphics.display);
    rendererConfig.maxAnisotropy = graphics.rendering.maxAnisotropy;
    rendererConfig.textureMipBias = graphics.rendering.textureMipBias;
    std::unique_ptr<Renderer> renderer =
        CreateVulkanRenderer(*window, rendererConfig);
    renderer->SetClearColor(ClearColor{0.10f, 0.12f, 0.16f, 1.0f});

    // World rendering: the deferred scene renderer (owned by the Vulkan backend)
    // draws the running scene into an offscreen image we then composite to the
    // swapchain as a fullscreen quad, with the screen-space Canvas HUD on top.
    // The MaterialSceneBridge resolves/compiles materials and uploads meshes the
    // same way the editor does (shared Luma::SceneRender module).
    Material::MaterialLibrary materials(assetPaths);
    SceneRender::MaterialSceneBridge sceneBridge;
    std::vector<SceneInstance> sceneInstances;
    std::vector<SceneLight> sceneLights;
    f64 sceneTime = 0.0;

    // Current drawable size, kept in step with the window so screen-space UI
    // canvases are laid out against the real viewport each frame.
    u32 viewportW = spec.width;
    u32 viewportH = spec.height;

    // Route events to the app, feed resizes to the renderer, and mirror raw
    // keyboard/mouse into the runtime input state so gameplay (the character
    // controller, the pure-XGraph spring-arm camera) can poll it. This is a
    // pure-runtime host, so play is always active: no edit-vs-play gating.
    window->SetEventCallback([&app, &renderer, &viewportW, &viewportH](Event& e) {
        app.OnEvent(e);
        EventDispatcher dispatcher(e);
        dispatcher.Dispatch<WindowResizeEvent>([&](WindowResizeEvent& r) {
            renderer->OnResize(r.Width(), r.Height());
            viewportW = r.Width();
            viewportH = r.Height();
            return false;
        });
        dispatcher.Dispatch<MouseMovedEvent>([&](MouseMovedEvent& m) {
            Input::Runtime().OnMouseMove(m.X(), m.Y());
            return false;
        });
        dispatcher.Dispatch<MouseButtonPressedEvent>([&](MouseButtonPressedEvent& m) {
            Input::Runtime().OnMouseButton(m.Button(), true);
            return false;
        });
        dispatcher.Dispatch<MouseButtonReleasedEvent>([&](MouseButtonReleasedEvent& m) {
            Input::Runtime().OnMouseButton(m.Button(), false);
            return false;
        });
        dispatcher.Dispatch<MouseScrolledEvent>([&](MouseScrolledEvent& m) {
            Input::Runtime().OnScroll(m.OffsetY());
            return false;
        });
        dispatcher.Dispatch<KeyPressedEvent>([&](KeyPressedEvent& k) {
            Input::Runtime().OnKey(k.Keycode(), true);
            return false;
        });
        dispatcher.Dispatch<KeyReleasedEvent>([&](KeyReleasedEvent& k) {
            Input::Runtime().OnKey(k.Keycode(), false);
            return false;
        });
        dispatcher.Dispatch<WindowLostFocusEvent>([&](WindowLostFocusEvent&) {
            Input::Runtime().Reset();  // drop held keys so nothing sticks on refocus
            return false;
        });
    });

    // --- Runtime UI: screen-space Canvas rendering -------------------------
    // The CanvasSceneSystem instantiates screen-space CanvasComponents when play
    // begins; this app resolves their assets, textures and fonts and submits the
    // built geometry through Renderer::DrawUI each frame.
    UI::RuntimeFontProvider canvasFonts(*renderer,
        [&assetPaths, &vfs](std::string_view asset) -> std::filesystem::path {
            if (asset.empty()) {
                return vfs.TryResolve(VFS::Path(VFS::Root::Content,
                           "Editor/Fonts/RedHatDisplay/RedHatDisplay-VariableFont_wght.ttf"))
                    .value_or(std::filesystem::path{});
            }
            return assetPaths.ToFile(asset, {"ttf", "otf"}).value_or(std::filesystem::path{});
        });

    // Loads cooked .ltex textures referenced by canvas images (RGBA8/sRGBA8).
    // Other source formats are an editor-only convenience and resolve to blank.
    UI::CanvasRenderer::TextureResolver canvasTexture =
        [&assetPaths, &renderer, cache = std::unordered_map<std::string, TextureHandle>{}](
            std::string_view path) mutable -> TextureHandle {
        if (path.empty()) return 0;
        const auto file = assetPaths.ToFile(path, {"ltex"});
        if (!file) return 0;
        const std::string key = file->generic_string();
        if (auto it = cache.find(key); it != cache.end()) return it->second;
        TextureHandle handle = 0;
        std::ifstream stream(*file, std::ios::binary);
        LumaTextureHeader header{};
        if (stream.read(reinterpret_cast<char*>(&header), sizeof(header)) &&
            std::string_view(header.magic, sizeof(header.magic)) == "LTEX" &&
            header.version == 1 && header.arraySize == 1 && header.depth == 1 &&
            header.width > 0 && header.height > 0 && header.width <= 8192 &&
            header.height <= 8192) {
            const auto format = static_cast<TextureFormat>(header.format);
            const auto bytes = static_cast<usize>(header.width) * header.height * 4;
            if ((format == TextureFormat::RGBA8 || format == TextureFormat::SRGBA8) &&
                bytes <= header.totalSize) {
                std::vector<u8> pixels(bytes);
                if (stream.read(reinterpret_cast<char*>(pixels.data()),
                                static_cast<std::streamsize>(bytes)))
                    handle = renderer->CreateTexture(header.width, header.height, pixels.data());
            }
        }
        cache.emplace(key, handle);
        return handle;
    };

    CanvasSceneSystem::AssetLoader canvasLoader =
        [&assetPaths](std::string_view virtualPath) -> std::shared_ptr<const UI::CanvasAsset> {
        std::string path(virtualPath);
        if (path.ends_with(".lcanvas")) path.resize(path.size() - 8);
        const auto file = assetPaths.ToFile(path, {"lcanvas"});
        if (!file) return nullptr;
        auto asset = std::make_shared<UI::CanvasAsset>();
        std::string error;
        if (!UI::CanvasSerializer::LoadFromFile(*asset, *file, &error)) return nullptr;
        return asset;
    };
    // Join the next play session (must register before SceneRunner::Begin).
    RegistrationToken canvasSystem = RegisterCanvasSystem(std::move(canvasLoader));

    SceneRunner sceneRunner;
    if (project) {
        std::string sceneError;
        if (!sceneRunner.Begin(authoringScene, {}, &sceneError)) {
            LUMA_LOG_ERROR("Boot", "Could not start scene '{}': {}", project->StartupScene(), sceneError);
            return 5;
        }
        Input::Runtime().Reset();  // no held keys/stale mouse delta leak into the run
    }
    app.PushLayer(std::make_unique<SandboxLayer>());

    LUMA_LOG_INFO("Boot", "entering main loop");
    // Headless verification: LUMA_SANDBOX_CAPTURE=<png> captures the composited
    // swapchain (world + HUD) on frame LUMA_SANDBOX_CAPTURE_FRAME (default 90, to
    // let shaders compile and the first animation pose settle), then exits. Lets
    // a standalone run be checked without a human at the window.
    // Verification aid: LUMA_SANDBOX_HOLD_KEY=<GLFW keycode> holds that key down
    // every frame (e.g. 87 = W), so a headless run can exercise the input asset ->
    // controller graph -> movement path without a human at the keyboard.
    const char* holdKeyEnv = std::getenv("LUMA_SANDBOX_HOLD_KEY");
    const i32 holdKey = holdKeyEnv ? std::atoi(holdKeyEnv) : -1;
    // LUMA_SANDBOX_LOOK_DX=<pixels/frame> injects a steady horizontal mouse delta
    // so a headless run can exercise the "Look" action -> spring-arm camera orbit.
    const char* lookDxEnv = std::getenv("LUMA_SANDBOX_LOOK_DX");
    const f32 lookDx = lookDxEnv ? static_cast<f32>(std::atof(lookDxEnv)) : 0.0f;
    f32 lookAccumX = 0.0f;
    const char* capturePath = std::getenv("LUMA_SANDBOX_CAPTURE");
    u64 captureFrame = 90;
    if (const char* cf = std::getenv("LUMA_SANDBOX_CAPTURE_FRAME")) {
        captureFrame = std::strtoull(cf, nullptr, 10);
    }
    u64 totalFrames = 0;
    FrameClock clock;
    Profiling::FrameLimiter limiter;
    f32 fpsAccum = 0.0f;
    int frames = 0;
    while (app.IsRunning() && !window->ShouldClose()) {
        window->PollEvents();
        if (capturePath && totalFrames == captureFrame) renderer->CaptureFrame(capturePath);

        Timestep dt = clock.Tick();
        app.RunOneFrame(dt);

        // Roll this frame's input so gameplay (the input system, the XGraph camera
        // and controller) sees fresh pressed-edges and mouse delta, then tick.
        // A character with an InputComponent is driven entirely by its .linput +
        // controller graph (Add Movement Input); the default-binding feed below is
        // only a fallback for player characters that have no input asset authored.
        if (holdKey >= 0) Input::Runtime().OnKey(holdKey, true);
        if (lookDx != 0.0f) { lookAccumX += lookDx; Input::Runtime().OnMouseMove(lookAccumX, 0.0f); }
        // Poll connected gamepads once per frame and feed them into the runtime
        // before rolling the frame, so a packaged game is controller-ready.
        {
            GamepadSnapshot pads[GamepadSnapshot::kMaxGamepads];
            const int n = window->PollGamepads(pads, GamepadSnapshot::kMaxGamepads);
            Input::FeedGamepads(pads, n);
        }
        Input::Runtime().NewFrame();
        if (Scene* play = sceneRunner.PlayScene()) {
            const Input::KeyActionMap& keymap = Input::KeyActionMap::Default();
            const f32 forward = keymap.Axis(Input::Runtime(), "MoveForward");
            const f32 right = keymap.Axis(Input::Runtime(), "MoveRight");
            for (Entity entity : play->Registry().view<CharacterControllerComponent>()) {
                auto& controller = play->Registry().get<CharacterControllerComponent>(entity);
                if (!controller.playerControlled) continue;
                if (play->Registry().all_of<Input::InputComponent>(entity)) continue;
                controller.inputForward = std::clamp(forward, -1.0f, 1.0f);
                controller.inputRight = std::clamp(right, -1.0f, 1.0f);
            }
        }
        sceneRunner.Tick(dt.Seconds());

        // Apply the gameplay-requested cursor state (Set Cursor Visible / Set
        // Input Mode nodes) to the window: a captured cursor is hidden and
        // reports relative motion for mouse-look.
        window->SetPointerLocked(Input::DesiredCursor().pointerLocked);

        // World render: draw the running scene through its primary camera into
        // the deferred renderer's offscreen snapshot, then composite it to the
        // swapchain as a fullscreen quad below the Canvas HUD.
        constexpr u64 kSceneSnapshotKey = 1;
        TextureHandle sceneTex = 0;
        SceneRenderer* sceneRenderer = renderer->GetSceneRenderer();
        if (Scene* play = sceneRunner.PlayScene(); play && sceneRenderer) {
            Entity camera = kNullEntity;
            auto camView = play->Registry().view<const CameraComponent, const TransformComponent>();
            for (Entity e : camView) {
                if (camView.get<const CameraComponent>(e).primary) { camera = e; break; }
                if (camera == kNullEntity) camera = e;
            }
            if (camera != kNullEntity) {
                const u32 vw = viewportW ? viewportW : 1;
                const u32 vh = viewportH ? viewportH : 1;
                SceneView view;
                SceneRender::BuildRuntimeSceneView(*play, sceneBridge, *sceneRenderer, materials,
                                                   &assetRegistry, sceneInstances, sceneLights, view);

                const auto& tf = play->Registry().get<const TransformComponent>(camera);
                const auto& cam = play->Registry().get<const CameraComponent>(camera);
                const f32 aspect = static_cast<f32>(vw) / static_cast<f32>(vh);
                const Math::Mat4 world = tf.Matrix();
                const Math::Mat4 viewMatrix = Math::Inverse(world);
                view.view = viewMatrix;
                view.fovYRadians = Math::Radians(cam.fovYDegrees);
                view.nearZ = cam.nearZ;
                view.farZ = cam.farZ;

                Renderer2::DeferredSceneView dv;
                dv.cameraPosition = tf.position;
                dv.cameraDirection =
                    Math::Normalize(Math::Vec3(-world.m[8], -world.m[9], -world.m[10]));
                dv.viewMatrix = viewMatrix;
                dv.projectionMatrix = cam.ProjectionMatrix(aspect);
                dv.viewProjectionMatrix = dv.projectionMatrix * viewMatrix;
                dv.fov = Math::Radians(cam.fovYDegrees);
                dv.nearPlane = cam.nearZ;
                dv.farPlane = cam.farZ;
                dv.width = vw;
                dv.height = vh;
                sceneTime += std::clamp(static_cast<f64>(dt.Seconds()), 0.0, 0.25);
                dv.time = static_cast<f32>(sceneTime);
                dv.deltaTime = std::clamp(static_cast<f32>(dt.Seconds()), 0.0f, 0.25f);
                dv.sceneData = &view;
                dv.lightingParams = &view.lighting;

                sceneTex = renderer->RenderSceneSnapshot(dv, kSceneSnapshotKey);
            }
        }

        if (renderer->BeginFrame()) {
            // Composite the world image first (fullscreen quad), then the
            // screen-space HUD/overlay canvases on top.
            if (sceneTex != 0) {
                const f32 w = static_cast<f32>(viewportW);
                const f32 h = static_cast<f32>(viewportH);
                const UIVertex quad[4] = {
                    {0.0f, 0.0f, 0.0f, 0.0f, 0xFFFFFFFFu},
                    {w, 0.0f, 1.0f, 0.0f, 0xFFFFFFFFu},
                    {w, h, 1.0f, 1.0f, 0xFFFFFFFFu},
                    {0.0f, h, 0.0f, 1.0f, 0xFFFFFFFFu},
                };
                const u32 quadIdx[6] = {0, 1, 2, 0, 2, 3};
                const UIDrawCommand cmd{0, 6, sceneTex, 0.0f, 0.0f, w, h};
                UIDrawData bg;
                bg.vertices = quad;
                bg.vertexCount = 4;
                bg.indices = quadIdx;
                bg.indexCount = 6;
                bg.commands = &cmd;
                bg.commandCount = 1;
                bg.displayWidth = w;
                bg.displayHeight = h;
                renderer->DrawUI(bg);
            }
            if (Scene* play = sceneRunner.PlayScene()) {
                if (CanvasSceneSystem* ui = ActiveCanvasSystem(*play)) {
                    ui->RenderScreenSpace(*play, *renderer,
                                          {static_cast<f32>(viewportW),
                                           static_cast<f32>(viewportH)},
                                          canvasTexture, &canvasFonts);
                }
            }
            renderer->EndFrame();
        }

        if (capturePath && totalFrames == captureFrame) {
            LUMA_LOG_INFO("Boot", "captured frame {} -> {}; exiting", totalFrames, capturePath);
            break;
        }
        ++totalFrames;

        fpsAccum += dt.Seconds();
        ++frames;
        if (fpsAccum >= 1.0f) {
            LUMA_LOG_TRACE("Perf", "{} fps ({:.2f} ms/frame)", frames,
                           (fpsAccum / static_cast<f32>(frames)) * 1000.0f);
            fpsAccum = 0.0f;
            frames = 0;
        }

        limiter.Wait(Graphics::EffectiveFrameRateLimit(graphics.display,
                          window->IsFocused() && !window->IsMinimized()));
    }

    LUMA_LOG_INFO("Boot", "main loop exited; shutting down");
    modules.ShutdownAll();
    plugins.ShutdownAll();
    renderer->WaitIdle();
    renderer.reset();
    window.reset();
    Log::Shutdown();
    return 0;
}
