# Copyright (c) 2026 Brickstar Games. All rights reserved.

add_library(LumaRigMath INTERFACE)
add_library(LumaRig::Math ALIAS LumaRigMath)

target_include_directories(LumaRigMath
    INTERFACE
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_link_libraries(LumaRigMath
    INTERFACE
        glm::glm
)
