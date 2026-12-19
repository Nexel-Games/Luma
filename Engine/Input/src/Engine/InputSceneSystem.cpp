#include "Luma/Input/Engine/InputSceneSystem.h"

#include "Luma/Input/Core/InputClock.h"
#include "Luma/Input/Devices/GamepadDevice.h"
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
    m_keyboardId = m_devices.Register(std::move(keyboard));
    m_mouseId = m_devices.Register(std::move(mouse));

    // One GamepadDevice per supported player slot, created up front so binding
    // resolution is stable; each starts disconnected and FeedDevices flips it
    // connected via the DeviceManager (which re-resolves affected instances)
    // when the host reports a controller in that slot.
    for (usize i = 0; i < m_gamepads.size(); ++i) {
        auto pad = std::make_unique<GamepadDevice>("Gamepad " + std::to_string(i + 1));
        m_gamepads[i].device = pad.get();
        m_gamepads[i].id = m_devices.Register(std::move(pad));
        m_gamepads[i].connected = true;  // Register() marks it connected...
        m_devices.SetConnected(m_gamepads[i].id, false, 0.0);  // ...start detached
        m_gamepads[i].connected = false;
    }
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
    AssignPlayerDevices();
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

    const InputState& raw = Runtime();
    for (usize i = 0; i < m_gamepads.size(); ++i) {
        Pad& pad = m_gamepads[i];
        if (pad.device == nullptr) continue;
        const i32 slot = static_cast<i32>(i);
        const bool connected = raw.GamepadConnected(slot);
        // Hot-plug: toggle the DeviceManager connection (which resets stuck
        // controls on unplug and re-resolves bindings on plug/unplug).
        if (connected != pad.connected) {
            m_devices.SetConnected(pad.id, connected, now);
            pad.connected = connected;
        }
        if (!connected) continue;
        for (u8 b = 0; b < static_cast<u8>(GamepadButton::Count); ++b) {
            const auto button = static_cast<GamepadButton>(b);
            pad.device->SetButton(button, raw.GamepadButtonDown(slot, button), now);
        }
        pad.device->SetStick(GamepadAxis::LeftStick, raw.GamepadStick(slot, GamepadAxis::LeftStick),
                             now);
        pad.device->SetStick(GamepadAxis::RightStick,
                             raw.GamepadStick(slot, GamepadAxis::RightStick), now);
        pad.device->SetTrigger(GamepadAxis::LeftTrigger,
                               raw.GamepadTrigger(slot, GamepadAxis::LeftTrigger), now);
        pad.device->SetTrigger(GamepadAxis::RightTrigger,
                               raw.GamepadTrigger(slot, GamepadAxis::RightTrigger), now);
    }
}

void InputSceneSystem::AssignPlayerDevices() {
    // One player: read every device (keyboard, mouse, any controller) — zero
    // config, so a single-player game just works with a pad or the keyboard.
    if (m_players.size() <= 1) {
        for (Player& p : m_players)
            if (p.instance) p.instance->ClearAssignedDevices();
        return;
    }
    // Local multiplayer: pair player N to gamepad N; player 0 also owns the
    // keyboard and mouse.
    for (Player& p : m_players) {
        if (!p.instance) continue;
        p.instance->ClearAssignedDevices();
        if (p.playerIndex == 0) {
            if (m_keyboardId != DeviceId::Invalid) p.instance->AssignDevice(m_keyboardId);
            if (m_mouseId != DeviceId::Invalid) p.instance->AssignDevice(m_mouseId);
        }
        if (p.playerIndex >= 0 && p.playerIndex < static_cast<i32>(m_gamepads.size())) {
            const Pad& pad = m_gamepads[static_cast<usize>(p.playerIndex)];
            if (pad.id != DeviceId::Invalid) p.instance->AssignDevice(pad.id);
        }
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
