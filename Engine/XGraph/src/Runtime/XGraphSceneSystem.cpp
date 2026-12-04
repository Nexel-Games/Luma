#include "Luma/XGraph/Runtime/XGraphSceneSystem.h"

#include <cmath>
#include <string>

#include "Luma/Core/Log.h"
#include "Luma/Scene/Components.h"
#include "Luma/XGraph/Core/XGraphDiagnostics.h"
#include "Luma/XGraph/Graph/XGraph.h"
#include "Luma/XGraph/Graph/XGraphSerializer.h"
#include "Luma/XGraph/Runtime/ExecutionContext.h"
#include "Luma/XGraph/Validation/GraphCompiler.h"

namespace Luma::XGraph {
namespace {

constexpr std::string_view kBeginPlayId = "xg.lifecycle_and_engine_events.begin_play";
constexpr std::string_view kTickId = "xg.lifecycle_and_engine_events.tick";
constexpr std::string_view kFixedTickId = "xg.lifecycle_and_engine_events.fixed_tick";
constexpr std::string_view kEndPlayId = "xg.lifecycle_and_engine_events.end_play";

bool IsNodeTypeId(const NodeInstance* node, std::string_view nodeTypeId) {
    return node && node->nodeTypeId == nodeTypeId;
}

// Fires every linked exec output of an event node (an event's own binding does
// not route; its outputs carry the event payload and its links continue the
// chain). Falls back to executing from the node itself, matching the editor's
// simulation so single-output events behave identically.
void FireEvent(ExecutionContext& context, NodeId entry) {
    const NodeInstance* node = context.GetGraph().FindNode(entry);
    if (!node) return;
    bool routed = false;
    for (const auto& pin : node->outputs) {
        if (!pin.isExec || pin.connectedLinkIds.empty()) continue;
        routed = true;
        context.ExecuteFromNode(entry, pin.name);
    }
    if (!routed) context.ExecuteFromNode(entry);
}

std::string FirstMessage(const DiagnosticLog& log) {
    for (const Diagnostic& item : log.Items()) {
        if (!item.message.empty()) return item.message;
    }
    return {};
}

}  // namespace

struct XGraphSceneSystem::Instance {
    Entity entity{};
    std::unique_ptr<Graph> graph;
    CompiledProgram program;
    std::unique_ptr<GraphRuntimeState> state;
    std::unique_ptr<ExecutionContext> context;
    std::unique_ptr<DiagnosticLog> diagnostics;
    std::vector<NodeId> beginPlay;
    std::vector<NodeId> tick;
    std::vector<NodeId> fixedTick;
    std::vector<NodeId> endPlay;
    bool reportedAbort = false;

