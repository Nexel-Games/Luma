---
title: Input System Source Index
description: Source file map for the documented Input System implementation.
slug: /input/appendices/source-index
category: Input
sidebar_position: 17
audience:
  - Developers
  - Documentation Engineers
status: source-confirmed
engine_version: "current working tree"
last_verified: 2026-12-09
---

# Input System Source Index

| Area | Source |
| --- | --- |
| Asset data model and templates | [DataModel.cpp](../../../Engine/Input/src/Asset/DataModel.cpp), [InputAssetTemplates.cpp](../../../Engine/Input/src/Asset/InputAssetTemplates.cpp) |
| `.linput` serialization | [InputAssetSerializer.cpp](../../../Engine/Input/src/Serialization/InputAssetSerializer.cpp) |
| Control paths and devices | [ControlPath.cpp](../../../Engine/Input/src/Controls/ControlPath.cpp), [KeyboardDevice.cpp](../../../Engine/Input/src/Devices/KeyboardDevice.cpp), [MouseDevice.cpp](../../../Engine/Input/src/Devices/MouseDevice.cpp), [GamepadDevice.cpp](../../../Engine/Input/src/Devices/GamepadDevice.cpp) |
| Platform bridge | [PlatformInputBridge.cpp](../../../Engine/Input/src/Platform/PlatformInputBridge.cpp) |
| Evaluation | [InputInstance.cpp](../../../Engine/Input/src/Runtime/InputInstance.cpp), [CompositeEvaluator.cpp](../../../Engine/Input/src/Composites/CompositeEvaluator.cpp), [InputProcessor.cpp](../../../Engine/Input/src/Processors/InputProcessor.cpp), [BuiltinInteractions.cpp](../../../Engine/Input/src/Interactions/BuiltinInteractions.cpp) |
| Contexts, players and rebinding | [InputContextStack.cpp](../../../Engine/Input/src/Runtime/InputContextStack.cpp), [PlayerManager.cpp](../../../Engine/Input/src/Runtime/PlayerManager.cpp), [RebindingOperation.cpp](../../../Engine/Input/src/Rebinding/RebindingOperation.cpp), [BindingOverrides.cpp](../../../Engine/Input/src/Rebinding/BindingOverrides.cpp) |
| Scene component and play system | [InputComponent.h](../../../Engine/Input/include/Luma/Input/Engine/InputComponent.h), [InputSceneSystem.cpp](../../../Engine/Input/src/Engine/InputSceneSystem.cpp) |
| Editor | [InputMappingEditor.cpp](../../../Editor/InputEditor/src/InputMappingEditor.cpp) |
| XGraph action consumers | [ThirdPersonNodes.cpp](../../../Engine/XGraph/src/Nodes/ThirdPersonNodes.cpp) |
| Focused test sources | [Tests/Input](../../../Tests/Input/) |
| Input test target definitions | [Tests/CMakeLists.txt](../../../Tests/CMakeLists.txt) |

The source establishes implementation, not end-to-end availability. See the
[coverage appendix](InputDocumentationCoverage.md) for what was tested and
what remains unverified.
