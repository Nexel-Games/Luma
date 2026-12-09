---
title: Input Binding Rebinding
description: Editor listen-for-input behavior and per-instance binding override APIs.
slug: /input/rebinding
category: Input
sidebar_position: 11
audience:
  - Developers
  - Gameplay Programmers
status: source-confirmed
engine_version: "current working tree"
last_verified: 2026-12-09
---

# Input Binding Rebinding

## Editor listen-for-input

For a selected direct binding or composite part, **Listen for Input** starts a
`RebindingOperation` with a ten-second timeout, analog threshold `0.5` and
`escape` excluded. It snapshots controls already held when listening begins,
so a held control is not immediately captured. Pointer motion is excluded by
default.

The editor checks a captured path against the selected action's value type.
Incompatible input restarts listening; compatible input replaces the path in
the `.linput` asset. Cancel and timeout end the listen operation with a status
message.

This changes authored asset data; it is not a player's runtime override
profile. The editor event bridge owns keyboard and mouse devices only, so
gamepad-filtered listening cannot capture physical gamepad input in the
current integration.

> **Screenshot pending — IS-ED-03:** capture keyboard/mouse picker and
> listening/cancel states. Do not imply gamepad listening is functional.

## Runtime overrides

`InputInstance` supports applying, removing, resetting and loading overrides
keyed by stable binding GUID. Direct bindings and composite-part bindings can
be re-resolved after an override. The `BindingOverrides` helper provides
version-1 JSON serialization.

No scene-system or editor workflow automatically loads/saves these profiles.
Applications must choose a storage location, load overrides into the correct
player instance and persist changes themselves.

## Related topics

- [Input Mapping Editor](../03_InputMappingEditor/InputMappingEditorGuide.md)
- [Contexts and Players](../12_ContextsAndPlayers/InputContextsAndPlayers.md)
- [Asset Format](../Appendices/InputAssetFormat.md)
