#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "Luma/API/Api.h"
#include "Luma/Scene/Components.h"
#include "Luma/Scene/Scene.h"

using Catch::Approx;
using namespace Luma;
using namespace Luma::API;

TEST_CASE("Animation playback state reflects the component", "[api][animation]") {
    Scene scene;
    ApiContext ctx(scene, Environment::PlayInEditor);
    EntityHandle e = EntityApi::Create(ctx, "Rig").Value();
    REQUIRE(ComponentApi::Add(ctx, e, "AnimationPlayer"));

    CHECK(AnimationApi::GetState(ctx, e).Value() == AnimationApi::PlayState::Stopped);
    REQUIRE(AnimationApi::Play(ctx, e, "Walk"));
    CHECK(AnimationApi::GetState(ctx, e).Value() == AnimationApi::PlayState::Playing);
    CHECK(AnimationApi::GetClip(ctx, e).Value() == "Walk");
    REQUIRE(AnimationApi::SetSpeed(ctx, e, 2.0f));
    CHECK(AnimationApi::GetSpeed(ctx, e).Value() == Approx(2.0f));
    REQUIRE(AnimationApi::Pause(ctx, e));
    REQUIRE(AnimationApi::SetTime(ctx, e, 0.5));
    CHECK(AnimationApi::GetState(ctx, e).Value() == AnimationApi::PlayState::Paused);
    REQUIRE(AnimationApi::Stop(ctx, e));
    CHECK(AnimationApi::GetTime(ctx, e).Value() == Approx(0.0));
}

TEST_CASE("Camera projection controls and world/screen conversion", "[api][camera]") {
    Scene scene;
    ApiContext ctx(scene, Environment::PlayInEditor);
    EntityHandle e = EntityApi::Create(ctx, "Cam").Value();
    REQUIRE(ComponentApi::Add(ctx, e, "Camera"));

    REQUIRE(TransformApi::SetWorldPosition(ctx, e, Math::Vec3{0, 0, 0}));
    REQUIRE(TransformApi::SetEulerAngles(ctx, e, Math::Vec3{0, 0, 0}));
    REQUIRE(CameraApi::SetFieldOfView(ctx, e, 60.0f));
    CHECK(CameraApi::GetFieldOfView(ctx, e).Value() == Approx(60.0f));
    CHECK_FALSE(CameraApi::SetFieldOfView(ctx, e, 0.0f));  // invalid FOV rejected

    const Math::Vec2 viewport{800, 600};
    // A point straight in front (camera looks down -Z) projects to screen center.
    Result<Math::Vec3> screen = CameraApi::WorldToScreen(ctx, e, Math::Vec3{0, 0, -5}, viewport);
    REQUIRE(screen);
    CHECK(screen.Value().x == Approx(400.0f).margin(1.0f));
    CHECK(screen.Value().y == Approx(300.0f).margin(1.0f));

    // A point behind the camera fails.
    CHECK(CameraApi::WorldToScreen(ctx, e, Math::Vec3{0, 0, 5}, viewport).GetStatus() ==
          Status::InvalidOperation);

    // Primary camera lookup.
    REQUIRE(CameraApi::SetPrimary(ctx, e));
    CHECK(CameraApi::GetPrimary(ctx).Value() == e);
}

TEST_CASE("Lighting and mesh component access", "[api][lighting][mesh]") {
    Scene scene;
    ApiContext ctx(scene, Environment::PlayInEditor);

    EntityHandle light = EntityApi::Create(ctx, "Light").Value();
    REQUIRE(ComponentApi::Add(ctx, light, "Light"));
    REQUIRE(LightingApi::SetIntensity(ctx, light, 5.0f));
    CHECK(LightingApi::GetIntensity(ctx, light).Value() == Approx(5.0f));
    CHECK_FALSE(LightingApi::SetIntensity(ctx, light, -1.0f));
    REQUIRE(LightingApi::SetColor(ctx, light, Math::Vec3{1, 0, 0}));
    CHECK(LightingApi::GetColor(ctx, light).Value().x == Approx(1.0f));

    EntityHandle obj = EntityApi::Create(ctx, "Obj").Value();
    REQUIRE(ComponentApi::Add(ctx, obj, "MeshRenderer"));
    REQUIRE(MeshApi::SetMesh(ctx, obj, "/Game/Meshes/SM_Rock"));
    CHECK(MeshApi::GetMesh(ctx, obj).Value() == "/Game/Meshes/SM_Rock");
    REQUIRE(MeshApi::SetMaterial(ctx, obj, 2, "/Game/M_Rock"));
    CHECK(MeshApi::MaterialSlotCount(ctx, obj).Value() == 3);
    CHECK(MeshApi::GetMaterial(ctx, obj, 2).Value() == "/Game/M_Rock");
    REQUIRE(MeshApi::ResetMaterials(ctx, obj));
    CHECK(MeshApi::MaterialSlotCount(ctx, obj).Value() == 0);
}

