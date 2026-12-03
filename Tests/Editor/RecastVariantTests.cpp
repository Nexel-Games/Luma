#include <catch2/catch_test_macros.hpp>

#include "Luma/Scene/Scene.h"
#include "Luma/Scene/Hierarchy.h"
#include "Luma/Scene/SceneSerializer.h"
#include "RecastVariant.h"

namespace {
using namespace Luma;
using namespace Luma::Editor;
constexpr auto kScene = "/Game/Scenes/Market.lscene";

RecastVariant Market(Scene& scene, Entity& actor) {
    actor = scene.CreateEntity("Market light");
    scene.Registry().emplace<LightComponent>(actor).intensity = 1.0f;
    return {kScene, {{0, ToString(scene.PersistentId(actor)),
                      "Light", "intensity", SerialValue(1.0), SerialValue(2.0)}}};
}
}  // namespace

TEST_CASE("Recast round-trips a variant and replays it on a separate scene", "[editor][recast]") {
    Scene source;
    Entity actor;
    auto variant = Market(source, actor);
    std::string error;
    const auto json = EncodeRecastVariant(variant, error);
    REQUIRE(json);
    REQUIRE(json->find("persistentActorId") == std::string::npos);
    const auto loaded = DecodeRecastVariant(*json, error);
    REQUIRE(loaded);

    Scene reopened;
    REQUIRE(SceneSerializer::LoadFromString(reopened, SceneSerializer::SaveToString(source)));
    Scene preview;
    REQUIRE(BuildRecastPreview(reopened, kScene, *loaded, preview, error));
    const auto actorId = source.PersistentId(actor);
    const auto originalActor = reopened.FindByPersistentId(actorId);
    const auto previewActor = preview.FindByPersistentId(actorId);
    REQUIRE(previewActor != kNullEntity);
    CHECK(reopened.Registry().get<LightComponent>(originalActor).intensity == 1.0f);
    CHECK(preview.Registry().get<LightComponent>(previewActor).intensity == 2.0f);
}

TEST_CASE("Recast preview is non-destructive on a conflict or wrong scene", "[editor][recast]") {
    Scene source;
    Entity actor;
    const auto variant = Market(source, actor);
    source.Registry().get<LightComponent>(actor).intensity = 5.0f;
    Scene preview;
    preview.CreateEntity("Existing preview");
    const auto before = SceneSerializer::SaveToString(preview);
    std::string error;
    CHECK_FALSE(BuildRecastPreview(source, "/Game/Other.lscene", variant, preview, error));
    CHECK_FALSE(BuildRecastPreview(source, kScene, variant, preview, error));
    CHECK(error.find("baseline conflict") != std::string::npos);
    CHECK(SceneSerializer::SaveToString(preview) == before);
    CHECK(source.Registry().get<LightComponent>(actor).intensity == 5.0f);
    CHECK_FALSE(BuildRecastPreview(source, kScene, variant, source, error));
}

TEST_CASE("Recast variant rejects unsupported targets and duplicated actor properties", "[editor][recast]") {
    Scene source;
    Entity actor;
    auto variant = Market(source, actor);
    std::string error;
    variant.edits.push_back(variant.edits.front());
    CHECK_FALSE(EncodeRecastVariant(variant, error));
    variant.edits.pop_back();
    variant.edits[0].component = "UnreviewedPluginComponent";
    CHECK_FALSE(EncodeRecastVariant(variant, error));
    CHECK_FALSE(DecodeRecastVariant(R"({"version":2,"scene":"World","edits":[]})", error));
    CHECK_FALSE(DecodeRecastVariant(std::string(20, '['), error));
}

TEST_CASE("Recast does not publish a partial preview when a later actor is missing", "[editor][recast]") {
    Scene source;
    Entity actor;
    auto variant = Market(source, actor);
    const auto removed = source.CreateEntity("Removed light");
    const auto missingId = ToString(source.PersistentId(removed));
    source.DestroyEntity(removed);
    variant.edits.push_back({0, missingId, "Light", "intensity", SerialValue(1), SerialValue(3)});
    Scene preview;
    std::string error;
    CHECK_FALSE(BuildRecastPreview(source, kScene, variant, preview, error));
    CHECK(preview.EntityCount() == 0);
    CHECK(source.Registry().get<LightComponent>(actor).intensity == 1.0f);
}

TEST_CASE("Recast place and remove round-trip and replay only on a copy", "[editor][recast]") {
    Scene source;
    const Entity old = source.CreateEntity("Old stall");
    const auto oldId = source.PersistentId(old);
    const auto remove = CaptureRecastRootActor(source, old, RecastActorEditKind::Remove);
    REQUIRE(remove);
    Scene play;
    REQUIRE(SceneSerializer::Clone(source, play));
    const Entity placed = play.CreateEntity("Courtyard storefront");
    play.Registry().get<TransformComponent>(placed).position.x = 12.5f;
    auto& mesh = play.Registry().emplace<MeshRendererComponent>(placed);
    mesh.mesh = "/Game/Meshes/Storefront";
    const auto newId = play.PersistentId(placed);
    const auto add = CaptureRecastRootActor(play, placed, RecastActorEditKind::Add);
    REQUIRE(add);
    std::string error;
    const auto encoded = EncodeRecastVariant({kScene, {}, {*add, *remove}}, error);
    REQUIRE(encoded);
    const auto decoded = DecodeRecastVariant(*encoded, error);
    REQUIRE(decoded);
    REQUIRE(decoded->actors.size() == 2);
    Scene preview;
    REQUIRE(BuildRecastPreview(source, kScene, *decoded, preview, error));
    CHECK(source.FindByPersistentId(oldId) != kNullEntity);
    CHECK(source.FindByPersistentId(newId) == kNullEntity);
    CHECK(preview.FindByPersistentId(oldId) == kNullEntity);
    const Entity previewActor = preview.FindByPersistentId(newId);
    REQUIRE(previewActor != kNullEntity);
    CHECK(preview.Registry().get<TransformComponent>(previewActor).position.x == 12.5f);
    CHECK(preview.Registry().get<MeshRendererComponent>(previewActor).mesh == "/Game/Meshes/Storefront");
}

