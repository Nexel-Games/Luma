add_library(LumaCanvasEditor ${LUMA_LIBRARY_TYPE}
    src/CanvasDocument.cpp
    src/CanvasEditor.cpp)

add_library(Luma::CanvasEditor ALIAS LumaCanvasEditor)

target_include_directories(LumaCanvasEditor PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(LumaCanvasEditor PUBLIC Luma::Core Luma::Slate Luma::UIRuntime)
set_target_properties(LumaCanvasEditor PROPERTIES FOLDER "Editor")
