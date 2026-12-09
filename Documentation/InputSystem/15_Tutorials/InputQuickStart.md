---
title: Input System Quick Start
description: Source-grounded steps for authoring a keyboard/mouse action and querying it from XGraph.
slug: /input/quick-start
category: Input
sidebar_position: 15
audience:
  - Developers
  - Gameplay Programmers
status: unverified
engine_version: "current working tree"
last_verified: 2026-12-09
---

# Input System Quick Start

## Status

These steps follow the inspected source flow but have not been independently
completed as a clean-project UI walkthrough. They are not a claim that the
full project workflow has been verified.

## Create and configure the asset

1. Use the editor's **New Input Action Asset** command. It creates a Basic
   Player `.linput` and opens it in the Input Mapping Editor.
2. Select the `Player` map and review the `Move`, `Look`, `Jump`, `Sprint`,
   `Crouch` and `Interact` actions.
3. Use or add keyboard/mouse bindings. The template's `Move` uses a 2D WASD
   composite; `Look` uses mouse delta; `Jump` uses Space.
4. Save the asset. Do not use the gamepad template entries as proof of
   physical gamepad support.

## Attach it to a scene

1. Add an Input component to the intended player entity.
2. Assign the `.linput` asset.
3. Leave `inputEnabled` and `autoEnableInput` enabled.
4. Set `defaultActionMap` to `Player`, or leave it empty to use the asset
   default map.
5. Use a unique `playerIndex` for each active player entity.

## Query it from XGraph

Use the supported action query nodes, such as **Get Action Value** for
`Move`/`Look` or **Is Action Down** for `Jump`, and query the component's
player index. At Play, verify the value changes when the corresponding
keyboard/mouse control is used.

`Valid` on **Get Action Value** indicates that an active player entry exists;
it does not confirm the action name or binding is valid. Confirm the observed
value, not only the flag.

> **Screenshot pending — IS-PLAY-01:** add only after this sequence has been
> performed in a real project and the action value has been observed in Play.

## Known gaps in this sequence

The Input component's `defaultControlScheme`, `globalMaps` and
`deviceAssignmentMode` are not applied by the inspected scene system. The
built-in `ControllerSystem` still reads raw input independently of this asset.
No gamepad or packaged-runtime check is part of this source-only quick start.
