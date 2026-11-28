# Vendored Luma Rig Builder (LRB) core libraries.
# Source copied verbatim from the standalone LRB repo (Brickstar Games); only
# this shim is Luma-Engine-specific. The ImGui editor and OpenGL renderer are
# intentionally NOT vendored — the Rig Builder UI is rebuilt in Slate + Vulkan.
#
# This shim supplies the three things LRB's module CMakeLists expect that the
# standalone root normally provides: the `lrb_configure_warnings` helper, a
# `glm::glm` target, and an `assimp::assimp` target.

# --- Warning helper (matches standalone LRB; deliberately no /WX — vendored
#     third-party code is not policed by the engine's /WX). ------------------
function(lrb_configure_warnings target_name)
    if(MSVC)
        target_compile_options(${target_name} PRIVATE /W4 /permissive- /MP)
        target_compile_definitions(${target_name} PRIVATE
            _CRT_SECURE_NO_WARNINGS NOMINMAX WIN32_LEAN_AND_MEAN)
    else()
        target_compile_options(${target_name} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endfunction()

# --- glm (header-only), vendored under ThirdParty/glm -----------------------
if(NOT TARGET glm::glm)
    add_library(LumaRig_glm INTERFACE)
    target_include_directories(LumaRig_glm SYSTEM INTERFACE
        "${CMAKE_CURRENT_SOURCE_DIR}/../glm")
    add_library(glm::glm ALIAS LumaRig_glm)
endif()

# --- Assimp: reuse the engine's single Assimp build -------------------------
if(NOT TARGET assimp)
    luma_require_assimp()
endif()
if(NOT TARGET assimp::assimp)
    add_library(assimp::assimp ALIAS assimp)
endif()

# --- Core modules, in dependency order (same order as standalone LRB) --------
add_subdirectory(Source/Diagnostics)
add_subdirectory(Source/Math)
add_subdirectory(Source/Core)
add_subdirectory(Source/Assets)
add_subdirectory(Source/Skeleton)
add_subdirectory(Source/BoneMapping)
add_subdirectory(Source/Rig)
add_subdirectory(Source/Solvers)
add_subdirectory(Source/Constraints)
add_subdirectory(Source/Skinning)
add_subdirectory(Source/Importers)

# Group the vendored targets in IDE solution folders.
foreach(_lrb_t
    LumaRigDiagnostics LumaRigMath LumaRigCore LumaRigAssets LumaRigSkeleton
    LumaRigBoneMapping LumaRigRig LumaRigSolvers LumaRigConstraints
    LumaRigSkinning LumaRigImporters)
    if(TARGET ${_lrb_t})
        set_target_properties(${_lrb_t} PROPERTIES FOLDER "ThirdParty/LumaRig")
    endif()
endforeach()
