# Luma::Scene - the ECS world (entities + components), backed by EnTT.

add_library(LumaScene ${LUMA_LIBRARY_TYPE}
    src/AnimationSystem.cpp
    src/AnimationBlueprintDocument.cpp
    src/AnimationBlueprintCompiler.cpp
    src/AnimationGraphCompiler.cpp
    src/AnimationBlueprintCompiler.cpp
    src/AnimationInstance.cpp
    src/AnimationPoseBlending.cpp
    src/AnimationNodeRegistry.cpp
    src/AnimationPlaybackNodeRegistration.cpp
    src/AnimationBlendingNodeRegistration.cpp
    src/AnimationStateMachineNodeRegistration.cpp
    src/AnimationParameterNodeRegistration.cpp
    src/AnimationOutputNodeRegistration.cpp
    src/AnimationBlueprintSystem.cpp
    src/Scene.cpp
    src/NavigationSceneSystem.cpp
    src/SceneSystems.cpp
    src/BuiltinSystems.cpp
    src/Hierarchy.cpp
    src/Prefab.cpp
    src/ActorClipboard.cpp
    src/ComponentReflection.cpp
    src/ComponentRegistry.cpp
    src/EntityTemplates.cpp
    src/SceneSerializer.cpp
    src/AssetReferences.cpp
    src/MaterialMigration.cpp)

add_library(Luma::Scene ALIAS LumaScene)

target_include_directories(LumaScene
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
# EnTT as a SYSTEM include so its headers don't trip our /W4 /WX.
target_include_directories(LumaScene SYSTEM
    PUBLIC ${PROJECT_SOURCE_DIR}/ThirdParty/entt/single_include)

target_link_libraries(LumaScene PUBLIC Luma::Core Luma::Math Luma::RHI Luma::Serialization Luma::Asset Luma::Material Luma::Navigation Luma::Terrain Luma::Input Luma::ProMesh)
# Rig is used privately by the Animation Blueprint runtime for the shared
# retarget-through-rig path (Luma/Rig/RigRetarget.h).
target_link_libraries(LumaScene PRIVATE Luma::Rig)

set_target_properties(LumaScene PROPERTIES FOLDER "Engine")
