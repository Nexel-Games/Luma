# Luma Engine Documentation

This directory contains user-facing and engineering guides for features
implemented in Luma Engine. A guide describes the checked-in implementation;
it is not a promise that every adjacent or commonly expected feature exists.
Read the status and limitations sections before relying on a workflow.

## Feature guides

| Area | Guide | Current scope |
| --- | --- | --- |
| Input | [Input System](InputSystem/README.md) | `.linput` authoring and keyboard/mouse action dispatch in Play and standalone; gamepad polling and several scene settings are not integrated. |
| Animation | [Animation](Animation/README.md) | Skeletal animation workflow and LABG graph authoring. |
| Animation import | [Animation Import](Animation/AnimationImport.md) | Importing animation clips and assigning a target skeleton. |
| Native modelling | [ProMesh](ProMesh/README.md) | Documented editor vertical slice; the overall modelling workspace remains partial. |
| Code tools | [Code Editor](CodeEditor/README.md) | C++, Lua and Python editing; Python has the current execution backend. |
| Visual scripting | [XGraph](XGraph/README.md) | `.lxgraph` authoring and the supported runtime path, with node coverage caveats. |

## Existing technical references

- [LABG documentation](LABG/README.md) — animation blueprint architecture,
  authoring, assets/runtime and node catalog.
- [XGraph reference documents](../docs/XGRAPH/XGraph_Architecture.md) — module
  architecture, serialization, pins, types, engine bindings, tests and
  implementation status.
- [Material System](MaterialSystem/README.md) — graph material assets, editor,
  compilation and rendering.
- [UI Framework](Frameworks/UI/README.md) — Canvas assets, editor, layout,
  rendering and runtime.
- [Plugin documentation](../docs/plugins/overview.md) — plugin authoring,
  manifests, packaging and lifecycle.

## Creating or expanding documentation

Use the [Documentation Authoring Guide](DocumentationAuthoringGuide.md) and
its [reusable templates](_templates/) for a numbered, topic-folder collection
modeled on [Material System documentation](MaterialSystem/README.md).

## Documentation coverage and maturity

The guides below are scoped to behavior supported by the checked-out source.
Some have code and test evidence but have not had an independent clean-project
editor walkthrough. "Source confirmed" must not be read as "verified in a
packaged game."

| Feature | Maturity | Boundary |
| --- | --- | --- |
| Input System | Partial | `.linput` actions are connected to Play and standalone for keyboard/mouse and selected XGraph queries. Gamepad polling, scheme/group filtering, several Input component fields and the end-user play workflow remain incomplete or unverified. |
| Animation / LABG | Partial | Skeletal animation, graph compilation and runtime evaluation exist. See LABG's current-scope list for unsupported graph features. |
| Animation import | Partial | Clip and skeleton asset generation exists; the complete external-file/reimport/packaging matrix has not been verified. |
| ProMesh | Partial | Native editable-mesh operations and an editor vertical slice exist. Several modelling tools, standalone rendering and complete workspace interaction remain absent or unverified. |
| Code Editor | Partial | Source editing is available for three languages. C++ and Lua are not executable through the current Code Editor backend. |
| XGraph | Partial | The registry is broader than the runtime/tested subset. Use the implementation-status tables, not node presence in search, as the availability reference. |
| Cicada | Not implemented | Example only; no implementation or feature documentation was found in this repository, so it is not presented as an available feature. |

