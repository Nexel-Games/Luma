#pragma once

#include <array>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string_view>
#include <vector>

#include "Luma/Input/Asset/InputActionAsset.h"
#include "Luma/Input/Devices/DeviceManager.h"
#include "Luma/Input/Runtime/InputInstance.h"
#include "Luma/Input/Runtime/InputState.h"
#include "Luma/Scene/ComponentRegistry.h"
#include "Luma/Scene/SceneSystems.h"

// Play-mode input system (spec "Milestone F"): the bridge that makes the native
// Input Action Asset pipeline drive gameplay. For each entity with an
// `InputComponent`, it loads the referenced `.linput`, builds an `InputInstance`
// over a keyboard+mouse `DeviceManager`, enables the default map, and every frame
// feeds the raw device state from `Input::Runtime()` and evaluates the actions.
// Evaluated values are published to `Input::ActiveInput()` so polling gameplay
// (the XGraph input nodes) reads real, asset-defined, rebindable actions — no
// hardcoded key bindings.

namespace Luma::Input {

class KeyboardDevice;
class MouseDevice;
class GamepadDevice;

struct InputSceneSystemServices {
    // Resolves a `.linput` virtual path (InputComponent.inputAsset) to a file.
    std::function<std::optional<std::filesystem::path>(std::string_view)> resolveInputAsset;
};

class InputSceneSystem final : public Luma::ISceneSystem {
public:
    explicit InputSceneSystem(InputSceneSystemServices services);

    std::string_view Id() const override { return "Engine.Input"; }
    void OnPlayBegin(Luma::Scene& scene) override;
    void Update(Luma::Scene& scene, f64 deltaSeconds) override;
    void OnPlayEnd(Luma::Scene& scene) override;

private:
    void EnsureDevices();
    void FeedDevices();

    // Assigns each player instance the devices it should read: only meaningful
    // for local multiplayer (2+ players), where player N reads gamepad N (and
    // player 0 also the keyboard + mouse). A single player stays unassigned so
    // it reads every connected device (keyboard, mouse and any controller).
    void AssignPlayerDevices();

    InputSceneSystemServices m_services;
    DeviceManager m_devices;
    KeyboardDevice* m_keyboard = nullptr;
    MouseDevice* m_mouse = nullptr;
    DeviceId m_keyboardId = DeviceId::Invalid;
    DeviceId m_mouseId = DeviceId::Invalid;

    struct Pad {
        GamepadDevice* device = nullptr;
        DeviceId id = DeviceId::Invalid;
        bool connected = false;
    };
    std::array<Pad, static_cast<usize>(InputState::kMaxGamepads)> m_gamepads{};

    struct Player {
        std::shared_ptr<InputActionAsset> asset;
        std::unique_ptr<InputInstance> instance;
        i32 playerIndex = 0;
    };
    std::vector<Player> m_players;
};

// Registers an InputSceneSystem (id "Engine.Input") into `registry`. `order`
// defaults low (1) so input is evaluated before the character controller (10),
// the Animation Blueprint (15) and the XGraph Tick that reads the actions.
[[nodiscard]] Luma::RegistrationToken RegisterInputSceneSystem(
    Luma::SceneSystemRegistry& registry, InputSceneSystemServices services, i32 order = 1);

}  // namespace Luma::Input
