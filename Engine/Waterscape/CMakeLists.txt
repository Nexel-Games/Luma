# Luma::Waterscape - Native Water System and Buoyancy Framework
# Adapts CRXSH's GerstnerWaveField, ShallowWaterSimulator, and BuoyancySolver
# into Luma Scene actors, components, assets, and XGraph bindings.

add_library(LumaWaterscape ${LUMA_LIBRARY_TYPE}
    src/Assets/WaterAssets.cpp
    src/Components/WaterReflection.cpp
    src/Components/WaterRegistration.cpp
    src/Actors/WaterActors.cpp
    src/System/WaterscapeSystem.cpp
    src/Render/WaterRenderBridge.cpp
    src/API/WaterscapeApi.cpp
)

add_library(Luma::Waterscape ALIAS LumaWaterscape)

target_include_directories(LumaWaterscape
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

target_include_directories(LumaWaterscape SYSTEM
    PUBLIC ${PROJECT_SOURCE_DIR}/ThirdParty/entt/single_include)

target_link_libraries(LumaWaterscape
    PUBLIC
        Luma::Core
        Luma::Math
        Luma::Serialization
        Luma::Scene
        Luma::Asset
        Luma::CRXSH
        Luma::CRXSHEngine
        Luma::EngineAPI)

set_target_properties(LumaWaterscape PROPERTIES FOLDER "Engine")
