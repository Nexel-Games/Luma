#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "EditorHistory.h"

using Luma::Editor::EditorHistory;

namespace {

// A tiny document: one integer, edited through history entries that capture the
// before/after by value (the action-based contract the real editor uses).
struct Doc {
    int value = 0;
    EditorHistory history;

    // Set `value` to `to` and record it as one undoable step.
    void Set(const std::string& label, int to) {
        const int from = value;
        value = to;
        history.Push(label, [this, from] { value = from; }, [this, to] { value = to; });
    }
};

}  // namespace

TEST_CASE("History executes, undoes and redoes a single change", "[history]") {
    Doc d;
    d.Set("Set 5", 5);
    CHECK(d.value == 5);
    REQUIRE(d.history.CanUndo());
    CHECK(d.history.UndoLabel() == "Set 5");

    d.history.Undo();
    CHECK(d.value == 0);
    CHECK_FALSE(d.history.CanUndo());
    REQUIRE(d.history.CanRedo());
    CHECK(d.history.RedoLabel() == "Set 5");

    d.history.Redo();
    CHECK(d.value == 5);
    CHECK_FALSE(d.history.CanRedo());
}

TEST_CASE("Empty undo and redo stacks are safe no-ops", "[history]") {
    EditorHistory h;
    CHECK_FALSE(h.CanUndo());
    CHECK_FALSE(h.CanRedo());
    h.Undo();  // must not crash or change state
    h.Redo();
    CHECK(h.UndoLabel().empty());
    CHECK(h.RedoLabel().empty());
}

TEST_CASE("History is last-in-first-out across several edits", "[history]") {
    Doc d;
    d.Set("a", 1);
    d.Set("b", 2);
    d.Set("c", 3);
    CHECK(d.value == 3);
    d.history.Undo();
    CHECK(d.value == 2);
    d.history.Undo();
    CHECK(d.value == 1);
    d.history.Redo();
    CHECK(d.value == 2);
}

TEST_CASE("A new edit invalidates the obsolete redo branch", "[history]") {
    Doc d;
    d.Set("a", 1);
    d.Set("b", 2);
    d.history.Undo();  // back to 1, "b" is redoable
    REQUIRE(d.history.CanRedo());
    d.Set("c", 3);     // new edit from 1 -> 3
    CHECK_FALSE(d.history.CanRedo());  // "b" branch dropped
    d.history.Undo();
    CHECK(d.value == 1);
}

TEST_CASE("Composite transaction undoes in reverse and redoes in forward order",
          "[history][composite]") {
    Doc d;
    std::vector<std::string> order;
    d.history.BeginTransaction("Batch");
    // Two constituents that also log their order so we can assert reversal.
    d.history.Push(
        "one", [&] { order.push_back("undo1"); }, [&] { order.push_back("redo1"); });
    d.history.Push(
        "two", [&] { order.push_back("undo2"); }, [&] { order.push_back("redo2"); });
    d.history.CommitTransaction();

    REQUIRE(d.history.Count() == 1);  // one composite entry
    CHECK(d.history.UndoLabel() == "Batch");

    d.history.Undo();
    REQUIRE(order.size() == 2);
    CHECK(order[0] == "undo2");  // reverse order
    CHECK(order[1] == "undo1");

    order.clear();
    d.history.Redo();
    REQUIRE(order.size() == 2);
    CHECK(order[0] == "redo1");  // forward order
    CHECK(order[1] == "redo2");
}

TEST_CASE("An empty transaction records nothing (no-op)", "[history][composite]") {
    EditorHistory h;
    h.BeginTransaction("Nothing");
    h.CommitTransaction();
    CHECK(h.Count() == 0);
    CHECK_FALSE(h.CanUndo());
}

TEST_CASE("Canceling a transaction rolls constituents back and records nothing",
          "[history][composite]") {
    Doc d;
    d.history.BeginTransaction("Attempt");
    d.Set("step1", 10);
    d.Set("step2", 20);
    CHECK(d.value == 20);
    d.history.CancelTransaction();
    CHECK(d.value == 0);          // rolled all the way back
    CHECK_FALSE(d.history.CanUndo());
    CHECK(d.history.Count() == 0);
}

