# Luma::CRXSH - the custom rigid-body physics engine (CRXSH) plus the scene-
# system bridge that drives it from the ECS. The core (shapes, collision,
# solver, world) depends only on Luma::Math; the bridge adds Luma::Scene.

add_library(LumaCRXSH ${LUMA_LIBRARY_TYPE}
    src/GjkEpa.cpp
    src/Collision.cpp
    src/Solver.cpp
    src/World.cpp
    src/PhysicsSystem.cpp)

add_library(Luma::CRXSH ALIAS LumaCRXSH)

target_include_directories(LumaCRXSH
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

target_link_libraries(LumaCRXSH PUBLIC Luma::Core Luma::Math Luma::Scene)

set_target_properties(LumaCRXSH PROPERTIES FOLDER "Engine")
