# Copyright (c) 2026 Brickstar Games. All rights reserved.

add_library(LumaRigConstraints STATIC
    src/ConstraintStack.cpp
)

add_library(LumaRig::Constraints ALIAS LumaRigConstraints)

target_include_directories(LumaRigConstraints
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_link_libraries(LumaRigConstraints
    PUBLIC
        LumaRig::Skeleton
        LumaRig::Math
        LumaRig::Diagnostics
)

lrb_configure_warnings(LumaRigConstraints)
