# Copyright (c) 2026 Brickstar Games. All rights reserved.

add_library(LumaRigSkeleton STATIC
    src/WorkingSkeleton.cpp
    src/SkeletonHistory.cpp
)

add_library(LumaRig::Skeleton ALIAS LumaRigSkeleton)

target_include_directories(LumaRigSkeleton
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_link_libraries(LumaRigSkeleton
    PUBLIC
        LumaRig::Assets
        LumaRig::Core
        LumaRig::Math
        LumaRig::Diagnostics
)

lrb_configure_warnings(LumaRigSkeleton)
