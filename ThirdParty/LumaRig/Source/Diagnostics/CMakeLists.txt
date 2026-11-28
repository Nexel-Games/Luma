# Copyright (c) 2026 Brickstar Games. All rights reserved.

add_library(LumaRigDiagnostics STATIC
    src/Logger.cpp
)

add_library(LumaRig::Diagnostics ALIAS LumaRigDiagnostics)

target_include_directories(LumaRigDiagnostics
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

lrb_configure_warnings(LumaRigDiagnostics)
