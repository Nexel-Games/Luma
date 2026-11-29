#include <catch2/catch_test_macros.hpp>

#include <memory>

#include "Luma/UI/CanvasService.h"

using namespace Luma::UI;

namespace {
std::shared_ptr<const CanvasAsset> MakeHudAsset() {
    CanvasAsset asset = CanvasAsset::CreateDefault("HUD");
    CanvasElementDefinition bar;
    bar.id = {asset.assetId.high, 10};
    bar.parent = asset.rootId;
    bar.type = "ProgressBar";
    bar.name = "Health";
    asset.elements.push_back(bar);
    return std::make_shared<const CanvasAsset>(std::move(asset));
}
}

TEST_CASE("Canvas instances share immutable assets but isolate mutable state",
          "[ui][canvas][runtime]") {
    CanvasService service;
    auto asset = MakeHudAsset();
    auto first = service.Instantiate(asset);
    auto second = service.Instantiate(asset);
    REQUIRE(first);
    REQUIRE(second);
    REQUIRE(service.Size() == 2);
    CanvasInstance* a = service.Resolve(first.handle);
    CanvasInstance* b = service.Resolve(second.handle);
    REQUIRE(a != nullptr);
    REQUIRE(b != nullptr);
    CHECK(a->AssetResource().get() == b->AssetResource().get());
    CHECK(a->Elements().InstanceId() != b->Elements().InstanceId());

    const ElementId healthId = asset->elements[1].id;
    ElementHandle aHealth = a->Elements().FindById(healthId);
    ElementHandle bHealth = b->Elements().FindById(healthId);
    REQUIRE(aHealth);
    REQUIRE(bHealth);
    a->Elements().Resolve(aHealth)->name = "DamagedHealth";
    a->Elements().Resolve(aHealth)->visible = false;
    CHECK(b->Elements().Resolve(bHealth)->name == "Health");
    CHECK(b->Elements().Resolve(bHealth)->visible);
    CHECK(asset->elements[1].name == "Health");
}

TEST_CASE("Destroyed Canvas instance and element handles stay stale after slot reuse",
          "[ui][canvas][runtime][handles]") {
    CanvasService service;
    auto first = service.Instantiate(MakeHudAsset());
    REQUIRE(first);
    CanvasInstanceHandle staleInstance = first.handle;
    ElementHandle staleElement = service.Resolve(first.handle)->Elements().FindByPath("Health").handle;
    REQUIRE(staleElement);
    REQUIRE(service.Destroy(first.handle));
    CHECK(service.Resolve(staleInstance) == nullptr);

    auto replacement = service.Instantiate(MakeHudAsset());
    REQUIRE(replacement);
    CHECK(replacement.handle.slot == staleInstance.slot);
    CHECK(replacement.handle.generation != staleInstance.generation);
    CHECK(service.Resolve(staleInstance) == nullptr);
    CHECK(service.Resolve(replacement.handle)->Elements().Resolve(staleElement) == nullptr);
}

TEST_CASE("Canvas service rejects handles from another service", "[ui][canvas][runtime][handles]") {
    CanvasService first;
    CanvasService second;
    auto instance = first.Instantiate(MakeHudAsset());
    REQUIRE(instance);
    CHECK(second.Resolve(instance.handle) == nullptr);
    CHECK_FALSE(second.Destroy(instance.handle));
}

TEST_CASE("Canvas ownership cleanup preserves persistent instances", "[ui][canvas][runtime]") {
    CanvasService service;
    auto asset = MakeHudAsset();
    auto sceneA = service.Instantiate(asset, {CanvasOwnership::Scene, 1, 0});
    auto sceneB = service.Instantiate(asset, {CanvasOwnership::Scene, 2, 0});
    auto ownerA = service.Instantiate(asset, {CanvasOwnership::Owner, 1, 44});
    auto persistent = service.Instantiate(asset, {CanvasOwnership::Persistent, 1, 0});
    REQUIRE(sceneA);
    REQUIRE(sceneB);
    REQUIRE(ownerA);
    REQUIRE(persistent);

    CHECK(service.DestroyForScene(1) == 1);
    CHECK(service.Resolve(sceneA.handle) == nullptr);
    CHECK(service.Resolve(sceneB.handle) != nullptr);
    CHECK(service.DestroyForOwner(44) == 1);
    CHECK(service.Resolve(ownerA.handle) == nullptr);
    CHECK(service.DestroyTransient() == 1);
    CHECK(service.Resolve(sceneB.handle) == nullptr);
    CHECK(service.Resolve(persistent.handle) != nullptr);
    CHECK(service.Size() == 1);
}

TEST_CASE("Invalid Canvas Asset does not allocate a runtime slot", "[ui][canvas][runtime]") {
    CanvasService service;
    CanvasAsset invalid = CanvasAsset::CreateDefault();
    invalid.elements.push_back(invalid.elements.front());
    auto result = service.Instantiate(std::make_shared<const CanvasAsset>(std::move(invalid)));
    CHECK_FALSE(result);
    CHECK(result.error.find("UI-HIERARCHY-001") != std::string::npos);
    CHECK(service.Size() == 0);
}
