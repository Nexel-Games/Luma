# Luma::Navigation - runtime navigation queries and grid-backed pathfinding.
add_library(LumaNavigation ${LUMA_LIBRARY_TYPE}
    src/NavigationService.cpp)

add_library(Luma::Navigation ALIAS LumaNavigation)

target_include_directories(LumaNavigation
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

target_link_libraries(LumaNavigation PUBLIC Luma::Core Luma::Math)

set_target_properties(LumaNavigation PROPERTIES FOLDER "Engine")
