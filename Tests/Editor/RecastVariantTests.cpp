#include <catch2/catch_test_macros.hpp>

#include "Luma/Scene/Scene.h"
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
