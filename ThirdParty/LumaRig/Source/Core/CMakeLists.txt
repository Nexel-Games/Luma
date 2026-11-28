# Copyright (c) 2026 Brickstar Games. All rights reserved.

add_library(LumaRigCore STATIC
    src/AppConfig.cpp
    src/RigContext.cpp
)

add_library(LumaRig::Core ALIAS LumaRigCore)

target_include_directories(LumaRigCore
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_link_libraries(LumaRigCore
    PUBLIC
        LumaRig::Diagnostics
        LumaRig::Math
)

lrb_configure_warnings(LumaRigCore)
