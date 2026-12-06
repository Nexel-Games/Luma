# Canvas Assets

Canvas Assets are versioned JSON documents with the `.lcanvas` extension. The runtime contract is
declared in `Luma/UI/CanvasAsset.h`; serialization is implemented by `CanvasSerializer`.

## Stored data

- `schemaVersion`: currently `1`; unsupported versions are rejected without changing the caller's
  existing document.
- `assetId`: persistent 128-bit Canvas identity.
- `name` and `referenceResolution`.
- `rootId` and ordered element definitions.
- Persistent element IDs, parent IDs, sibling indices, registered element type, name, enabled and
  visible state, and `RectTransform` data.
- Exposed bindings with persistent IDs, aliases, target element IDs, and expected element types.

Unknown top-level, element, and binding fields are retained during load/save. This prevents an
older editor from silently stripping data produced by a newer tool. A future schema version still
requires an explicit migrator before it can be edited.

## Validation

`CanvasAsset::Validate()` checks the supported schema, asset/root identity, positive reference
resolution, unique element and binding IDs, registered element types, valid parent references,
acyclic hierarchy, unique binding aliases, valid targets, and compatible binding types. Issues use
stable diagnostic IDs such as `UI-HIERARCHY-002` and `UI-BINDING-002`.

## Persistence safety

`CanvasSerializer::LoadFromString` and `LoadFromFile` build and validate a candidate before
replacing the destination object. Failed loads therefore preserve unsaved authoring state.
`SaveToFile` validates first, writes a sibling `.tmp`, flushes it, then atomically replaces the
target. A failed write leaves the prior asset intact and removes the temporary file when possible.
