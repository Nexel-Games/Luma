# Luma::ProMesh — native editable polygon modelling core (topology, primitives,
# render-mesh evaluation, picking and modelling operations). Renderer-agnostic:
# it depends only on Math, Core, Serialization and the RHI mesh format, and the
# editor/scene layers consume it.

add_library(LumaProMesh ${LUMA_LIBRARY_TYPE}
    src/EditableMesh.cpp
    src/Primitives.cpp
    src/Operations.cpp
    src/RenderMesh.cpp
    src/Picking.cpp)

add_library(Luma::ProMesh ALIAS LumaProMesh)

target_include_directories(LumaProMesh
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

target_link_libraries(LumaProMesh
    PUBLIC Luma::Core Luma::Math Luma::RHI Luma::Serialization)

set_target_properties(LumaProMesh PROPERTIES FOLDER "Engine")