    void CollectEntries(const CompiledGraph& compiled) {
        for (NodeId id : compiled.entries) {
            const NodeInstance* node = graph->FindNode(id);
            if (IsNodeTypeId(node, kBeginPlayId)) beginPlay.push_back(id);
            else if (IsNodeTypeId(node, kTickId)) tick.push_back(id);
            else if (IsNodeTypeId(node, kFixedTickId)) fixedTick.push_back(id);
            else if (IsNodeTypeId(node, kEndPlayId)) endPlay.push_back(id);
        }
    }
};

XGraphSceneSystem::XGraphSceneSystem(XGraphSystemServices services)
    : m_services(std::move(services)) {}

XGraphSceneSystem::~XGraphSceneSystem() = default;

void XGraphSceneSystem::OnPlayBegin(Scene& scene) {
    m_instances.clear();  // states of the previous session are not kept
    m_playing = true;
    m_api = std::make_unique<API::ApiContext>(scene, API::Environment::PlayInEditor);
    if (m_services.configureApi) m_services.configureApi(*m_api);

    const NodeRegistry& registry = NodeRegistry::Default();
    for (auto [entity, component] : scene.Registry().view<XGraphComponent>().each()) {
        if (!component.enabled || component.graph.empty()) continue;

        std::filesystem::path file;
        if (m_services.resolveGraph) {
            file = m_services.resolveGraph(component.graph).value_or(std::filesystem::path{});
        }
        if (file.empty() || !std::filesystem::is_regular_file(file)) {
            LUMA_USER_ERROR("XGraph", "Blueprint '{}' could not be found on entity {}",
                            component.graph, entt::to_integral(entity));
            continue;
        }

        auto graph = std::make_unique<Graph>();
        DiagnosticLog loadLog;
        if (!GraphSerializer::LoadFromFile(file.string(), registry, *graph, &loadLog)) {
            LUMA_USER_ERROR("XGraph", "Blueprint '{}' failed to load: {}", component.graph,
                            FirstMessage(loadLog));
            continue;
        }

        auto diagnostics = std::make_unique<DiagnosticLog>();
        auto instance = std::make_unique<Instance>();
        if (!GraphCompiler::Compile(*graph, registry, *diagnostics, &instance->program)) {
            LUMA_USER_ERROR("XGraph", "Blueprint '{}' failed to compile ({} error{}): {}",
                            component.graph, diagnostics->Count(DiagnosticSeverity::Error),
                            diagnostics->Count(DiagnosticSeverity::Error) == 1 ? "" : "s",
                            FirstMessage(*diagnostics));
            continue;
        }
        const CompiledGraph* compiled = instance->program.FindGraph(graph->Id());
        if (!compiled) {
            LUMA_USER_ERROR("XGraph", "Blueprint '{}' compiled without a root graph",
                            component.graph);
            continue;
        }

        instance->entity = entity;
        instance->graph = std::move(graph);
        instance->diagnostics = std::move(diagnostics);
        instance->CollectEntries(*compiled);
        instance->state = std::make_unique<GraphRuntimeState>();
        instance->context = std::make_unique<ExecutionContext>(*instance->graph, *instance->state,
                                                               m_api.get(),
                                                               instance->diagnostics.get());
        instance->context->SetOwnerEntity(m_api->Handle(entity));

        if (component.runOnBeginPlay) {
            for (NodeId id : instance->beginPlay) FireEvent(*instance->context, id);
        }
        m_instances.push_back(std::move(instance));
    }
}

void XGraphSceneSystem::Update(Scene& scene, f64 seconds) {
    if (!m_playing || m_instances.empty() || !m_api) return;
    if (std::isfinite(seconds) && seconds >= 0.0) {
        API::TimeState& time = m_api->Time();
        time.deltaTime = seconds;
        time.unscaledDeltaTime = seconds;
        time.elapsedTime += seconds;
        ++time.frameCount;
    }
    for (std::unique_ptr<Instance>& instance : m_instances) {
        const XGraphComponent* component =
            scene.IsValid(instance->entity)
                ? scene.Registry().try_get<XGraphComponent>(instance->entity)
                : nullptr;
        if (!component || !component->enabled) continue;

        ExecutionContext& context = *instance->context;
        GraphRuntimeState& state = *instance->state;
        context.SetDeltaSeconds(seconds > 0.0 && std::isfinite(seconds) ? seconds : 0.0);
        state.lastOutputs.clear();  // memoized outputs are per simulated frame
        if (component->runOnTick) {
            for (NodeId id : instance->tick) FireEvent(context, id);
        }
        context.TickLatent(seconds > 0.0 && std::isfinite(seconds) ? seconds : 0.0);
        if (state.aborted && !instance->reportedAbort) {
            instance->reportedAbort = true;
            LUMA_USER_ERROR("XGraph", "Blueprint '{}' stopped: {}",
                            component->graph, FirstMessage(*instance->diagnostics));
        }
    }
}

void XGraphSceneSystem::FixedUpdate(Scene& scene, f64 seconds) {
    if (!m_playing || m_instances.empty()) return;
    for (std::unique_ptr<Instance>& instance : m_instances) {
        const XGraphComponent* component =
            scene.IsValid(instance->entity)
                ? scene.Registry().try_get<XGraphComponent>(instance->entity)
                : nullptr;
        if (!component || !component->enabled || instance->fixedTick.empty()) continue;

        ExecutionContext& context = *instance->context;
        context.SetDeltaSeconds(seconds);
        instance->state->lastOutputs.clear();
        for (NodeId id : instance->fixedTick) FireEvent(context, id);
    }
}

void XGraphSceneSystem::OnPlayEnd(Scene& scene) {
    if (!m_playing) return;
    for (std::unique_ptr<Instance>& instance : m_instances) {
        const XGraphComponent* component =
            scene.IsValid(instance->entity)
                ? scene.Registry().try_get<XGraphComponent>(instance->entity)
                : nullptr;
        if (!component || !component->enabled) continue;
        for (NodeId id : instance->endPlay) FireEvent(*instance->context, id);
    }
    // States stay readable (RuntimeState) for inspection until the next play.
    m_playing = false;
    m_api.reset();
}

const GraphRuntimeState* XGraphSceneSystem::RuntimeState(Entity entity) const {
    for (const std::unique_ptr<Instance>& instance : m_instances) {
        if (instance->entity == entity) return instance->state.get();
    }
    return nullptr;
}

RegistrationToken RegisterXGraphSystem(SceneSystemRegistry& registry,
                                       XGraphSystemServices services, i32 order) {
    return registry.Register(std::make_unique<XGraphSceneSystem>(std::move(services)), order);
}

}  // namespace Luma::XGraph
