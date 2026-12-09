#include "Luma/Input/Engine/InputSceneSystem.h"

#include "Luma/Input/Core/InputClock.h"
#include "Luma/Input/Devices/KeyboardDevice.h"
#include "Luma/Input/Runtime/CursorControl.h"
#include "Luma/Input/Devices/MouseDevice.h"
#include "Luma/Input/Engine/InputComponent.h"
#include "Luma/Input/Runtime/InputState.h"
#include "Luma/Input/Runtime/RuntimeInput.h"
#include "Luma/Input/Serialization/InputAssetSerializer.h"
#include "Luma/Scene/Scene.h"

namespace Luma::Input {

InputSceneSystem::InputSceneSystem(InputSceneSystemServices services)
    : m_services(std::move(services)) {}

void InputSceneSystem::EnsureDevices() {
    if (m_keyboard != nullptr) return;
    auto keyboard = std::make_unique<KeyboardDevice>();
    auto mouse = std::make_unique<MouseDevice>();
    m_keyboard = keyboard.get();
    m_mouse = mouse.get();
    m_devices.Register(std::move(keyboard));
    m_devices.Register(std::move(mouse));
}

void InputSceneSystem::OnPlayBegin(Luma::Scene& scene) {
    EnsureDevices();
    m_players.clear();
    ActiveInput().Clear();
    DesiredCursor() = {};  // start each run with the cursor free; the graph opts in

    auto& registry = scene.Registry();
    for (Luma::Entity entity : registry.view<InputComponent>()) {
        const InputComponent& config = registry.get<InputComponent>(entity);
        if (!config.inputEnabled || config.inputAsset.empty()) continue;
        if (!m_services.resolveInputAsset) continue;
        const auto file = m_services.resolveInputAsset(config.inputAsset);
        if (!file) continue;
        LoadResult loaded = LoadFromFile(*file);
        if (!loaded.ok) continue;

        Player player;
        player.asset = std::make_shared<InputActionAsset>(std::move(loaded.asset));
        player.instance = std::make_unique<InputInstance>(*player.asset, m_devices);
        player.playerIndex = config.playerIndex;
        if (config.autoEnableInput) {
            if (!config.defaultActionMap.empty())
                player.instance->EnableMap(config.defaultActionMap);
            else if (player.asset->defaultActionMap.IsValid())
                player.instance->EnableMap(player.asset->defaultActionMap);
            else if (!player.asset->maps.empty())
                player.instance->EnableMap(player.asset->maps.front().name);
        }
        ActiveInput().Register(player.playerIndex, player.instance.get(), player.asset.get());
        m_players.push_back(std::move(player));
    }
}

void InputSceneSystem::FeedDevices() {
    const InputTime now = ProcessInputTime();
    // Roll device state forward (current -> previous) before applying this
    // frame's raw state, so pressed/released edges resolve correctly.
    m_devices.BeginFrame();
    if (m_keyboard != nullptr) {
        const InputState& raw = Runtime();
        for (i32 k = 0; k < InputState::kKeyCount; ++k)
            m_keyboard->SetKey(static_cast<Key>(k), raw.KeyDown(static_cast<Key>(k)), now);
    }
    if (m_mouse != nullptr) {
        const InputState& raw = Runtime();
        m_mouse->SetButton(MouseButton::Left, raw.MouseDown(MouseButton::Left), now);
        m_mouse->SetButton(MouseButton::Right, raw.MouseDown(MouseButton::Right), now);
        m_mouse->SetButton(MouseButton::Middle, raw.MouseDown(MouseButton::Middle), now);
        m_mouse->SetPosition(raw.MousePosition(), now);
        m_mouse->AddDelta(raw.MouseDelta(), now);
        m_mouse->AddScroll(Math::Vec2{0.0f, raw.ScrollDelta()}, now);
    }
}

void InputSceneSystem::Update(Luma::Scene& scene, f64) {
    (void)scene;
    if (m_players.empty()) return;
    FeedDevices();
    const InputTime now = ProcessInputTime();
    for (Player& player : m_players)
        if (player.instance) player.instance->Update(now);
}

void InputSceneSystem::OnPlayEnd(Luma::Scene&) {
    ActiveInput().Clear();
    m_players.clear();
    DesiredCursor() = {};  // release any capture when play stops
}

RegistrationToken RegisterInputSceneSystem(SceneSystemRegistry& registry,
                                           InputSceneSystemServices services, i32 order) {
    return registry.Register(std::make_unique<InputSceneSystem>(std::move(services)), order);
}

}  // namespace Luma::Input