TEST_CASE("Time reports host-supplied values; scale is settable", "[api][time]") {
    Scene scene;
    ApiContext ctx(scene, Environment::PlayInEditor);
    TimeState t;
    t.deltaTime = 0.016;
    t.unscaledDeltaTime = 0.016;
    t.elapsedTime = 1.5;
    t.frameCount = 90;
    t.fixedDeltaTime = 1.0 / 60.0;
    ctx.SetTime(t);

    CHECK(TimeApi::DeltaTime(ctx) == Approx(0.016));
    CHECK(TimeApi::FrameCount(ctx) == 90);
    CHECK(TimeApi::FixedDeltaTime(ctx) == Approx(1.0 / 60.0));
    REQUIRE(TimeApi::SetTimeScale(ctx, 0.5));
    CHECK(TimeApi::GetTimeScale(ctx) == Approx(0.5));
    CHECK_FALSE(TimeApi::SetTimeScale(ctx, -1.0));
}

TEST_CASE("Math API forwards to the engine math", "[api][math]") {
    CHECK(MathApi::Dot(Math::Vec3{1, 0, 0}, Math::Vec3{1, 0, 0}) == Approx(1.0f));
    CHECK(MathApi::Length(MathApi::Cross(Math::Vec3{1, 0, 0}, Math::Vec3{0, 1, 0})) == Approx(1.0f));
    CHECK(MathApi::Distance(Math::Vec3{0, 0, 0}, Math::Vec3{3, 4, 0}) == Approx(5.0f));
    const Math::Vec3 n = MathApi::Normalize(Math::Vec3{0, 0, 0});  // zero vector stays itself
    CHECK(n.x == Approx(0.0f));
}

TEST_CASE("Event bus: register, subscribe, dispatch, scoped release", "[api][events]") {
    Scene scene;
    ApiContext ctx(scene, Environment::PlayInEditor);
    EventApi::EventBus bus;

    const EventApi::EventId id = EventApi::Id("Game.ScoreChanged");
    REQUIRE(bus.Register(EventApi::EventInfo{id, "Game.ScoreChanged", ApiType::Int, "Score changed"}));

    int received = 0;
    i64 lastPayload = 0;
    {
        Result<EventApi::Subscription> sub = bus.Subscribe(
            id,
            [&](ApiContext&, const ApiValue& payload) {
                ++received;
                lastPayload = payload.AsInt();
            },
            ctx.GetSceneHandle().id);
        REQUIRE(sub);
        CHECK(bus.SubscriberCount(id) == 1);

        REQUIRE(bus.Dispatch(ctx, id, ApiValue{i64{42}}));
        CHECK(received == 1);
        CHECK(lastPayload == 42);

        // Payload-type mismatch is rejected.
        CHECK(bus.Dispatch(ctx, id, ApiValue{std::string("x")}).GetStatus() ==
              Status::InvalidParameter);
    }
    // Subscription token went out of scope -> auto-unsubscribed.
    CHECK(bus.SubscriberCount(id) == 0);
    REQUIRE(bus.Dispatch(ctx, id, ApiValue{i64{1}}));
    CHECK(received == 1);  // no live subscribers

    // Scene-scoped release.
    Result<EventApi::Subscription> keep =
        bus.Subscribe(id, [&](ApiContext&, const ApiValue&) { ++received; }, 777);
    REQUIRE(keep);
    CHECK(bus.SubscriberCount(id) == 1);
    CHECK(bus.ReleaseScene(777) == 1);
    CHECK(bus.SubscriberCount(id) == 0);

    // Dispatch to an unregistered event fails.
    CHECK(bus.Dispatch(ctx, EventApi::Id("Nope")).GetStatus() == Status::NotFound);
}

TEST_CASE("Contexts isolate scenes and environments", "[api][context]") {
    Scene authoring;
    Scene play;
    ApiContext editorCtx(authoring, Environment::EditorAuthoring);
    ApiContext playCtx(play, Environment::PlayInEditor);

    CHECK(editorCtx.IsEditorScene());
    CHECK(playCtx.IsRuntime());
    CHECK(editorCtx.GetSceneHandle() != playCtx.GetSceneHandle());

    // Mutating the play scene does not touch the authoring scene.
    EntityHandle e = EntityApi::Create(playCtx, "RuntimeOnly").Value();
    CHECK(playCtx.IsValid(e));
    CHECK(SceneApi::EntityCount(editorCtx) == 0);
    CHECK(SceneApi::EntityCount(playCtx) == 1);
}
