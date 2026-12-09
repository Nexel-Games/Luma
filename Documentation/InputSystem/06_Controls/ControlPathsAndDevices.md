---
title: Input Control Paths and Devices
description: Path syntax, built-in keyboard/mouse controls and device integration limits.
slug: /input/controls
category: Input
sidebar_position: 6
audience:
  - Developers
  - Gameplay Programmers
status: source-confirmed
engine_version: "current working tree"
last_verified: 2026-12-09
---

# Input Control Paths and Devices

## Path syntax

A direct binding uses a device layout and a named control:

```text
<Keyboard>/space
<Mouse>/delta
<Gamepad>/leftStick
```

The wildcard layout `<*>` can match any device with the named control. A
structurally valid path can still fail to resolve when no connected device
matches its layout and control. Invalid path strings are preserved in asset
data and reported as load warnings.

## Integrated device coverage

| Device | Layout available | Sampled by scene system |
| --- | --- | --- |
| Keyboard | Yes | Yes |
| Mouse | Yes | Yes |
| Gamepad | Yes; buttons, triggers and sticks | **No gamepad polling/enumeration in this integration** |
| Virtual/custom devices | Generic APIs exist | Not automatically created by the scene system |

Both `InputSceneSystem` and the editor event bridge create keyboard and mouse
devices only. The editor picker builds gamepad choices from a temporary
`GamepadDevice`, so gamepad paths can be authored without a live device being
connected.

## Keyboard controls

Keyboard tokens come from `KeyboardLayoutTable()`. Examples include `space`,
`leftShift`, `w`, `escape` and `upArrow`. Use the names offered by the control
picker or the keyboard layout table; display labels are not necessarily the
serialized path token.

## Mouse controls

| Path | Meaning |
| --- | --- |
| `<Mouse>/leftButton`, `rightButton`, `middleButton` | Common button controls. |
| `<Mouse>/forwardButton`, `backButton` | Mouse buttons 4 and 5. |
| `<Mouse>/position` | Absolute pointer position; persists between frames. |
| `<Mouse>/delta` | Pointer movement accumulated for the current frame. |
| `<Mouse>/scroll` | Scroll accumulated for the current frame. |

Mouse delta and scroll are cleared at frame start, then accumulate input for
the frame. The platform bridge derives delta from pointer positions, ignores
key auto-repeat and resets held state on focus loss.

## Gamepad: authoring versus runtime

`GamepadDevice` defines control names such as `buttonSouth`, `leftStick`,
`rightStick`, triggers and stick presses. Templates and the editor picker use
these paths. However, the inspected integrated runtime has no OS gamepad
enumerator/poller, and its scene system registers only keyboard and mouse.
Thus, gamepad paths may be valid asset data yet resolve to no live control.

Generic `DeviceManager` and player APIs can manage devices registered by code;
that is not a built-in hardware backend. Do not advertise physical gamepad
support based only on the layout, scheme or template data.

## Binding compatibility

The editor filters controls by action value type. Runtime resolution is
separate: an unresolved direct binding reads a default value, while an
unresolved composite part contributes a default part value.

The binding's `enabled` checkbox is serialized and editable, but the inspected
`InputInstance` evaluator does not check it. See
[Troubleshooting](../14_Troubleshooting/InputTroubleshooting.md).
