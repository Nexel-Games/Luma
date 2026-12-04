# Luma::EngineAPI - the Unified Engine API, the common gameplay-facing surface
# shared by C++, Lua and XGraph. It wraps existing engine services (scene, ECS,
# transform, assets, animation, camera, lighting, material, time, math, logging,
# events) behind one registered, reflected, invocable API. It must not depend on
# any editor-only module so the standalone game runtime can consume it.

add_library(LumaEngineAPI ${LUMA_LIBRARY_TYPE}
    src/Types.cpp
    src/Context.cpp
    src/Registration.cpp
    src/Events.cpp
    src/Scene.cpp
    src/Entity.cpp
    src/Transform.cpp
    src/Component.cpp
    src/Asset.cpp
    src/Animation.cpp
    src/Camera.cpp
    src/Lighting.cpp
    src/MeshMaterial.cpp
    src/Time.cpp
    src/MathApi.cpp
    src/Logging.cpp
    src/BuiltinRegistration.cpp)

add_library(Luma::EngineAPI ALIAS LumaEngineAPI)

target_include_directories(LumaEngineAPI
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
# EnTT as a SYSTEM include (entity handle conversion) so its headers don't trip /W4 /WX.
target_include_directories(LumaEngineAPI SYSTEM
    PUBLIC ${PROJECT_SOURCE_DIR}/ThirdParty/entt/single_include)

target_link_libraries(LumaEngineAPI
    PUBLIC Luma::Core Luma::Math Luma::Scene Luma::Asset
    PRIVATE Luma::Material Luma::Serialization Luma::Jobs)

set_target_properties(LumaEngineAPI PROPERTIES FOLDER "Engine")
