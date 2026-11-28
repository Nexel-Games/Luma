# Copyright (c) 2026 Brickstar Games. All rights reserved.

add_library(LumaRigRig STATIC
    src/ControlRig.cpp
    src/RigGenerator.cpp
)

add_library(LumaRig::Rig ALIAS LumaRigRig)

target_include_directories(LumaRigRig
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_link_libraries(LumaRigRig
    PUBLIC
        LumaRig::BoneMapping
        LumaRig::Skeleton
        LumaRig::Math
        LumaRig::Diagnostics
)

lrb_configure_warnings(LumaRigRig)
