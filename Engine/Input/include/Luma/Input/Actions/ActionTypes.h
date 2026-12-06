#pragma once

#include <string_view>

#include "Luma/Core/Types.h"

// Action type taxonomy (spec §13). These are not interchangeable labels; each
// drives distinct runtime arbitration in the evaluation stage (Milestone C):
//  - Button:      discrete operation; the action performs via its interaction
//                 (default: press). Arbitrates to a single active control.
//  - Value:       continuous value; each update the highest-magnitude active
//                 control drives the value; cancels when no control is actuated.
//  - PassThrough: no active-control arbitration — every control change is
//                 forwarded (pointer deltas, device monitoring).

namespace Luma::Input {

enum class ActionType : u8 {
    Button = 0,
    Value,
    PassThrough,
    Count
};

const char* ToString(ActionType type) noexcept;
ActionType ActionTypeFromString(std::string_view s) noexcept;

}  // namespace Luma::Input
