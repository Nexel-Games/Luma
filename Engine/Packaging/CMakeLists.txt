# Luma::Packaging - cook/package a project into a standalone runnable build.

add_library(LumaPackaging ${LUMA_LIBRARY_TYPE}
    src/Packaging/BootConfig.cpp
    src/Packaging/Packaging.cpp)

add_library(Luma::Packaging ALIAS LumaPackaging)

target_include_directories(LumaPackaging
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

target_link_libraries(LumaPackaging
    PUBLIC Luma::Core Luma::Project Luma::Plugins
    PRIVATE Luma::Serialization)

set_target_properties(LumaPackaging PROPERTIES FOLDER "Engine")
