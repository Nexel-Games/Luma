# Copyright (c) 2026 Brickstar Games. All rights reserved.

add_library(LumaRigSolvers STATIC
    src/TwoBoneIKSolver.cpp
    src/CCDIKSolver.cpp
    src/FABRIKSolver.cpp
    src/IKFKBlender.cpp
)

add_library(LumaRig::Solvers ALIAS LumaRigSolvers)

target_include_directories(LumaRigSolvers
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_link_libraries(LumaRigSolvers
    PUBLIC
        LumaRig::Skeleton
        LumaRig::Math
        LumaRig::Diagnostics
)

lrb_configure_warnings(LumaRigSolvers)
