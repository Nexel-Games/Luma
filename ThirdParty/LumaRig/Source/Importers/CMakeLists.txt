# Copyright (c) 2026 Brickstar Games. All rights reserved.

add_library(LumaRigImporters STATIC
    src/CharacterImportValidator.cpp
    src/AssimpCharacterImporter.cpp
)

add_library(LumaRig::Importers ALIAS LumaRigImporters)

target_include_directories(LumaRigImporters
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_link_libraries(LumaRigImporters
    PUBLIC
        LumaRig::Assets
        LumaRig::Core
    PRIVATE
        assimp::assimp
)

lrb_configure_warnings(LumaRigImporters)
