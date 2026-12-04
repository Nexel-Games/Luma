#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <atomic>
#include <thread>
#include <vector>

#include "Luma/API/Api.h"
#include "Luma/Scene/Scene.h"

using Catch::Approx;
using namespace Luma;
using namespace Luma::API;

TEST_CASE("Function ids are stable and collision-checked", "[api][registry]") {
    const FunctionId a = MakeFunctionId("Transform", "GetWorldPosition");
    const FunctionId b = MakeFunctionId("Transform", "GetWorldPosition");
    const FunctionId c = MakeFunctionId("Transform", "SetWorldPosition");
    CHECK(a == b);
    CHECK(a != c);
    CHECK(a.IsValid());

    ApiRegistry reg;
    FunctionBuilder fb("Test", "Fn");
    fb.Returns(ApiType::Int).AnyThread().Invoke([](ApiContext&, std::span<const ApiValue>) {
        return Result<ApiValue>(ApiValue{i64{7}});
    });
    REQUIRE(reg.Register(fb.Build()));
    // Second registration with the same key collides.
    FunctionBuilder fb2("Test", "Fn");
    fb2.AnyThread().Invoke([](ApiContext&, std::span<const ApiValue>) { return Result<ApiValue>(ApiValue{}); });
    Result<FunctionId> second = reg.Register(fb2.Build());
    CHECK_FALSE(second);
    CHECK(second.GetStatus() == Status::AlreadyExists);
}

TEST_CASE("Builtin API registers functions across namespaces", "[api][registry]") {
    ApiRegistry& reg = Registry();
    CHECK(reg.Size() > 30);
    CHECK(reg.Find("Transform", "GetWorldPosition") != nullptr);
    CHECK(reg.Find("Math", "Dot") != nullptr);
    CHECK(reg.Find("Scene", "CreateEntity") != nullptr);
    // Namespaces present.
    const std::vector<std::string> ns = reg.Namespaces();
    bool hasTransform = false;
    for (const std::string& s : ns) if (s == "Transform") hasTransform = true;
    CHECK(hasTransform);
    // Metadata is present on a function.
    const ApiFunctionDesc* fn = reg.Find("Transform", "SetWorldPosition");
    REQUIRE(fn != nullptr);
    REQUIRE(fn->params.size() == 2);
    CHECK(fn->params[0].type == ApiType::Entity);
    CHECK(fn->params[1].type == ApiType::Vec3);
}

TEST_CASE("Typed and registered invocation paths agree", "[api][registry][invoke]") {
    Scene scene;
    ApiContext ctx(scene, Environment::PlayInEditor);

    const Math::Vec3 a{1, 2, 3};
    const Math::Vec3 b{4, 5, 6};
    const f32 typed = MathApi::Dot(a, b);

    std::vector<ApiValue> args = {ApiValue{a}, ApiValue{b}};
    Result<ApiValue> viaRegistry = Registry().Invoke("Math", "Dot", ctx, args);
    REQUIRE(viaRegistry);
    CHECK(viaRegistry.Value().AsFloat() == Approx(typed));
}

TEST_CASE("Invocation validates arity and parameter types", "[api][registry][invoke]") {
    Scene scene;
    ApiContext ctx(scene, Environment::PlayInEditor);

    // Too few args.
    std::vector<ApiValue> none;
    Result<ApiValue> r1 = Registry().Invoke("Math", "Dot", ctx, none);
    CHECK_FALSE(r1);
    CHECK(r1.GetStatus() == Status::InvalidParameter);

    // Wrong type (string where a Vec3 is expected).
    std::vector<ApiValue> bad = {ApiValue{std::string("x")}, ApiValue{Math::Vec3{}}};
    Result<ApiValue> r2 = Registry().Invoke("Math", "Dot", ctx, bad);
    CHECK_FALSE(r2);
    CHECK(r2.GetStatus() == Status::InvalidParameter);
}

TEST_CASE("Permissions are enforced on invocation", "[api][registry][permission]") {
    Scene scene;
    // A read-only context lacking CreateEntities.
    ApiContext ctx(scene, Environment::PlayInEditor,
                   Permission::ReadScene | Permission::ReadComponents);
    std::vector<ApiValue> args = {ApiValue{std::string("Thing")}};
    Result<ApiValue> r = Registry().Invoke("Scene", "CreateEntity", ctx, args);
    CHECK_FALSE(r);
    CHECK(r.GetStatus() == Status::PermissionDenied);
}

TEST_CASE("Owner-thread mutations are rejected off-thread", "[api][registry][thread]") {
    Scene scene;
    ApiContext ctx(scene, Environment::PlayInEditor);  // owner = this thread

    std::atomic<int> status{-1};
    std::thread worker([&] {
        std::vector<ApiValue> args = {ApiValue{std::string("Thing")}};
        Result<ApiValue> r = Registry().Invoke("Scene", "CreateEntity", ctx, args);
        status.store(static_cast<int>(r.GetStatus()));
    });
    worker.join();
    CHECK(status.load() == static_cast<int>(Status::WrongThread));

    // A pure any-thread function is fine off-thread.
    std::atomic<bool> ok{false};
    std::thread w2([&] {
        std::vector<ApiValue> args = {ApiValue{Math::Vec3{1, 0, 0}}, ApiValue{Math::Vec3{1, 0, 0}}};
        ok.store(static_cast<bool>(Registry().Invoke("Math", "Dot", ctx, args)));
    });
    w2.join();
    CHECK(ok.load());
}

TEST_CASE("Runtime/editor availability gates invocation", "[api][registry][env]") {
    Scene scene;
    // Animation.Play is runtime-only; an editor-authoring context must reject it.
    ApiContext editor(scene, Environment::EditorAuthoring);
    const Entity e = scene.CreateEntity("Rig");
    scene.Registry().emplace<AnimationPlayerComponent>(e);
    std::vector<ApiValue> args = {ApiValue{editor.Handle(e)}, ApiValue{std::string("Walk")}};
    Result<ApiValue> r = Registry().Invoke("Animation", "Play", editor, args);
    CHECK_FALSE(r);
    CHECK(r.GetStatus() == Status::UnsupportedOperation);
}

TEST_CASE("API version compatibility", "[api][version]") {
    CHECK(IsCompatible(ApiVersion{1, 0, 0}));
    CHECK(IsCompatible(ApiVersion{1, 0, 0}, ApiVersion{1, 2, 0}));
    CHECK_FALSE(IsCompatible(ApiVersion{2, 0, 0}, ApiVersion{1, 0, 0}));
}
