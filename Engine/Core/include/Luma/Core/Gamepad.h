#pragma once

#include "Luma/Core/Types.h"

// A plain, backend-agnostic snapshot of one standard gamepad's state for a
// single frame. It lives in Core so the platform layer (which polls the OS /
// GLFW) and the input runtime (which feeds the gameplay device) can exchange
// gamepad state without depending on each other — exactly the seam the keyboard
// and mouse already cross through Luma::Event.
//
// The layout is the industry-standard "gamepad" (Xbox-style) remap that GLFW,
// SDL and the OS APIs all converge on; a concrete backend maps its raw device
// onto these named controls. Analog values are normalized: sticks are in -1..1
// with +Y meaning up (screen/forward), and triggers are in 0..1.

namespace Luma {

struct GamepadSnapshot {
    // The maximum number of gamepads the runtime tracks at once (players 0..3).
    static constexpr int kMaxGamepads = 4;

    bool connected = false;

    // Face buttons.
    bool south = false;  // A / Cross
    bool east = false;   // B / Circle
    bool west = false;   // X / Square
    bool north = false;  // Y / Triangle
    // Shoulders.
    bool leftShoulder = false;
    bool rightShoulder = false;
    // System.
    bool select = false;  // Back / Share
    bool start = false;   // Menu / Options
    // Stick clicks.
    bool leftStickPress = false;
    bool rightStickPress = false;
    // D-pad.
    bool dpadUp = false;
    bool dpadRight = false;
    bool dpadDown = false;
    bool dpadLeft = false;

    // Analog sticks, -1..1, +Y = up.
    f32 leftStickX = 0.0f;
    f32 leftStickY = 0.0f;
    f32 rightStickX = 0.0f;
    f32 rightStickY = 0.0f;
    // Analog triggers, 0..1.
    f32 leftTrigger = 0.0f;
    f32 rightTrigger = 0.0f;
};

}  // namespace Luma
