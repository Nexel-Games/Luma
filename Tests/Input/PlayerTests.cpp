#include <catch2/catch_test_macros.hpp>

#include <memory>

#include "Luma/Input/Asset/InputAssetTemplates.h"
#include "Luma/Input/Devices/DeviceManager.h"
#include "Luma/Input/Devices/KeyboardDevice.h"
#include "Luma/Input/Runtime/PlayerManager.h"

using namespace Luma;
using namespace Luma::Input;

TEST_CASE("PlayerManager keeps local players independent", "[input][players]") {
    DeviceManager mgr;
    auto k1 = std::make_unique<KeyboardDevice>();
    auto k2 = std::make_unique<KeyboardDevice>();
    KeyboardDevice* kb1 = k1.get();
    KeyboardDevice* kb2 = k2.get();
    DeviceId id1 = mgr.Register(std::move(k1));
    DeviceId id2 = mgr.Register(std::move(k2));

    InputActionAsset asset = BuildTemplate(InputTemplate::BasicPlayer, "A");
    PlayerManager pm(asset, mgr);

    int joined = -1, left = -1;
    pm.Subscribe([&](int i, bool j) { (j ? joined : left) = i; });

    const int p0 = pm.AddPlayer({id1});
    CHECK(joined == p0);
    const int p1 = pm.AddPlayer({id2});
    CHECK(pm.PlayerCount() == 2);

    pm.Player(p0)->EnableMap("Player");
    pm.Player(p1)->EnableMap("Player");

    kb1->SetKey(Key::Space, true, 1.0);
    (void)kb2;
    pm.UpdateAll(1.0);
    CHECK(pm.Player(p0)->IsPressed("Player", "Jump"));
    CHECK_FALSE(pm.Player(p1)->IsPressed("Player", "Jump"));

    pm.RemovePlayer(p0);
    CHECK(left == p0);
    CHECK(pm.PlayerCount() == 1);
    CHECK(pm.Player(p0) == nullptr);
}
