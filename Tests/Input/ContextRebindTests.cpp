#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <memory>

#include "Luma/Input/Asset/InputAssetTemplates.h"
#include "Luma/Input/Devices/DeviceManager.h"
#include "Luma/Input/Devices/KeyboardDevice.h"
#include "Luma/Input/Devices/MouseDevice.h"
#include "Luma/Input/Rebinding/BindingOverrides.h"
#include "Luma/Input/Rebinding/RebindingOperation.h"
#include "Luma/Input/Runtime/InputContextStack.h"
#include "Luma/Input/Runtime/InputInstance.h"

using namespace Luma;
using namespace Luma::Input;

namespace {
bool Contains(const std::vector<std::string>& v, const std::string& s) {
    return std::find(v.begin(), v.end(), s) != v.end();
}
}  // namespace

TEST_CASE("Context stack: additive contexts union", "[input][context]") {
    InputContextStack stack;
    stack.Push({"Global", {"Global"}, false, 0});
    stack.Push({"Player", {"Player"}, false, 10});
    auto eff = stack.EffectiveMaps();
    CHECK(Contains(eff, "Player"));
    CHECK(Contains(eff, "Global"));
}

TEST_CASE("Context stack: exclusive blocks lower contexts", "[input][context]") {
    InputContextStack stack;
    stack.Push({"Global", {"Global"}, false, 0});
    stack.Push({"Player", {"Player"}, false, 10});
    stack.Push({"Pause", {"UI"}, true, 100});  // exclusive
    auto eff = stack.EffectiveMaps();
    CHECK(Contains(eff, "UI"));
    CHECK_FALSE(Contains(eff, "Player"));  // blocked
    CHECK_FALSE(Contains(eff, "Global"));

    stack.Pop();  // remove the exclusive context -> restore previous
    eff = stack.EffectiveMaps();
    CHECK(Contains(eff, "Player"));
    CHECK(Contains(eff, "Global"));
}

TEST_CASE("Context stack applies to an instance", "[input][context]") {
    DeviceManager mgr;
    mgr.Register(std::make_unique<KeyboardDevice>());
    InputActionAsset asset = BuildTemplate(InputTemplate::Combined, "A");
    InputInstance inst(asset, mgr);

    InputContextStack stack;
    stack.Push({"Global", {"Global"}, false, 0});
    stack.Push({"Player", {"Player"}, false, 10});
    stack.Apply(inst);
    CHECK(inst.IsMapEnabled("Player"));
    CHECK(inst.IsMapEnabled("Global"));
    CHECK_FALSE(inst.IsMapEnabled("Vehicle"));

    stack.Push({"Pause", {"UI"}, true, 100});
    stack.Apply(inst);
    CHECK(inst.IsMapEnabled("UI"));
    CHECK_FALSE(inst.IsMapEnabled("Player"));
}

TEST_CASE("Rebinding captures the next pressed control", "[input][rebind]") {
    DeviceManager mgr;
    auto k = std::make_unique<KeyboardDevice>();
    KeyboardDevice* kb = k.get();
    mgr.Register(std::move(k));

    RebindingOperation op(mgr, RebindOptions{});
    op.Start(0.0);
    CHECK(op.State() == RebindingOperation::Status::Listening);

    kb->SetKey(Key::K, true, 1.0);
    CHECK(op.Update(1.0) == RebindingOperation::Status::Completed);
    CHECK(op.CapturedPath() == "<Keyboard>/k");
}

TEST_CASE("Rebinding ignores pointer motion", "[input][rebind]") {
    DeviceManager mgr;
    auto k = std::make_unique<KeyboardDevice>();
    KeyboardDevice* kb = k.get();
    mgr.Register(std::move(k));
    auto m = std::make_unique<MouseDevice>();
    MouseDevice* mouse = m.get();
    mgr.Register(std::move(m));

    RebindingOperation op(mgr, RebindOptions{});  // excludePointerMotion = true
    op.Start(0.0);
    mouse->AddDelta({50.0f, 20.0f}, 1.0);
    CHECK(op.Update(1.0) == RebindingOperation::Status::Listening);  // not captured
    kb->SetKey(Key::B, true, 1.1);
    CHECK(op.Update(1.1) == RebindingOperation::Status::Completed);
    CHECK(op.CapturedPath() == "<Keyboard>/b");
}

TEST_CASE("Rebinding ignores a control already held at start", "[input][rebind]") {
    DeviceManager mgr;
    auto k = std::make_unique<KeyboardDevice>();
    KeyboardDevice* kb = k.get();
    mgr.Register(std::move(k));

    kb->SetKey(Key::A, true, 0.0);  // already held before listening
    RebindingOperation op(mgr, RebindOptions{});
    op.Start(0.0);
    CHECK(op.Update(0.1) == RebindingOperation::Status::Listening);  // A not captured

    kb->SetKey(Key::B, true, 0.2);  // a fresh press
    CHECK(op.Update(0.2) == RebindingOperation::Status::Completed);
    CHECK(op.CapturedPath() == "<Keyboard>/b");
}

TEST_CASE("Rebinding times out", "[input][rebind]") {
    DeviceManager mgr;
    mgr.Register(std::make_unique<KeyboardDevice>());
    RebindOptions opt;
    opt.timeout = 1.0;
    RebindingOperation op(mgr, opt);
    op.Start(0.0);
    CHECK(op.Update(0.5) == RebindingOperation::Status::Listening);
    CHECK(op.Update(1.0) == RebindingOperation::Status::TimedOut);
}

TEST_CASE("Binding overrides persist through JSON", "[input][rebind]") {
    BindingOverrideMap m;
    const Guid a = Guid::Generate();
    const Guid b = Guid::Generate();
    m[a] = "<Keyboard>/j";
    m[b] = "<Gamepad>/buttonNorth";

    const std::string json = SaveBindingOverridesJson(m);
    BindingOverrideMap back = LoadBindingOverridesJson(json);
    REQUIRE(back.size() == 2);
    CHECK(back[a] == "<Keyboard>/j");
    CHECK(back[b] == "<Gamepad>/buttonNorth");
}
