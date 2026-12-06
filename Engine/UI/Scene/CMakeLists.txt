add_library(LumaUIScene ${LUMA_LIBRARY_TYPE}
    src/CanvasSceneSystem.cpp
    src/CanvasSceneRegistration.cpp)

add_library(Luma::UIScene ALIAS LumaUIScene)

target_include_directories(LumaUIScene
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

target_link_libraries(LumaUIScene
    PUBLIC Luma::Core Luma::Math Luma::RHI Luma::Scene Luma::UIRuntime)

set_target_properties(LumaUIScene PROPERTIES FOLDER "Engine/UI")
