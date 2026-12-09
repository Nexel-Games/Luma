---
title: Input System Overview
description: Orientation to Luma input assets, devices, runtime paths and current limits.
slug: /input/overview
category: Input
sidebar_position: 1
audience:
  - Developers
  - Gameplay Programmers
status: partial
engine_version: "current working tree"
last_verified: 2026-12-09
---

# Input System Overview

## What the system represents

Gameplay can read logical actions such as `Move`, `Look` or `Jump` instead of
depending directly on a physical control. An Input Action Asset (`.linput`)
stores maps of actions and their bindings. An `InputInstance` evaluates that
data against device controls and owns mutable per-player state.

The repository also retains a separate raw-input path. The existence of the
action system does not mean every legacy consumer has migrated to it.

## Core concepts

| Concept | Responsibility |
| --- | --- |
| Input Action Asset | Reusable action maps, action definitions, bindings and control-scheme metadata. |
| Action Map | Named group of actions, enabled/disabled on an `InputInstance`. |
| Action | Named operation with a type, value type, optional processors/interactions and bindings. |
| Binding | Direct control path or composite that supplies a value to an action. |
| Input Device | Layout of named controls and current values. |
| Input Instance | Runtime state for an asset: enabled maps/actions, values, phases, events and overrides. |
| Input Component | Scene configuration pointing to an asset and player slot. |

## Current maturity

**Partial.** The `.linput` asset pipeline is connected to Play in Editor and
standalone. `InputSceneSystem` creates keyboard and mouse devices, samples
raw engine state, evaluates action instances and publishes them through
`Input::ActiveInput()`. Selected XGraph queries consume those actions.

The main end-user boundaries are:

- The integrated scene path does not poll physical gamepads.
- Control schemes and binding groups are not used to filter runtime bindings.
- Several Input component fields are serialized but not applied at play start.
- The Input Mapping Editor has no visible live-action debugger, despite
  debugger/evaluator helper code in its source.
- No complete clean-project or packaged-runtime input walkthrough was
  performed.

## Lifecycle at a glance

```text
.linput asset
    -> Input component on a scene entity
    -> InputSceneSystem loads an InputInstance at Play begin
    -> keyboard/mouse raw state is copied into device controls
    -> enabled action maps are evaluated
    -> ActiveInput exposes action values to selected XGraph queries
```

This is the `.linput` action path. Legacy consumers may instead read
`Input::Runtime()` and `KeyActionMap::Default()` directly.

## Where to go next

- Understand the two runtime paths in [Architecture](../02_Architecture/InputSystemArchitecture.md).
- Author an asset in the [Input Mapping Editor](../03_InputMappingEditor/InputMappingEditorGuide.md).
- Follow the [Quick Start](../15_Tutorials/InputQuickStart.md), which is
  source-grounded but has not been independently walked through in the UI.

> **Screenshot pending — IS-OVERVIEW-01:** a source-derived lifecycle diagram
> may be added after review. Do not depict unconnected gamepad or debugger
> paths as working.
