// XGraph scene system — the play-mode host. Loads and compiles a Blueprint
// asset per XGraphComponent and drives its BeginPlay / Tick / EndPlay entry
// points. The graphs here are throwaway fixtures written to a temp folder; the
// engine itself ships no example scripts.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

#include "Luma/Scene/Components.h"
#include "Luma/Scene/Scene.h"
#include "Luma/XGraph/Graph/XGraph.h"
#include "Luma/XGraph/Graph/XGraphSerializer.h"
#include "Luma/XGraph/Runtime/XGraphSceneSystem.h"

using namespace Luma;

namespace {

constexpr std::string_view kBeginPlay = "xg.lifecycle_and_engine_events.begin_play";
constexpr std::string_view kTick = "xg.lifecycle_and_engine_events.tick";
constexpr std::string_view kEndPlay = "xg.lifecycle_and_engine_events.end_play";
constexpr std::string_view kLiteralFloat = "xg.variables_literals_and_type_operations.literal_float";
constexpr std::string_view kLiteralBool = "xg.variables_literals_and_type_operations.literal_bool";
constexpr std::string_view kSetVariable = "xg.variables_literals_and_type_operations.set_variable";

class TempGraphDir {
public:
    explicit TempGraphDir(std::string name) : m_name(std::move(name)) {
        std::error_code ec;
        m_path = std::filesystem::temp_directory_path() / ("LumaXGraphSceneSystemTests_" + m_name);
        std::filesystem::remove_all(m_path, ec);
        std::filesystem::create_directories(m_path, ec);
    }
    ~TempGraphDir() {
        std::error_code ec;
        std::filesystem::remove_all(m_path, ec);
    }
    TempGraphDir(const TempGraphDir&) = delete;
    TempGraphDir& operator=(const TempGraphDir&) = delete;

    std::filesystem::path File(const std::string& stem) const { return m_path / (stem + ".lxgraph"); }

private:
    std::string m_name;
    std::filesystem::path m_path;
};

// Wires `event -> literal -> set Variable` and returns the set_variable node.
XGraph::NodeInstance* ChainSet(XGraph::Graph& graph, XGraph::NodeId eventNode,
                               std::string_view eventExecPin, const std::string& variable,
                               SerialValue value, bool isBool) {
    const XGraph::NodeRegistry& reg = XGraph::NodeRegistry::Default();
    auto* literal = graph.AddNode(reg, isBool ? kLiteralBool : kLiteralFloat);
    auto* setVar = graph.AddNode(reg, kSetVariable);
    REQUIRE(literal != nullptr);
    REQUIRE(setVar != nullptr);
    literal->SetProperty("value", std::move(value));
    setVar->SetProperty("symbol", SerialValue(variable));
    REQUIRE(graph.ConnectByNodePin(eventNode, eventExecPin, setVar->nodeId, "In"));
    REQUIRE(graph.ConnectByNodePin(literal->nodeId, "Value", setVar->nodeId, "Value"));
    return setVar;
}

void Save(const XGraph::Graph& graph, const std::filesystem::path& file) {
    std::string error;
    REQUIRE(XGraph::GraphSerializer::SaveToFile(graph, file.string(), &error));
}

}  // namespace

