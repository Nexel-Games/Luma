# Luma::LumeX - Native Particle Simulation and Visual Effects Framework

add_library(LumaLumeX ${LUMA_LIBRARY_TYPE}
    src/Assets/LumeXAssets.cpp
    src/Assets/LumeXParameterBindings.cpp
    src/Assets/LumeXAssetLoader.cpp
    src/Runtime/LumeXService.cpp
    src/Components/LumeXComponents.cpp
    src/Components/LumeXReflection.cpp
    src/Actors/LumeXActors.cpp
    src/System/LumeXSceneSystem.cpp
    src/Settings/LumeXProjectSettings.cpp
    src/Compiler/LumeXGraphCompiler.cpp
    src/API/LumeXApi.cpp
)

add_library(Luma::LumeX ALIAS LumaLumeX)

target_include_directories(LumaLumeX
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

target_include_directories(LumaLumeX SYSTEM
    PUBLIC ${PROJECT_SOURCE_DIR}/ThirdParty/entt/single_include)

target_link_libraries(LumaLumeX
    PUBLIC
        Luma::Core
        Luma::Math
        Luma::Serialization
        Luma::Scene
        Luma::Asset
        Luma::RHI
        Luma::ParticleCore
        Luma::CRXSHEngine
        Luma::EngineAPI)

set_target_properties(LumaLumeX PROPERTIES FOLDER "Engine")
