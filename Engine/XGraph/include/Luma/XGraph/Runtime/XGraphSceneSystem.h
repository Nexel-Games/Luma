#pragma once

#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string_view>
#include <vector>

#include "Luma/API/Context.h"
#include "Luma/Core/Registration.h"
#include "Luma/Core/Types.h"
#include "Luma/Scene/SceneSystems.h"

// The XGraph play-mode host. An ISceneSystem that turns every actor carrying an
// XGraphComponent into a live graph instance: it resolves the Blueprint asset,
// loads and compiles it, and drives the compiled entry points (BeginPlay on
// play start, Tick / Fixed Tick per simulation step, EndPlay on stop) with the
// owning entity bound so Get Self / component nodes act on the actor.
//
// The module has no project root of its own, so the host supplies a resolver
// for the Blueprint's virtual path and may further configure the ApiContext
// (asset registry, material library, jobs, project).

namespace Luma::XGraph {

class GraphRuntimeState;

// Resolves an XGraph Blueprint asset reference (a /Game or /Engine virtual
// path) to its on-disk .lxgraph file; nullopt when it cannot be found.
using GraphFileResolver = std::function<std::optional<std::filesystem::path>(std::string_view)>;

// Optional extra configuration for the system's ApiContext, applied once per
// play session before any graph runs.
using ApiConfigurator = std::function<void(API::ApiContext&)>;

struct XGraphSystemServices {
    GraphFileResolver resolveGraph;
    ApiConfigurator configureApi;
};

class XGraphSceneSystem final : public ISceneSystem {
public:
    explicit XGraphSceneSystem(XGraphSystemServices services);
    ~XGraphSceneSystem() override;

    XGraphSceneSystem(const XGraphSceneSystem&) = delete;
    XGraphSceneSystem& operator=(const XGraphSceneSystem&) = delete;

    std::string_view Id() const override { return "Engine.XGraph"; }
    void OnPlayBegin(Scene& scene) override;
    void Update(Scene& scene, f64 seconds) override;
    void FixedUpdate(Scene& scene, f64 seconds) override;
    void OnPlayEnd(Scene& scene) override;

    // The runtime state of the graph instance on `entity` (variables, timers,
    // print log); null when the entity has no instance. States remain readable
    // after play stops (for inspection) until the next play begins.
    const GraphRuntimeState* RuntimeState(Entity entity) const;

    // Graph instances of the current (or, after stop, the last) play session.
    usize InstanceCount() const { return m_instances.size(); }

private:
    struct Instance;
    std::vector<std::unique_ptr<Instance>> m_instances;
    XGraphSystemServices m_services;
    std::unique_ptr<API::ApiContext> m_api;
    bool m_playing = false;
};

// Registers the XGraph scene system (id "Engine.XGraph") into `registry`.
// `services` must outlive every play session (it is copied into the system).
[[nodiscard]] RegistrationToken RegisterXGraphSystem(SceneSystemRegistry& registry,
                                                     XGraphSystemServices services,
                                                     i32 order = 20);

}  // namespace Luma::XGraph
