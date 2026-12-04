# Luma::Lumenite - Native Dynamic Global Illumination Framework

add_library(LumaLumenite ${LUMA_LIBRARY_TYPE}
    src/Core/LumeniteTypes.cpp
    src/Components/LumeniteReflection.cpp
    src/Components/LumeniteRegistration.cpp
    src/Actors/LumeniteActors.cpp
    src/System/LumeniteSystem.cpp
    src/API/LumeniteApi.cpp
)

add_library(Luma::Lumenite ALIAS LumaLumenite)

target_include_directories(LumaLumenite
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

target_include_directories(LumaLumenite SYSTEM
    PUBLIC ${PROJECT_SOURCE_DIR}/ThirdParty/entt/single_include)

target_link_libraries(LumaLumenite
    PUBLIC
        Luma::Core
        Luma::Math
        Luma::Serialization
        Luma::Scene
        Luma::RHI
        Luma::EngineAPI)

set_target_properties(LumaLumenite PROPERTIES FOLDER "Engine")
