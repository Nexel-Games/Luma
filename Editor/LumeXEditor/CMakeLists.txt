# Luma::LumeXEditor - the native particle & VFX editor for .lumex system
# assets. One LumeXEditor instance edits one asset; the host (LumaEditor)
# wraps it in an AssetWindowManager tab. The editor owns a real LumeXService
# preview instance, so playback, scrubbing, curves, modules and parameters
# all drive the same CPU runtime the game uses.

add_library(LumaLumeXEditor ${LUMA_LIBRARY_TYPE}
    src/LumeXEditorModel.cpp
    src/LumeXModuleGraph.cpp
    src/LumeXEditorPreview.cpp
    src/LumeXEditorPanels.cpp)

add_library(Luma::LumeXEditor ALIAS LumaLumeXEditor)

target_include_directories(LumaLumeXEditor
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)

target_link_libraries(LumaLumeXEditor
    PUBLIC Luma::Core Luma::Math Luma::Slate Luma::Serialization Luma::LumeX Luma::GraphEditor)

set_target_properties(LumaLumeXEditor PROPERTIES FOLDER "Editor")
