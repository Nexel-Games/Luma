#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <cmath>

#include "Luma/API/Api.h"
#include "Luma/Scene/Components.h"
#include "Luma/Scene/Scene.h"

using Catch::Approx;
using namespace Luma;
using namespace Luma::API;

TEST_CASE("Entity handles validate liveness, staleness and scene ownership", "[api][handle]") {
    Scene scene;
    ApiContext ctx(scene, Environment::PlayInEditor);

    Result<EntityHandle> created = SceneApi::CreateEntity(ctx, "Hero");
    REQUIRE(created);
    const EntityHandle h = created.Value();
    CHECK(ctx.IsValid(h));

    // Destroy -> handle goes stale deterministically.
    REQUIRE(SceneApi::DestroyEntity(ctx, h));
    CHECK_FALSE(ctx.IsValid(h));

    // A recycled index with the old version does not resolve.
    Result<EntityHandle> again = SceneApi::CreateEntity(ctx, "Hero2");
    REQUIRE(again);
    CHECK_FALSE(ctx.IsValid(h));   // old handle still invalid
    CHECK(ctx.IsValid(again.Value()));

    // Cross-scene: a handle from another scene never resolves here.
    Scene other;
    ApiContext otherCtx(other, Environment::PlayInEditor);
    Result<EntityHandle> inOther = SceneApi::CreateEntity(otherCtx, "Elsewhere");
    REQUIRE(inOther);
    CHECK_FALSE(ctx.IsValid(inOther.Value()));
    CHECK(otherCtx.IsValid(inOther.Value()));

    const EntityHandle invalid = EntityHandle::Invalid();
    CHECK(invalid.IsNull());
    CHECK_FALSE(ctx.IsValid(invalid));
}

TEST_CASE("Entity name, hierarchy and activation", "[api][entity]") {
    Scene scene;
    ApiContext ctx(scene, Environment::PlayInEditor);

    EntityHandle parent = EntityApi::Create(ctx, "Parent").Value();
    EntityHandle child = EntityApi::Create(ctx, "Child").Value();

    CHECK(EntityApi::GetName(ctx, parent).Value() == "Parent");
    REQUIRE(EntityApi::SetName(ctx, parent, "Renamed"));
    CHECK(EntityApi::GetName(ctx, parent).Value() == "Renamed");

    REQUIRE(EntityApi::SetParent(ctx, child, parent));
    CHECK(EntityApi::GetParent(ctx, child).Value() == parent);
    const std::vector<EntityHandle> kids = EntityApi::GetChildren(ctx, parent);
    REQUIRE(kids.size() == 1);
    CHECK(kids[0] == child);
    CHECK(EntityApi::IsDescendantOf(ctx, parent, child).Value());

    // Cycle rejected.
    CHECK_FALSE(EntityApi::SetParent(ctx, parent, child));

    // Activation via hide flag.
    CHECK(EntityApi::IsActive(ctx, child).Value());
    REQUIRE(EntityApi::SetActive(ctx, child, false));
    CHECK_FALSE(EntityApi::IsActive(ctx, child).Value());
    REQUIRE(EntityApi::SetActive(ctx, child, true));
    CHECK(EntityApi::IsActive(ctx, child).Value());
}

