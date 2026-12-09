#pragma once

#include <string_view>
#include <vector>

#include "Luma/Core/Types.h"
#include "Luma/Input/Core/InputValue.h"

// Process-wide lookup of the active play session's per-player input, so polling
// gameplay (e.g. XGraph nodes) can read evaluated action values *by action name*
// without knowing which Action Map the action lives in. The input scene system
// (`Luma::Input::InputSceneSystem`) publishes the live `InputInstance`s here when
// play begins and clears them when play ends. This is the action-level mirror of
// `Input::Runtime()` (raw device state): one process-wide instance, host writes,
// gameplay reads. Main-thread only.

namespace Luma::Input {

class InputInstance;
struct InputActionAsset;

class RuntimeInput {
public:
    // Publishes a player's evaluated input. `instance` and `asset` are owned by
    // the input scene system and stay valid until Clear() / play end.
    void Register(i32 playerIndex, InputInstance* instance, const InputActionAsset* asset);
    void Clear();
    bool HasPlayer(i32 playerIndex) const;

    // Current value of `action` for `playerIndex`, searching the player's enabled
    // maps (first match wins). A missing player/action reads as a None value.
    InputValue ReadValue(i32 playerIndex, std::string_view action) const;
    // Whether `action` is actuated (button held / value past the press point).
    bool IsPressed(i32 playerIndex, std::string_view action) const;

private:
    struct Entry {
        i32 playerIndex = 0;
        InputInstance* instance = nullptr;
        const InputActionAsset* asset = nullptr;
    };
    const Entry* Find(i32 playerIndex) const;
    std::vector<Entry> m_players;
};

// The process-wide active-input lookup for play mode. The host's input scene
// system fills it; gameplay systems and scripting read it.
RuntimeInput& ActiveInput();

}  // namespace Luma::Input
