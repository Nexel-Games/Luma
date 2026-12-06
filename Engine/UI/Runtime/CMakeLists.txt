add_library(LumaUIRuntime ${LUMA_LIBRARY_TYPE}
    src/CanvasAsset.cpp
    src/CanvasInstance.cpp
    src/CanvasService.cpp
    src/CanvasSerializer.cpp
    src/CanvasRenderer.cpp
    src/CanvasScreenSpace.cpp
    src/LayoutEngine.cpp
    src/Typography.cpp
    src/RuntimeFontProvider.cpp
    src/UIElementTypeRegistry.cpp
    src/UIRegistry.cpp)

add_library(Luma::UIRuntime ALIAS LumaUIRuntime)

target_include_directories(LumaUIRuntime
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE ${PROJECT_SOURCE_DIR}/ThirdParty/stb)

target_link_libraries(LumaUIRuntime
    PUBLIC Luma::Core Luma::Math Luma::Serialization Luma::RHI)

set_target_properties(LumaUIRuntime PROPERTIES FOLDER "Engine/UI")
