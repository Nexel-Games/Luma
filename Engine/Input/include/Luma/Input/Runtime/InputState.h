#pragma once

#include <array>

#include "Luma/Core/Gamepad.h"
#include "Luma/Core/Types.h"
#include "Luma/Input/Devices/KeyCodes.h"
#include "Luma/Math/Math.h"

// Polled per-frame keyboard/mouse state for the running game: the lightweight
// "is W held / how far did the mouse move" layer the engine's built-in gameplay
// (ControllerSystem, the character controller feed) reads. The full action-asset
// pipeline (InputInstance, contexts, rebinding) is the authoring-level system;
// this is the raw state underneath it for code that just polls.
//
// The host (editor or standalone runtime) feeds raw platform events in, calls
// NewFrame() once per frame before gameplay ticks, and gameplay reads the state.
// Edit-vs-play routing is the host's job: it only feeds this while a play
// session is active and Reset()s it on start/stop so held keys don't leak across
// runs. Key/button values are the platform (GLFW) codes, which Key/MouseButton
// mirror one-to-one (Devices/KeyCodes.h).
//
// Main-thread only (no internal synchronization).

namespace Luma::Input {

class InputState {
public:
    static constexpr i32 kKeyCount = 512;    // > GLFW_KEY_LAST (348)
    static constexpr i32 kButtonCount = 8;   // GLFW_MOUSE_BUTTON_LAST + 1

    // --- Fed by the host from platform events (raw platform codes) ------------
    void OnKey(i32 key, bool down);
    void OnMouseButton(i32 button, bool down);
    void OnMouseMove(f32 x, f32 y);
    void OnScroll(f32 deltaY);

    // --- Gamepads (polled, not event-driven) ---------------------------------
    // The host polls connected gamepads once per frame (Window::PollGamepads)
    // and publishes each slot here; the input scene system reads them into the
    // gameplay GamepadDevices. `pad` is a player slot in [0, kMaxGamepads).
    static constexpr i32 kMaxGamepads = GamepadSnapshot::kMaxGamepads;
    void SetGamepad(i32 pad, const GamepadSnapshot& state);

    // Rolls the "pressed/released this frame" edges, computes the mouse delta for
    // the frame, and clears the per-frame scroll. Call once per frame, after the
    // frame's events have been fed and before gameplay reads the state.
    void NewFrame();

    // Clears all state (on play start/stop or focus loss). Mouse position is
    // forgotten so the next move produces no spurious delta.
    void Reset();

    // --- Read by gameplay ------------------------------------------------------
    bool KeyDown(Key key) const;
    bool KeyPressed(Key key) const;   // transitioned up -> down this frame
    bool KeyReleased(Key key) const;  // transitioned down -> up this frame

    bool MouseDown(MouseButton button) const;
    bool MousePressed(MouseButton button) const;
    bool MouseReleased(MouseButton button) const;

    Math::Vec2 MousePosition() const { return m_pos; }
    Math::Vec2 MouseDelta() const { return m_delta; }  // pixels moved this frame
    f32 ScrollDelta() const { return m_scroll; }        // wheel ticks this frame

    // Gamepad reads for the input scene system (out-of-range pad -> rest state).
    bool GamepadConnected(i32 pad) const;
    bool GamepadButtonDown(i32 pad, GamepadButton button) const;
    Math::Vec2 GamepadStick(i32 pad, GamepadAxis stick) const;     // -1..1, +Y up
    f32 GamepadTrigger(i32 pad, GamepadAxis trigger) const;        // 0..1
    const GamepadSnapshot& Gamepad(i32 pad) const;

private:
    static bool InKeyRange(i32 key) { return key >= 0 && key < kKeyCount; }
    static bool InButtonRange(i32 b) { return b >= 0 && b < kButtonCount; }

    std::array<bool, kKeyCount> m_keyDown{};
    std::array<bool, kKeyCount> m_keyPrev{};
    std::array<bool, kButtonCount> m_mouseDown{};
    std::array<bool, kButtonCount> m_mousePrev{};

    Math::Vec2 m_pos{};
    Math::Vec2 m_prevPos{};
    Math::Vec2 m_delta{};
    bool m_havePos = false;
    f32 m_scroll = 0.0f;

    std::array<GamepadSnapshot, static_cast<usize>(kMaxGamepads)> m_pads{};
};

// The process-wide input state for play mode. The host feeds it; built-in and
// plugin scene systems read it. One instance mirrors the engine's other
// process-wide registries (Components(), SceneSystems()).
InputState& Runtime();

// Publishes `count` polled gamepad snapshots (from Window::PollGamepads) into the
// process-wide Runtime() state. A one-call bridge so the editor and standalone
// hosts feed controllers identically without duplicating the per-pad loop.
void FeedGamepads(const GamepadSnapshot* pads, int count);

}  // namespace Luma::Input