TEST_CASE("Nested transactions record once at the outermost commit", "[history][composite]") {
    Doc d;
    d.history.BeginTransaction("Outer");
    d.Set("a", 1);
    d.history.BeginTransaction("Inner");
    d.Set("b", 2);
    d.history.CommitTransaction();  // inner: no record yet
    CHECK(d.history.Count() == 0);
    d.Set("c", 3);
    d.history.CommitTransaction();  // outer: one entry
    REQUIRE(d.history.Count() == 1);
    CHECK(d.history.UndoLabel() == "Outer");
    d.history.Undo();
    CHECK(d.value == 0);  // all three reversed
}

TEST_CASE("Depth limit evicts the oldest entries", "[history][memory]") {
    Doc d;
    d.history.SetMaxDepth(3);
    for (int i = 1; i <= 5; ++i) d.Set("e" + std::to_string(i), i);
    CHECK(d.history.Count() == 3);  // only the newest 3 kept
    // Undo as far as possible: 5->4->3->2, then the oldest is gone.
    d.history.Undo();
    d.history.Undo();
    d.history.Undo();
    CHECK(d.value == 2);
    CHECK_FALSE(d.history.CanUndo());
}

TEST_CASE("Save-state follows the cursor", "[history][save]") {
    Doc d;
    d.Set("a", 1);
    d.Set("b", 2);
    d.history.MarkSaved();
    CHECK_FALSE(d.history.IsModified());

    d.history.Undo();  // moved away from saved
    CHECK(d.history.IsModified());
    d.history.Redo();  // back to saved
    CHECK_FALSE(d.history.IsModified());

    d.Set("c", 3);     // past the saved point
    CHECK(d.history.IsModified());
}

TEST_CASE("Branching away from the saved point makes it unreachable", "[history][save]") {
    Doc d;
    d.Set("a", 1);
    d.Set("b", 2);
    d.history.MarkSaved();      // saved at cursor 2
    d.history.Undo();           // cursor 1
    CHECK(d.history.IsModified());
    d.Set("c", 3);             // drops the "b" branch that held the saved point
    CHECK_FALSE(d.history.SavedStateReachable());
    CHECK(d.history.IsModified());
    d.history.Undo();           // even back at cursor 1, still modified
    CHECK(d.history.IsModified());
}

TEST_CASE("JumpTo runs the needed undo/redo steps to reach a position",
          "[history][panel]") {
    Doc d;
    d.Set("a", 1);
    d.Set("b", 2);
    d.Set("c", 3);
    REQUIRE(d.history.Count() == 3);

    d.history.JumpTo(1);  // back to after "a"
    CHECK(d.value == 1);
    CHECK(d.history.Cursor() == 1);

    d.history.JumpTo(3);  // forward to the end
    CHECK(d.value == 3);
    CHECK(d.history.Cursor() == 3);

    CHECK(d.history.Labels().size() == 3);
    CHECK(d.history.Labels()[0] == "a");
}

TEST_CASE("Independent documents keep separate histories", "[history][document]") {
    // Each editing document (scene, asset editor) owns its own EditorHistory; one
    // document's undo must never touch another's.
    Doc sceneDoc;
    Doc assetDoc;
    sceneDoc.Set("scene edit", 7);     // scene now dirty (one edit, never saved)
    assetDoc.Set("asset edit a", 1);
    assetDoc.Set("asset edit b", 2);

    assetDoc.history.Undo();            // only the asset document moves
    CHECK(assetDoc.value == 1);
    CHECK(sceneDoc.value == 7);         // scene document untouched
    CHECK(sceneDoc.history.UndoLabel() == "scene edit");

    // Saved state is per-document too.
    assetDoc.history.MarkSaved();
    CHECK_FALSE(assetDoc.history.IsModified());
    CHECK(sceneDoc.history.IsModified());  // scene still has an unsaved edit
}

TEST_CASE("Clear resets history and the saved marker", "[history]") {
    Doc d;
    d.Set("a", 1);
    d.history.MarkSaved();
    d.history.ClearHistory();
    CHECK(d.history.Count() == 0);
    CHECK_FALSE(d.history.CanUndo());
    CHECK_FALSE(d.history.IsModified());  // empty == freshly-saved baseline
}
