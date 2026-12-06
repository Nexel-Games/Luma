# Luma::Terrain — renderer-agnostic terrain/landscape core (tiled height field +
# paint-weight layers with height/slope blending). The editor sculpts/paints it;
# the render path builds LOD meshes and the terrain shader blends its layers.

add_library(LumaTerrain ${LUMA_LIBRARY_TYPE}
    src/TerrainData.cpp
    src/TerrainIO.cpp
    src/TerrainMesh.cpp
    src/TerrainStreaming.cpp
    src/TerrainBrush.cpp)

add_library(Luma::Terrain ALIAS LumaTerrain)

target_include_directories(LumaTerrain
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

target_link_libraries(LumaTerrain
    PUBLIC Luma::Core Luma::Math Luma::RHI)

set_target_properties(LumaTerrain PROPERTIES FOLDER "Engine")