TEST_CASE("Transform read/write and direction vectors", "[api][transform]") {
    Scene scene;
    ApiContext ctx(scene, Environment::PlayInEditor);
    EntityHandle e = EntityApi::Create(ctx, "Obj").Value();

    REQUIRE(TransformApi::SetWorldPosition(ctx, e, Math::Vec3{1, 2, 3}));
    CHECK(TransformApi::GetWorldPosition(ctx, e).Value().x == Approx(1.0f));
    REQUIRE(TransformApi::Translate(ctx, e, Math::Vec3{1, 0, 0}));
    CHECK(TransformApi::GetWorldPosition(ctx, e).Value().x == Approx(2.0f));

    REQUIRE(TransformApi::SetEulerAngles(ctx, e, Math::Vec3{0, 90, 0}));
    const Math::Vec3 fwd = TransformApi::Forward(ctx, e).Value();
    // Yaw 90deg maps local +Z toward +X.
    CHECK(fwd.x == Approx(1.0f).margin(1e-4));
    CHECK(fwd.z == Approx(0.0f).margin(1e-4));

    // LookAt points forward at the target.
    REQUIRE(TransformApi::SetEulerAngles(ctx, e, Math::Vec3{0, 0, 0}));
    REQUIRE(TransformApi::SetWorldPosition(ctx, e, Math::Vec3{0, 0, 0}));
    REQUIRE(TransformApi::LookAt(ctx, e, Math::Vec3{0, 0, 10}, Math::Vec3{0, 1, 0}));
    const Math::Vec3 look = TransformApi::Forward(ctx, e).Value();
    CHECK(look.z == Approx(1.0f).margin(1e-3));

    // Non-finite input rejected.
    const f32 nan = std::nanf("");
    CHECK_FALSE(TransformApi::SetWorldPosition(ctx, e, Math::Vec3{nan, 0, 0}));
}

TEST_CASE("Component add/remove and reflection-driven property access", "[api][component]") {
    Scene scene;
    ApiContext ctx(scene, Environment::PlayInEditor);
    EntityHandle e = EntityApi::Create(ctx, "Lamp").Value();

    CHECK_FALSE(ComponentApi::Has(ctx, e, "Light"));
    REQUIRE(ComponentApi::Add(ctx, e, "Light"));
    CHECK(ComponentApi::Has(ctx, e, "Light"));
    // Adding twice fails.
    CHECK_FALSE(ComponentApi::Add(ctx, e, "Light"));

    Result<ComponentHandle> handle = ComponentApi::Get(ctx, e, "Light");
    REQUIRE(handle);
    CHECK(ComponentApi::HandleType(handle.Value()).Value() == "Light");

    // Scalar property.
    REQUIRE(ComponentApi::SetProperty(ctx, handle.Value(), "intensity", ApiValue{f64{7.5}}));
    Result<ApiValue> intensity = ComponentApi::GetProperty(ctx, handle.Value(), "intensity");
    REQUIRE(intensity);
    CHECK(intensity.Value().AsFloat() == Approx(7.5));

    // Vector (color) property round-trips.
    REQUIRE(ComponentApi::SetProperty(ctx, handle.Value(), "color",
                                      ApiValue{Math::Vec3{0.25f, 0.5f, 0.75f}}));
    Result<ApiValue> color = ComponentApi::GetProperty(ctx, handle.Value(), "color");
    REQUIRE(color);
    CHECK(color.Value().AsVec3().y == Approx(0.5f));

    // Unknown property.
    CHECK_FALSE(ComponentApi::GetProperty(ctx, handle.Value(), "nope"));

    // Component handle stays safe after removal.
    REQUIRE(ComponentApi::Remove(ctx, e, "Light"));
    CHECK_FALSE(ComponentApi::GetProperty(ctx, handle.Value(), "intensity"));

    // GetTypeInfo reports inferred property types.
    Result<ComponentApi::ComponentTypeInfo> info = ComponentApi::GetTypeInfo("Light");
    REQUIRE(info);
    bool sawIntensity = false;
    for (const auto& p : info.Value().properties) {
        if (p.name == "intensity") {
            sawIntensity = true;
            CHECK(p.type == ApiType::Float);
        }
    }
    CHECK(sawIntensity);
}

TEST_CASE("Operations on invalid entities return InvalidEntity", "[api][error]") {
    Scene scene;
    ApiContext ctx(scene, Environment::PlayInEditor);
    const EntityHandle bogus = EntityHandle::Invalid();
    CHECK(EntityApi::GetName(ctx, bogus).GetStatus() == Status::InvalidEntity);
    CHECK(TransformApi::GetWorldPosition(ctx, bogus).GetStatus() == Status::InvalidEntity);
    CHECK(ComponentApi::Get(ctx, bogus, "Transform").GetStatus() == Status::InvalidEntity);
}
