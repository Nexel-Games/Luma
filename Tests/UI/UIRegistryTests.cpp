#include <catch2/catch_test_macros.hpp>

#include "Luma/UI/UIElementTypeRegistry.h"
#include "Luma/UI/UIRegistry.h"

using namespace Luma::UI;

TEST_CASE("UI Registry creates and resolves an independent hierarchy", "[ui][registry]") {
    Registry registry;
    auto panel = registry.CreateElement("Panel", registry.Root(), "HUD");
    auto text = registry.CreateElement("Text", panel.handle, "Health");

    REQUIRE(panel);
    REQUIRE(text);
    CHECK(registry.Size() == 3);
    CHECK(registry.Resolve(text.handle)->parent == panel.handle);
    CHECK(registry.FindById(registry.Resolve(text.handle)->id) == text.handle);
    CHECK(registry.FindByPath("Canvas/HUD/Health").handle == text.handle);
}

TEST_CASE("UI Registry rejects invalid hierarchy operations", "[ui][registry]") {
    Registry registry;
    auto parent = registry.CreateElement("Container", registry.Root(), "Parent");
    auto child = registry.CreateElement("Container", parent.handle, "Child");

    CHECK(registry.Reparent(registry.Root(), child.handle) == RegistryError::RootOperation);
    CHECK(registry.Reparent(parent.handle, child.handle) == RegistryError::HierarchyCycle);
    CHECK(registry.DestroyElement(registry.Root()) == RegistryError::RootOperation);
}

TEST_CASE("UI Registry invalidates stale handles after slot reuse", "[ui][registry][handles]") {
    Registry registry;
    auto first = registry.CreateElement("Text", registry.Root(), "First");
    REQUIRE(first);
    ElementHandle stale = first.handle;
    REQUIRE(registry.DestroyElement(first.handle) == RegistryError::None);
    CHECK(registry.Resolve(stale) == nullptr);

    auto replacement = registry.CreateElement("Text", registry.Root(), "Replacement");
    REQUIRE(replacement);
    CHECK(replacement.handle.slot == stale.slot);
    CHECK(replacement.handle.generation != stale.generation);
    CHECK(registry.Resolve(stale) == nullptr);
}

TEST_CASE("UI handles cannot cross Canvas Instance boundaries", "[ui][registry][handles]") {
    Registry first;
    Registry second;
    auto element = first.CreateElement("Panel", first.Root(), "HUD");
    REQUIRE(element);
    CHECK(second.Resolve(element.handle) == nullptr);
}

TEST_CASE("UI Registry preserves persistent IDs and rejects duplicates", "[ui][registry]") {
    Registry registry;
    ElementId id{42, 99};
    auto first = registry.CreateElement("Panel", registry.Root(), "One", id);
    auto duplicate = registry.CreateElement("Panel", registry.Root(), "Two", id);
    REQUIRE(first);
    CHECK(duplicate.error == RegistryError::DuplicateId);
    REQUIRE(registry.Reparent(first.handle, registry.Root()) == RegistryError::None);
    CHECK(registry.Resolve(first.handle)->id == id);
}

TEST_CASE("UI path lookup reports ambiguous names", "[ui][registry]") {
    Registry registry;
    REQUIRE(registry.CreateElement("Text", registry.Root(), "Label"));
    REQUIRE(registry.CreateElement("Text", registry.Root(), "Label"));
    CHECK(registry.FindByPath("Label").error == RegistryError::AmbiguousPath);
}

TEST_CASE("UI element types use plugin-safe registration", "[ui][registry][types]") {
    ElementTypeRegistry registry;
    std::string error;
    auto token = registry.Register({"Plugin.Gauge", "Gauge", "Controls", "Plugin", {}, {}},
                                   &error);
    REQUIRE(token);
    CHECK(registry.Find("Plugin.Gauge") != nullptr);
    CHECK_FALSE(registry.Register({"Plugin.Gauge", "Other", "Controls", "Other", {}, {}},
                                  &error));
    token.Reset();
    CHECK(registry.Find("Plugin.Gauge") == nullptr);
}
