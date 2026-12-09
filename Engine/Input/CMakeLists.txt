# Luma::Input - Gameplay Input System runtime (Task 011).
#
# Milestone A: device abstraction, control paths, control value types, a bounded
# timestamped event queue, device lifecycle management, and a bridge from the
# existing Luma platform/event layer. Depends only on Core + Math so runtime
# input stays free of editor, asset and renderer dependencies (spec §4, §47).

add_library(LumaInput ${LUMA_LIBRARY_TYPE}
    src/Core/InputTypes.cpp
    src/Core/InputValue.cpp
    src/Core/InputClock.cpp
    src/Core/Guid.cpp
    src/Controls/ControlPath.cpp
    src/Devices/InputDevice.cpp
    src/Devices/KeyCodes.cpp
    src/Devices/KeyboardLayout.cpp
    src/Devices/KeyboardDevice.cpp
    src/Devices/MouseDevice.cpp
    src/Devices/GamepadDevice.cpp
    src/Devices/VirtualDevice.cpp
    src/Devices/DeviceManager.cpp
    src/Events/InputEventQueue.cpp
    src/Platform/PlatformInputBridge.cpp
    # Milestone B — asset architecture (data model + serialization + templates).
    src/Asset/DataModel.cpp
    src/Asset/InputAssetTemplates.cpp
    src/Serialization/InputAssetSerializer.cpp
    # Milestone C — evaluation (processors, composites, interactions, conflicts).
    src/Processors/InputProcessor.cpp
    src/Composites/CompositeEvaluator.cpp
    src/Interactions/BuiltinInteractions.cpp
    src/Conflicts/ConflictDetector.cpp
    # Milestone D — runtime (instance, context stack, rebinding, overrides).
    src/Runtime/InputInstance.cpp
    src/Runtime/InputContextStack.cpp
    src/Runtime/PlayerManager.cpp
    src/Rebinding/RebindingOperation.cpp
    src/Rebinding/BindingOverrides.cpp
    # Polled play-mode state + default key bindings read by built-in gameplay
    # (Scene's ControllerSystem, the editor's Play input feed).
    src/Runtime/InputState.cpp
    src/Runtime/CursorControl.cpp
    src/Runtime/KeyActionMap.cpp
    # Milestone F — play-mode action lookup for gameplay (XGraph).
    src/Runtime/RuntimeInput.cpp)

add_library(Luma::Input ALIAS LumaInput)

target_include_directories(LumaInput
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)

target_link_libraries(LumaInput
    PUBLIC Luma::Core Luma::Math Luma::Serialization)

set_target_properties(LumaInput PROPERTIES FOLDER "Engine")

# Luma::InputEngine — integration layer that bridges the runtime input
# framework to heavier engine systems (Asset Registry now; Scene component and
# Unified API in later milestones). Kept separate so Luma::Input itself never
# depends on Asset/Scene/API (spec §4 modular boundaries).
add_library(LumaInputEngine ${LUMA_LIBRARY_TYPE}
    src/Engine/InputAssetType.cpp
    src/Engine/InputComponent.cpp
    src/Engine/InputSceneSystem.cpp)

add_library(Luma::InputEngine ALIAS LumaInputEngine)

target_include_directories(LumaInputEngine
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)

target_link_libraries(LumaInputEngine
    PUBLIC Luma::Input Luma::Asset Luma::Scene)

set_target_properties(LumaInputEngine PROPERTIES FOLDER "Engine")
