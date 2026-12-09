---
title: Input Documentation Coverage
description: Auditable topic coverage, focused test results and outstanding Input evidence.
slug: /input/appendices/coverage
category: Input
sidebar_position: 18
audience:
  - Documentation Engineers
  - Engine Programmers
status: in-progress
engine_version: "current working tree"
last_verified: 2026-12-09
---

# Input Documentation Coverage

## Current increment

This collection follows the numbered topic-folder pattern used by the
Material System documentation. The folder structure makes topic ownership,
navigation, screenshots, source references and future additions explicit.
All planned screenshots remain pending.

| Requirement | Status | Evidence / next action |
| --- | --- | --- |
| Overview and maturity | Source confirmed | `01_Introduction/InputSystemOverview.md`; add a reviewed lifecycle visual. |
| Architecture and data flow | Source confirmed | `02_Architecture/InputSystemArchitecture.md`; no integrated scene-system test found. |
| Input Mapping Editor | Source confirmed | `03_InputMappingEditor/InputMappingEditorGuide.md`; real editor walkthrough and captures pending. |
| Asset creation and component configuration | Source confirmed | `04_ActionAssets/InputAssetAuthoring.md`; clean-project workflow not verified. |
| Runtime lifecycle and action lookup | Source confirmed | `05_Runtime/RuntimeInput.md`; packaged parity and failure diagnostics remain open. |
| Control paths/device coverage | Source confirmed | `06_Controls/ControlPathsAndDevices.md`; keyboard/mouse integration inspected; gamepad polling absent. |
| Evaluation and phases | Source confirmed | `07_Evaluation/ActionEvaluation.md`; unit tests cover representative runtime cases. |
| Composite reference | Source confirmed | `08_Composites/CompositeReference.md`; modifier part-name mismatch documented. |
| Processor reference | Source confirmed | `09_Processors/ProcessorReference.md`; unit tests cover built-ins. |
| Interaction reference | Source confirmed | `10_Interactions/InteractionReference.md`; unit tests cover built-ins. |
| Rebinding and overrides | Source confirmed | `11_Rebinding/BindingRebinding.md`; no automatic player-profile persistence. |
| Context and player APIs | Source confirmed | `12_ContextsAndPlayers/InputContextsAndPlayers.md`; APIs not applied by scene integration. |
| XGraph integration | Partial | `13_XGraphIntegration/XGraphInput.md`; query nodes work from active player; several catalogued nodes are stubs. |
| Troubleshooting | Started | `14_Troubleshooting/InputTroubleshooting.md`; expand when new failure evidence is verified. |
| Tutorial | Unverified | `15_Tutorials/InputQuickStart.md`; perform a clean project walkthrough and capture evidence. |
| Asset format/source index | Source confirmed | `Appendices/`; serializer fields and implementation links recorded. |
| Screenshot manifest/capture guide | Started | `Visuals/`; no screenshots captured yet. |
| Scene-to-packaged-runtime test | Not verified | No gamepad, clean-project, standalone parity or second-machine package test performed in this documentation pass. |

## Test evidence from this pass

Command:

```powershell
ctest --test-dir build -C Development --output-on-failure -R "^LumaInput"
```

Result: **3/3 dedicated CTest targets passed** (`LumaInputTests`,
`LumaInputEngineTests`, `LumaInputEditorTests`), total 0.75 seconds.

These focused targets cover core Input, engine asset/component integration and
editor-model behavior. They do not prove the integrated
`InputSceneSystem`/XGraph path, physical gamepad, editor debugger, packaged
runtime or the Quick Start tutorial end to end.

## Publication boundary

Do not label the Input System complete until a clean-project user can create
or open an asset, bind supported devices, attach the component, play, verify
the action consumer and save/reopen the project using documented steps.
Record gamepad and packaged-runtime support only after direct test evidence.
