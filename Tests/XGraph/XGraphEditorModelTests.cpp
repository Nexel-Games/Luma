#include <catch2/catch_test_macros.hpp>

#include "Luma/GraphEditor/GraphController.h"
#include "XGraphGraphModel.h"

using namespace Luma;

TEST_CASE("XGraphGraphModel supports actions, drag-off filtering, spawn, connect, and undo/redo",
          "[xgraph][editor]") {
    XGraphGraphModel model;
    GraphEditor::GraphController ctrl(model);

    // All 702+ gameplay actions discoverable
    auto allActions = model.Actions(nullptr);
    REQUIRE(allActions.size() >= 600);

    auto beginId = ctrl.SpawnAction("xg.lifecycle_and_engine_events.begin_play", {0.0f, 0.0f});
    REQUIRE(beginId != 0);
    REQUIRE(model.Nodes().size() == 1);

    // Drag-off Exec output pin filters actions to nodes with Exec input
    GraphEditor::PinKey triggeredPin{beginId, GraphEditor::PinDir::Output, 0};
    auto filtered = model.Actions(&triggeredPin);
    REQUIRE(!filtered.empty());
    REQUIRE(filtered.size() < allActions.size());

    auto printId = ctrl.SpawnAction("xg.debug_logs_and_graph_profiler.print_string", {250.0f, 0.0f}, triggeredPin);
    REQUIRE(printId != 0);
    REQUIRE(model.Nodes().size() == 2);
    REQUIRE(model.Links().size() == 1);

    // Inline value edit
    REQUIRE(model.SetInlineValue({printId, GraphEditor::PinDir::Input, 1}, "EditedText"));

    // Undo / Redo
    REQUIRE(ctrl.Undo());
    REQUIRE(model.Nodes().size() == 1);
    REQUIRE(ctrl.Redo());
    REQUIRE(model.Nodes().size() == 2);
    REQUIRE(model.Links().size() == 1);

    // Copy & Paste
    std::string clip = model.Copy({printId});
    auto pasted = model.Paste(clip, {500.0f, 100.0f});
    REQUIRE(pasted.size() == 1);
    REQUIRE(model.Nodes().size() == 3);
}
