#include <catch2/catch_test_macros.hpp>

#include "RecastInspectorJournal.h"

using Luma::SerialValue;
using Luma::Editor::RecastInspectorJournal;

namespace {
SerialValue Snapshot(int intensity, bool enabled = true) {
    auto value = SerialValue::MakeObject();
    value["Light"]["intensity"] = intensity;
    value["Light"]["enabled"] = enabled;
    return value;
}
}  // namespace

TEST_CASE("Recast Inspector capture coalesces fields independently", "[editor][recast]") {
    RecastInspectorJournal journal;
    journal.Record(3, Snapshot(1), Snapshot(2), "actor-guid-3");
    journal.Record(3, Snapshot(2), Snapshot(4, false));
    journal.Record(7, Snapshot(1), Snapshot(9));
    REQUIRE(journal.Edits().size() == 3);
    CHECK(journal.Edits()[0].actor == 3);
    CHECK(journal.Edits()[0].persistentActorId == "actor-guid-3");
    CHECK(journal.Edits()[0].component == "Light");
    CHECK(journal.Edits()[0].property == "intensity");
    CHECK(journal.Edits()[0].before.AsInt() == 1);
    CHECK(journal.Edits()[0].after.AsInt() == 4);
    CHECK(journal.Edits()[1].property == "enabled");
    CHECK(journal.Edits()[2].actor == 7);
}

TEST_CASE("Recast Inspector capture ignores no-ops and drops reverted changes", "[editor][recast]") {
    RecastInspectorJournal journal;
    journal.Record(5, Snapshot(1), Snapshot(1));
    CHECK(journal.Edits().empty());
    journal.Record(5, Snapshot(1), Snapshot(3));
    journal.Record(5, Snapshot(3), Snapshot(1));
    CHECK(journal.Edits().empty());
    journal.Record(5, Snapshot(1), Snapshot(2));
    journal.Clear();
    CHECK(journal.Edits().empty());
}

TEST_CASE("Recast Inspector capture leaves structural changes out of this slice", "[editor][recast]") {
    RecastInspectorJournal journal;
    const SerialValue none = SerialValue::MakeObject();
    journal.Record(5, none, Snapshot(1));
    journal.Record(5, Snapshot(1), none);
    CHECK(journal.Edits().empty());
}

TEST_CASE("Recast Inspector capture tracks an array property without treating object key order as an edit",
          "[editor][recast]") {
    RecastInspectorJournal journal;
    SerialValue before = SerialValue::MakeObject();
    before["Transform"]["position"] = SerialValue::MakeArray();
    before["Transform"]["position"].PushBack(1.0);
    before["Transform"]["position"].PushBack(2.0);
    before["Transform"]["extra"]["one"] = 1;
    before["Transform"]["extra"]["two"] = 2;
    SerialValue after = SerialValue::MakeObject();
    after["Transform"]["extra"]["two"] = 2;
    after["Transform"]["extra"]["one"] = 1;
    after["Transform"]["position"] = SerialValue::MakeArray();
    after["Transform"]["position"].PushBack(1.0);
    after["Transform"]["position"].PushBack(7.0);
    journal.Record(2, before, after);
    REQUIRE(journal.Edits().size() == 1);
    CHECK(journal.Edits()[0].property == "position");
    CHECK(journal.Edits()[0].after.At(1).AsFloat() == 7.0);
}
