# Copyright (c) 2026 Brickstar Games. All rights reserved.

add_library(LumaRigAssets STATIC
    src/CharacterDocument.cpp
)

add_library(LumaRig::Assets ALIAS LumaRigAssets)

target_include_directories(LumaRigAssets
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_link_libraries(LumaRigAssets
    PUBLIC
        LumaRig::Math
        LumaRig::Diagnostics
)

lrb_configure_warnings(LumaRigAssets)
