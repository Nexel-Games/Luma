# Copyright (c) 2026 Brickstar Games. All rights reserved.

add_library(LumaRigSkinning STATIC
    src/SkinningEngine.cpp
)

add_library(LumaRig::Skinning ALIAS LumaRigSkinning)

target_include_directories(LumaRigSkinning
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_link_libraries(LumaRigSkinning
    PUBLIC
        LumaRig::Assets
        LumaRig::Skeleton
        LumaRig::Math
        LumaRig::Diagnostics
)

lrb_configure_warnings(LumaRigSkinning)
