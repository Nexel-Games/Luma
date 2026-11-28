# Copyright (c) 2026 Brickstar Games. All rights reserved.

add_library(LumaRigBoneMapping STATIC
    src/BoneMappingConfig.cpp
    src/AutoBoneMapper.cpp
    src/BoneMappingValidator.cpp
)

add_library(LumaRig::BoneMapping ALIAS LumaRigBoneMapping)

target_include_directories(LumaRigBoneMapping
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_link_libraries(LumaRigBoneMapping
    PUBLIC
        LumaRig::Skeleton
        LumaRig::Core
        LumaRig::Diagnostics
)

lrb_configure_warnings(LumaRigBoneMapping)
