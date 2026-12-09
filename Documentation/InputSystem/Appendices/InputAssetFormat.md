---
title: Input Asset Format
description: Current .linput JSON fields, identity repair and load/save behavior.
slug: /input/appendices/asset-format
category: Input
sidebar_position: 16
audience:
  - Developers
  - Tools Programmers
status: source-confirmed
engine_version: "current working tree"
last_verified: 2026-12-09
---

# Input Asset Format

The current serializer writes JSON format version `1`.

```json
{
  "formatVersion": 1,
  "assetType": "InputActionAsset",
  "name": "Example",
  "defaultActionMap": "GUID",
  "actionMaps": [],
  "controlSchemes": []
}
```

## Structure

- `actionMaps` contains map IDs, names and action arrays.
- Each action stores its ID, name, action/value types, `enabledByDefault`,
  `initialStateCheck`, interactions, processors and bindings.
- Each binding stores its ID, kind, path, groups, enabled flag, features and,
  for composite entries, the composite type/parameters or parent/part data.
- `controlSchemes` stores scheme IDs, names, binding-group names and required
  or optional device entries.
- Feature parameters serialize as values in the feature's `params` object.

## Load and save behavior

The loader:

- Generates missing/invalid stable IDs and repairs duplicate IDs with
  warnings.
- Normalizes an invalid default map.
- Retains malformed control paths but reports warnings.
- Treats a missing `formatVersion` as current with a warning.
- Loads a newer version best-effort with a warning.
- Fails malformed JSON or a non-object root.

`SaveToFile` truncates and writes directly to the destination. The serializer
does not provide atomic replacement or backup/recovery policy. Asset-file
loading does not automatically persist per-player binding overrides.

## Related topics

- [Asset Authoring](../04_ActionAssets/InputAssetAuthoring.md)
- [Rebinding](../11_Rebinding/BindingRebinding.md)
- [Source Index](InputSourceIndex.md)
