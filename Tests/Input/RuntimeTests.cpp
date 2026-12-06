#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <memory>

#include "Luma/Input/Asset/InputAssetTemplates.h"
#include "Luma/Input/Devices/DeviceManager.h"
#include "Luma/Input/Devices/KeyboardDevice.h"
#include "Luma/Input/Devices/MouseDevice.h"
#include "Luma/Input/Runtime/InputInstance.h"

using namespace Luma;
using namespace Luma::Input;
using Catch::Approx;

namespace {
struct Rig {
    DeviceManager mgr;
    KeyboardDevice* kb = nullptr;
    DeviceId kbId{};
    Rig() {
        auto k = std::make_unique<KeyboardDevice>();
        kb = k.get();
        kbId = mgr.Register(std::move(k));
    }
};
}  // namespace

TEST_CASE("Move composite reads Vector2 from keyboard", "[input][runtime]") {
    Rig rig;
    InputActionAsset asset = BuildTemplate(InputTemplate::BasicPlayer, "A");
    InputInstance inst(asset, rig.mgr);
    inst.EnableMap("Player");

    rig.kb->SetKey(Key::D, true, 1.0);
    inst.Update(1.0);
    auto v = inst.ReadVector2("Player", "Move");
    CHECK(v.x == Approx(1.0f));
    CHECK(v.y == Approx(0.0f));

    // Diagonal normalizes to unit length.
    rig.kb->SetKey(Key::W, true, 1.1);
    inst.Update(1.1);
    v = inst.ReadVector2("Player", "Move");
    CHECK(std::sqrt(v.x * v.x + v.y * v.y) == Approx(1.0f));
}

TEST_CASE("Jump button edges: pressed / released this update", "[input][runtime]") {
    Rig rig;
    InputActionAsset asset = BuildTemplate(InputTemplate::BasicPlayer, "A");
    InputInstance inst(asset, rig.mgr);
    inst.EnableMap("Player");

    rig.kb->SetKey(Key::Space, true, 1.0);
    inst.Update(1.0);
    CHECK(inst.IsPressed("Player", "Jump"));
    CHECK(inst.WasPressedThisUpdate("Player", "Jump"));

    inst.Update(1.1);  // still held
    CHECK(inst.IsPressed("Player", "Jump"));
    CHECK_FALSE(inst.WasPressedThisUpdate("Player", "Jump"));

    rig.kb->SetKey(Key::Space, false, 1.2);
    inst.Update(1.2);
    CHECK_FALSE(inst.IsPressed("Player", "Jump"));
    CHECK(inst.WasReleasedThisUpdate("Player", "Jump"));
}

TEST_CASE("Disabled map stops responding", "[input][runtime]") {
    Rig rig;
    InputActionAsset asset = BuildTemplate(InputTemplate::BasicPlayer, "A");
    InputInstance inst(asset, rig.mgr);
    inst.EnableMap("Player");

    rig.kb->SetKey(Key::Space, true, 1.0);
    inst.Update(1.0);
    CHECK(inst.IsPressed("Player", "Jump"));

    inst.DisableMap("Player");
    inst.Update(1.1);
    CHECK_FALSE(inst.ReadBool("Player", "Jump"));
    CHECK(inst.GetPhase("Player", "Jump") == ActionPhase::Disabled);
}

TEST_CASE("Context switch does not fire a held control (initial state)",
          "[input][runtime]") {
    Rig rig;
    InputActionAsset asset = BuildTemplate(InputTemplate::Combined, "A");
    InputInstance inst(asset, rig.mgr);
    inst.EnableMap("Player");

    // Hold Space (Player.Jump).
    rig.kb->SetKey(Key::Space, true, 1.0);
    inst.Update(1.0);
    CHECK(inst.IsPressed("Player", "Jump"));

    // Switch to Vehicle; Space is still held and maps to Handbrake.
    inst.SwitchMap("Vehicle");
    inst.Update(1.1);
    CHECK_FALSE(inst.IsPressed("Vehicle", "Handbrake"));  // not fired by carried hold

    // Release and re-press -> now it activates.
    rig.kb->SetKey(Key::Space, false, 1.2);
    inst.Update(1.2);
    rig.kb->SetKey(Key::Space, true, 1.3);
    inst.Update(1.3);
    CHECK(inst.IsPressed("Vehicle", "Handbrake"));
}

