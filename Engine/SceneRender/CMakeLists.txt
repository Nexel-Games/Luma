# Luma::SceneRender - engine glue between scene material slots / mesh assets
# and the renderer's SceneRenderer residency API. Builds the per-frame
# SceneInstance list from an ECS scene. Shared by the editor viewport and the
# standalone runtime (no editor-UI dependencies).

add_library(LumaSceneRender ${LUMA_LIBRARY_TYPE}
    src/MaterialGpuCompile.cpp
    src/MaterialSceneBridge.cpp
    src/RuntimeSceneView.cpp)

add_library(Luma::SceneRender ALIAS LumaSceneRender)

target_include_directories(LumaSceneRender
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE ${CMAKE_SOURCE_DIR}/ThirdParty/stb)

target_link_libraries(LumaSceneRender
    PUBLIC Luma::Core Luma::Math Luma::RHI Luma::Scene Luma::Asset Luma::Material Luma::ShaderCompiler Luma::Jobs
        Luma::MaterialCompiler Luma::Rig
    PRIVATE Luma::Mesh)

# Generated material shaders #include the engine's pass templates.
target_compile_definitions(LumaSceneRender PRIVATE
    LUMA_SHADER_SOURCE_DIR="${CMAKE_SOURCE_DIR}/Engine/Rendering/Vulkan/shaders")

set_target_properties(LumaSceneRender PROPERTIES FOLDER "Engine")
