# Luma::Rig — engine-facing bridge to the vendored Luma Rig Builder (LRB) cores.
# This is the ONLY engine module that includes glm / LumaRig headers; it exposes
# the rig pipeline to the rest of the engine in Luma::Math terms.

add_library(LumaRig_Engine ${LUMA_LIBRARY_TYPE}
    src/RigMath.cpp
    src/RigCore.cpp
    src/BoneMapping.cpp
    src/Migration.cpp
    src/Retarget.cpp)

add_library(Luma::Rig ALIAS LumaRig_Engine)

target_include_directories(LumaRig_Engine
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

target_link_libraries(LumaRig_Engine
    PUBLIC  Luma::Core Luma::Math Luma::Asset glm::glm
    PRIVATE Luma::Flags Luma::Serialization LumaRig::Skeleton LumaRig::BoneMapping LumaRig::Rig)

set_target_properties(LumaRig_Engine PROPERTIES FOLDER "Engine")