TEST_CASE("Action events dispatch to subscribers", "[input][runtime]") {
    Rig rig;
    InputActionAsset asset = BuildTemplate(InputTemplate::BasicPlayer, "A");
    InputInstance inst(asset, rig.mgr);
    inst.EnableMap("Player");

    int performed = 0;
    inst.Subscribe([&](const ActionEvent& e) {
        if (e.actionName == "Jump" && e.phase == ActionPhase::Performed) ++performed;
    });
    rig.kb->SetKey(Key::Space, true, 1.0);
    inst.Update(1.0);
    CHECK(performed == 1);
}

TEST_CASE("Independent instances via device pairing", "[input][runtime]") {
    DeviceManager mgr;
    auto k1 = std::make_unique<KeyboardDevice>();
    auto k2 = std::make_unique<KeyboardDevice>();
    KeyboardDevice* kb1 = k1.get();
    KeyboardDevice* kb2 = k2.get();
    DeviceId id1 = mgr.Register(std::move(k1));
    DeviceId id2 = mgr.Register(std::move(k2));

    InputActionAsset asset = BuildTemplate(InputTemplate::BasicPlayer, "A");
    InputInstance p1(asset, mgr);
    InputInstance p2(asset, mgr);
    p1.AssignDevice(id1);
    p2.AssignDevice(id2);
    p1.EnableMap("Player");
    p2.EnableMap("Player");

    kb1->SetKey(Key::Space, true, 1.0);
    (void)kb2;
    p1.Update(1.0);
    p2.Update(1.0);
    CHECK(p1.IsPressed("Player", "Jump"));
    CHECK_FALSE(p2.IsPressed("Player", "Jump"));  // player 2 unaffected (spec §22)
}

TEST_CASE("Hold interaction on an action", "[input][runtime]") {
    Rig rig;
    InputActionAsset asset = BuildTemplate(InputTemplate::BasicPlayer, "A");
    InputAction* jump = asset.FindAction("Player", "Jump");
    REQUIRE(jump);
    InputFeature hold;
    hold.type = "Hold";
    hold.SetNumber("duration", 0.4);
    jump->interactions.push_back(hold);

    InputInstance inst(asset, rig.mgr);
    inst.EnableMap("Player");

    rig.kb->SetKey(Key::Space, true, 1.0);
    inst.Update(1.0);
    CHECK(inst.GetPhase("Player", "Jump") == ActionPhase::Started);
    inst.Update(1.25);
    CHECK_FALSE(inst.WasPerformedThisUpdate("Player", "Jump"));
    inst.Update(1.5);  // duration reached (0.5 >= 0.4)
    CHECK(inst.WasPerformedThisUpdate("Player", "Jump"));
}

TEST_CASE("Runtime binding override redirects an action", "[input][runtime]") {
    Rig rig;
    InputActionAsset asset = BuildTemplate(InputTemplate::BasicPlayer, "A");
    InputInstance inst(asset, rig.mgr);
    inst.EnableMap("Player");

    const Guid spaceBinding = asset.FindAction("Player", "Jump")->bindings[0].id;
    inst.ApplyBindingOverride(spaceBinding, "<Keyboard>/j");

    rig.kb->SetKey(Key::Space, true, 1.0);
    inst.Update(1.0);
    CHECK_FALSE(inst.IsPressed("Player", "Jump"));  // Space no longer bound

    rig.kb->SetKey(Key::J, true, 1.1);
    inst.Update(1.1);
    CHECK(inst.IsPressed("Player", "Jump"));  // new binding works
}