TEST_CASE("XGraph scene system drives a Blueprint's entry points", "[xgraph][runtime][scene]") {
    TempGraphDir dir("EntryPoints");

    XGraph::Graph graph(1, "EntryPoints", XGraph::GraphContextKind::GameplayEventGraph);
    const XGraph::NodeRegistry& reg = XGraph::NodeRegistry::Default();
    auto* begin = graph.AddNode(reg, kBeginPlay);
    auto* tick = graph.AddNode(reg, kTick);
    auto* end = graph.AddNode(reg, kEndPlay);
    REQUIRE((begin && tick && end));
    ChainSet(graph, begin->nodeId, "Triggered", "Hits", SerialValue(1.0), false);
    ChainSet(graph, tick->nodeId, "Triggered", "Ticks", SerialValue(1.0), false);
    ChainSet(graph, end->nodeId, "Triggered", "Ended", SerialValue(true), true);
    const auto file = dir.File("EntryPoints");
    Save(graph, file);

    Scene scene;
    Entity actor = scene.CreateEntity("XGraphActor");
    auto& component = scene.Registry().emplace<XGraphComponent>(actor);
    component.graph = "/Game/Blueprints/XG_EntryPoints";

    XGraph::XGraphSystemServices services;
    services.resolveGraph = [&file](std::string_view) { return file; };
    XGraph::XGraphSceneSystem system(services);

    // BeginPlay entry points fire on play start.
    system.OnPlayBegin(scene);
    REQUIRE(system.InstanceCount() == 1);
    const XGraph::GraphRuntimeState* state = system.RuntimeState(actor);
    REQUIRE(state != nullptr);
    REQUIRE(state->variables.at("Hits").AsFloat() == Catch::Approx(1.0));
    REQUIRE_FALSE(state->variables.contains("Ticks"));

    // Tick entry points fire once per Update.
    system.Update(scene, 1.0 / 60.0);
    REQUIRE(state->variables.at("Ticks").AsFloat() == Catch::Approx(1.0));

    // A paused / zero-delta frame still runs but advances nothing latent.
    system.Update(scene, 0.0);
    REQUIRE(state->variables.at("Ticks").AsFloat() == Catch::Approx(1.0));

    // EndPlay entry points fire on stop; the final state stays inspectable.
    system.OnPlayEnd(scene);
    REQUIRE(system.InstanceCount() == 1);
    REQUIRE(system.RuntimeState(actor) == state);
    REQUIRE(state->variables.at("Ended").AsBool());

    // The next play session starts from fresh instances.
    system.OnPlayBegin(scene);
    REQUIRE(system.InstanceCount() == 1);
    const auto* restarted = system.RuntimeState(actor);
    REQUIRE(restarted != nullptr);
    REQUIRE_FALSE(restarted->variables.contains("Ended"));
    system.OnPlayEnd(scene);
}

TEST_CASE("XGraph scene system honours component flags and bad assets",
          "[xgraph][runtime][scene]") {
    TempGraphDir dir("Flags");

    XGraph::Graph graph(1, "Flagged", XGraph::GraphContextKind::GameplayEventGraph);
    const XGraph::NodeRegistry& reg = XGraph::NodeRegistry::Default();
    auto* tick = graph.AddNode(reg, kTick);
    REQUIRE(tick != nullptr);
    ChainSet(graph, tick->nodeId, "Triggered", "Ticks", SerialValue(1.0), false);
    const auto file = dir.File("Flagged");
    Save(graph, file);

    Scene scene;
    Entity actor = scene.CreateEntity("XGraphActor");
    auto& component = scene.Registry().emplace<XGraphComponent>(actor);
    component.graph = "/Game/Blueprints/XG_Flagged";

    constexpr std::string_view kResolvedGraph = "/Game/Blueprints/XG_Flagged";
    XGraph::XGraphSystemServices services;
    services.resolveGraph = [&file](std::string_view path) {
        return path == kResolvedGraph ? std::optional<std::filesystem::path>{file}
                                      : std::nullopt;
    };
    XGraph::XGraphSceneSystem system(services);

    SECTION("empty graph reference runs nothing") {
        component.graph.clear();
        system.OnPlayBegin(scene);
        REQUIRE(system.InstanceCount() == 0);
        REQUIRE(system.RuntimeState(actor) == nullptr);
        system.Update(scene, 1.0 / 60.0);
        system.OnPlayEnd(scene);
    }
    SECTION("missing asset file runs nothing") {
        component.graph = "/Game/Blueprints/XG_Missing";
        system.OnPlayBegin(scene);
        REQUIRE(system.InstanceCount() == 0);
        system.OnPlayEnd(scene);
    }
    SECTION("disabled component does not start") {
        component.enabled = false;
        system.OnPlayBegin(scene);
        REQUIRE(system.InstanceCount() == 0);
        system.OnPlayEnd(scene);
    }
    SECTION("runOnTick=false loads the graph but skips tick entries") {
        component.runOnTick = false;
        system.OnPlayBegin(scene);
        REQUIRE(system.InstanceCount() == 1);
        const auto* state = system.RuntimeState(actor);
        REQUIRE(state != nullptr);
        system.Update(scene, 1.0 / 60.0);
        REQUIRE_FALSE(state->variables.contains("Ticks"));
        system.OnPlayEnd(scene);
    }
}
