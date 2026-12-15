# Luma::CRXSH - the CRXSH Physics Framework kernel.
#
# Migrated from the standalone "Luma Physics SDK" (Brickstar Games) and
# re-homed under the Luma::CRXSH namespace / Luma/CRXSH include root.
# The kernel is engine-agnostic (STL only); engine integration (ECS
# components, scene system, assets, editor) lives in the integration layer
# that links this target, never the other way around.

add_library(LumaCRXSH ${LUMA_LIBRARY_TYPE}
    src/Core/PhysicsWorld.cpp
    src/Collision/Broadphase.cpp
    src/Collision/Narrowphase.cpp
    src/Collision/TriangleMesh.cpp
    src/Queries/Raycast.cpp
    src/Serialization/SceneSerializer.cpp
    src/Particles/WindField.cpp
    src/Particles/ClothSimulator.cpp
    src/Particles/RopeSimulator.cpp
    src/Particles/TearableClothSimulator.cpp
    src/Fluid/FluidSimulator.cpp
    src/Water/GerstnerWaveField.cpp
    src/Water/ShallowWaterSimulator.cpp
    src/Water/BuoyancySolver.cpp
    src/SoftBody/SoftBodySimulator.cpp
    src/Coupling/MultiphysicsCoupler.cpp
    src/Gameplay/CharacterController.cpp
    src/Gameplay/Ragdoll.cpp
    src/Gameplay/AnimatedCharacter.cpp
    src/Vehicles/RaycastVehicle.cpp
    src/Destruction/BreakableJoint.cpp
    src/Destruction/DestructibleCompound.cpp
    src/Granular/GranularSimulator.cpp
    src/Jobs/JobDispatcher.cpp)

add_library(Luma::CRXSH ALIAS LumaCRXSH)

target_include_directories(LumaCRXSH
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

# Standard/CRT/config defines and warning policy come from Luma::Flags. The
# migrated kernel compiles clean under the engine's /W4 /WX.
target_link_libraries(LumaCRXSH PUBLIC Luma::Flags)

set_target_properties(LumaCRXSH PROPERTIES FOLDER "Engine")

# ---------------------------------------------------------------------------
# LumaCRXSHEngine - the engine integration layer.
#
# Bridges the engine-agnostic kernel to the ECS/scene: physics components,
# their reflection, and the physics scene system that simulates in Play Mode.
# This is the ONLY CRXSH target that may depend on engine modules; the kernel
# stays agnostic.
# ---------------------------------------------------------------------------
add_library(LumaCRXSHEngine ${LUMA_LIBRARY_TYPE}
    integration/src/PhysicsReflection.cpp
    integration/src/PhysicsSceneSystem.cpp
    integration/src/PhysicsRegistration.cpp
    integration/src/NavigationBridge.cpp
    integration/src/PhysicsApi.cpp
    integration/src/DeformableRenderBridge.cpp
    integration/src/PhysicsDebugDraw.cpp
    integration/src/PhysicsFluidColliders.cpp)

add_library(Luma::CRXSHEngine ALIAS LumaCRXSHEngine)

target_include_directories(LumaCRXSHEngine
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/integration/include)

target_link_libraries(LumaCRXSHEngine
    PUBLIC Luma::CRXSH Luma::Scene Luma::Core Luma::Math Luma::Serialization Luma::EngineAPI Luma::RHI Luma::Flags
    PRIVATE Luma::Terrain)

set_target_properties(LumaCRXSHEngine PROPERTIES FOLDER "Engine")

if(LUMA_BUILD_TESTS AND EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/CMakeLists.txt)
    add_subdirectory(tests)
endif()
