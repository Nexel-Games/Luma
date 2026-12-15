# LumaEngine.exe - the runtime host that opens the window and runs the loop.
# This is the Milestone 1 deliverable.

add_executable(LumaEngine
    main.cpp)

target_link_libraries(LumaEngine
    PRIVATE Luma::Core Luma::Platform Luma::RenderVulkan Luma::VFS Luma::GraphicsSettings Luma::Profiling
            Luma::Plugins Luma::Scene Luma::Project Luma::Packaging Luma::CRXSH Luma::CRXSHEngine
            Luma::Asset Luma::UIRuntime Luma::UIScene
            Luma::XGraph Luma::Input Luma::InputEngine Luma::EngineAPI
            Luma::Audio Luma::AudioEngine
            Luma::SceneRender Luma::Material Luma::Renderer)

set_target_properties(LumaEngine PROPERTIES
    OUTPUT_NAME "LumaEngine"
    FOLDER "Runtime")