TEST_CASE("Recast rejects changed removals, duplicate identities and hierarchy capture", "[editor][recast]") {
    Scene source;
    const Entity existing = source.CreateEntity("Stall");
    const auto remove = CaptureRecastRootActor(source, existing, RecastActorEditKind::Remove);
    const auto add = CaptureRecastRootActor(source, existing, RecastActorEditKind::Add);
    REQUIRE(remove);
    REQUIRE(add);
    source.Registry().get<TransformComponent>(existing).position.x = 4.0f;
    const auto prior = SceneSerializer::SaveToString(source);
    Scene preview;
    std::string error;
    CHECK_FALSE(BuildRecastPreview(source, kScene, {kScene, {}, {*remove}}, preview, error));
    CHECK(error.find("Removal conflict") != std::string::npos);
    CHECK_FALSE(BuildRecastPreview(source, kScene, {kScene, {}, {*add}}, preview, error));
    CHECK(error.find("Placement conflict") != std::string::npos);
    CHECK(SceneSerializer::SaveToString(source) == prior);
    CHECK(preview.EntityCount() == 0);
    const Entity child = source.CreateEntity("Child");
    REQUIRE(SetParent(source, child, existing));
    CHECK_FALSE(CaptureRecastRootActor(source, existing, RecastActorEditKind::Remove));
    CHECK_FALSE(CaptureRecastRootActor(source, child, RecastActorEditKind::Add));
}

TEST_CASE("Recast still reads version one property variants", "[editor][recast]") {
    const std::string v1 = R"({"version":1,"scene":"Market","edits":[{"actor":"0123456789abcdef0123456789abcdef","component":"Light","property":"intensity","before":1,"after":2}]})";
    std::string error;
    const auto decoded = DecodeRecastVariant(v1, error);
    REQUIRE(decoded);
    CHECK(decoded->edits.size() == 1);
    CHECK(decoded->actors.empty());
}

TEST_CASE("Recast coalesces gizmo steps and previews the net transform", "[editor][recast]") {
    Scene source;
    const auto actor = source.CreateEntity("West stall");
    const auto id = source.PersistentId(actor);
    TransformComponent before, middle, after;
    middle.position.x = 4.0f;
    after.position.x = 9.0f;
    RecastInspectorJournal journal;
    std::vector<RecastActorEdit> actors;
    CaptureRecastGizmoTransform(actor, id, before, middle, journal, actors);
    CaptureRecastGizmoTransform(actor, id, middle, after, journal, actors);
    REQUIRE(journal.Edits().size() == 1);
    CHECK(journal.Edits()[0].property == "position");
    CHECK(journal.Edits()[0].before.At(0).AsFloat() == 0.0);
    CHECK(journal.Edits()[0].after.At(0).AsFloat() == 9.0);
    std::string error;
    Scene preview;
    REQUIRE(BuildRecastPreview(source, kScene, {kScene, journal.Edits()}, preview, error));
    CHECK(preview.Registry().get<TransformComponent>(preview.FindByPersistentId(id)).position.x == 9.0f);
    CHECK(source.Registry().get<TransformComponent>(actor).position.x == 0.0f);
    CaptureRecastGizmoTransform(actor, id, after, before, journal, actors);
    CHECK(journal.Edits().empty());
}

TEST_CASE("Recast folds gizmo changes into a placement without saving unrelated runtime fields",
          "[editor][recast]") {
    Scene play;
    const auto actor = play.CreateEntity("Courtyard stall");
    const auto id = play.PersistentId(actor);
    const auto place = CaptureRecastRootActor(play, actor, RecastActorEditKind::Add);
    REQUIRE(place);
    std::vector<RecastActorEdit> actors{*place};
    TransformComponent before, after;
    before.rotationEuler.y = 40.0f;
    after.rotationEuler.y = 40.0f;
    after.position.x = 5.0f;
    RecastInspectorJournal journal;
    CaptureRecastGizmoTransform(actor, id, before, after, journal, actors);
    CHECK(journal.Edits().empty());
    Scene source, preview;
    std::string error;
    REQUIRE(BuildRecastPreview(source, kScene, {kScene, {}, actors}, preview, error));
    const auto created = preview.FindByPersistentId(id);
    REQUIRE(created != kNullEntity);
    CHECK(preview.Registry().get<TransformComponent>(created).position.x == 5.0f);
    CHECK(preview.Registry().get<TransformComponent>(created).rotationEuler.y == 0.0f);
}
