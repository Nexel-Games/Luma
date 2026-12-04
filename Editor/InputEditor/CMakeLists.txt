add_library(LumaInputEditor ${LUMA_LIBRARY_TYPE}
    src/InputMappingEditor.cpp)

add_library(Luma::InputEditor ALIAS LumaInputEditor)

target_include_directories(LumaInputEditor PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(LumaInputEditor
    PUBLIC Luma::Core Luma::Math Luma::Slate Luma::Input Luma::InputEngine)

set_target_properties(LumaInputEditor PROPERTIES FOLDER "Editor")
