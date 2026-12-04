#pragma once

#include "Luma/Input/Asset/InputActionAsset.h"

// Functional starter templates for new Input Action Assets (spec §43). These
// build ordinary, fully-editable asset data — they are NOT hardcoded into the
// runtime and impose no actions on projects that don't use them (spec §43, §63).
// Each call produces fresh stable Guids.

namespace Luma::Input {

enum class InputTemplate : u8 {
    Empty = 0,       // no predefined actions
    BasicPlayer,     // Move, Look, Jump, Sprint, Crouch, Interact
    Vehicle,         // Steering, Accelerate, Brake, Handbrake, Exit
    UI,              // Navigate, Submit, Cancel, Point, Click, Scroll
    Combined,        // Player + Vehicle + UI + Global
    Count
};

const char* ToString(InputTemplate tmpl) noexcept;

// Builds a template asset with the given display name.
InputActionAsset BuildTemplate(InputTemplate tmpl, std::string name);

}  // namespace Luma::Input
