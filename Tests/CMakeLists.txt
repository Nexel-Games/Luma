# Luma automated tests (Catch2 v3, run via ctest).

luma_require_catch2()

add_subdirectory(Editor)

add_executable(LumaTests
    Core/AssertTests.cpp
    Core/LogTests.cpp
    Core/LogBufferTests.cpp
    Core/ConfigTests.cpp
    Core/EventTests.cpp
    Core/LayerStackTests.cpp
    Core/ApplicationTests.cpp
    Core/MemoryTests.cpp
    Core/VersionTests.cpp
    Core/RegistrationTests.cpp
    Jobs/JobSystemTests.cpp
    Material/GraphTests.cpp
    Material/ExpressionRegistryTests.cpp
    Material/MaterialAssetsV4Tests.cpp
    Material/CompilerCoreTests.cpp
    Material/ExpressionCompileTests.cpp
    Material/PreshaderTests.cpp
    Material/FunctionCompileTests.cpp
    Material/CompileCoverageTests.cpp
    Rendering/ShaderCompilerTests.cpp
    Rendering/VulkanMaterialLayoutTests.cpp
    Rendering/MaterialRenderTests.cpp
    Material/MaterialMigrationV4Tests.cpp
    Material/LandscapeMaterialTests.cpp
    Tasks/TaskManagerTests.cpp
    Project/ProjectTests.cpp
    Project/ProjectFileTests.cpp
    Project/ProjectManagementTests.cpp
    Project/RecentProjectsTests.cpp
    Plugins/ManifestTests.cpp
    Plugins/DiscoveryTests.cpp
    Plugins/LifecycleTests.cpp
    Plugins/PersistenceTests.cpp
    Plugins/DescriptorTests.cpp
    Plugins/ResolutionTests.cpp
    Plugins/ModuleTests.cpp
    Plugins/SamplePluginTests.cpp
    Plugins/ContentMountTests.cpp
    Plugins/DllModuleTests.cpp
    Plugins/WizardTests.cpp
    Plugins/PackagingTests.cpp
    Serialization/SerialValueTests.cpp
    Serialization/JsonTests.cpp
    Serialization/ReflectionTests.cpp
    Settings/ProjectSettingsDataTests.cpp
    Scene/SceneSerializerTests.cpp
    Scene/ControllerSystemTests.cpp
    Scene/CameraFollowTests.cpp
    Scene/PrefabTests.cpp
    Scene/MeshRendererSerializationTests.cpp
    Scene/LightComponentSerializationTests.cpp
    Scene/LandscapeSerializationTests.cpp
    Scene/AssetReferencesTests.cpp
    Scene/CameraComponentTests.cpp
    Scene/SceneTests.cpp
    Scene/ComponentRegistryTests.cpp
    Scene/UnresolvedComponentTests.cpp
    Scene/EntityTemplateTests.cpp
    Scene/HierarchyTests.cpp
    Scene/SceneSystemsTests.cpp
    Scene/AnimationSystemTests.cpp
    Scene/AnimationGraphTests.cpp
    Math/MathTests.cpp
    ProMesh/ProMeshTests.cpp
    Rig/RigMathTests.cpp
    Rig/RigCoreSmokeTests.cpp
    Rig/BoneMappingTests.cpp
    Rig/MigrationTests.cpp
    Rig/RetargetTests.cpp
    Rig/SoftFKTests.cpp
    Terrain/TerrainDataTests.cpp
    Terrain/TerrainPartitionTests.cpp
    Navigation/NavigationServiceTests.cpp
    Navigation/NavmeshTests.cpp
    Slate/ThemeTests.cpp
    Slate/DrawListTests.cpp
    Slate/IconTests.cpp
    Slate/LumaIconPackTests.cpp
    Slate/WidgetTests.cpp
    Slate/ColorPickerTests.cpp
    Slate/MenuTests.cpp
    Slate/DragDropTests.cpp
    Slate/ModalTests.cpp
    Slate/TextEditStateTests.cpp
    Slate/NumericTextTests.cpp
    Slate/TextFieldTests.cpp
    Slate/SpinBoxTests.cpp
    UI/UIRegistryTests.cpp
    UI/CanvasAssetTests.cpp
    UI/CanvasRuntimeTests.cpp
    UI/CanvasScreenSpaceTests.cpp
    UI/CanvasSceneSystemTests.cpp
    UI/LayoutTests.cpp
    UI/RenderingTests.cpp
    UI/TypographyTests.cpp
    UI/CanvasEditorTests.cpp
    Asset/AssetIdTests.cpp
    Asset/AssetScannerTests.cpp
    Asset/AssetRegistryTests.cpp
    Asset/AnimationDataTests.cpp
    Asset/SkeletalMeshDataTests.cpp
    Asset/MaterialThumbnailTests.cpp
    Asset/AssetPathTests.cpp
    Asset/TextureColorSpaceTests.cpp
    Asset/Import/ImportSceneTests.cpp
    Asset/Import/ModelTranslatorTests.cpp
    Asset/Import/ImageTranslatorTests.cpp
    Asset/Import/AudioTranslatorTests.cpp
    Asset/Import/PipelineTests.cpp
    Asset/Import/FactoryTests.cpp
    Asset/Import/ImportSessionTests.cpp
    Asset/Import/SourceWatchTests.cpp
    Asset/ThumbnailImportTests.cpp
    Audio/AudioDecodeTests.cpp
    Scene/MaterialMigrationTests.cpp
    Material/MaterialModelTests.cpp
    Material/MaterialSerializerTests.cpp
    Material/MaterialLibraryTests.cpp
    Material/MaterialFromTexturesTests.cpp
    Editor/ContentBrowserTests.cpp
    Editor/ThumbnailBudgetTests.cpp
    Editor/ImportDialogTests.cpp
    Editor/ConsoleTests.cpp
    Editor/MaterialSceneBridgeTests.cpp
    Editor/MaterialEditorTests.cpp
    Editor/InspectorMaterialTests.cpp
    Editor/PrefabAssetEditorTests.cpp
    Editor/InspectorRegistryTests.cpp
    Editor/OutlinerRegistryTests.cpp
    Editor/EditorHistoryTests.cpp
    ${CMAKE_SOURCE_DIR}/Editor/LumaEditor/EditorHistory.cpp
    Editor/EditorFrameworkTests.cpp
    Editor/ProjectSettingsTests.cpp
    Editor/PluginsWindowTests.cpp
    CodeEditor/CodeEditorTests.cpp
    Editor/StaticMeshSlotTests.cpp
    XGraph/XGraphRegistryTests.cpp
    XGraph/XGraphCoreAndValidationTests.cpp
    XGraph/XGraphDemoGraphsTests.cpp
XGraph/XGraphPinNameContractTests.cpp
    XGraph/XGraphEditorModelTests.cpp
    Waterscape/WaterscapeTests.cpp
    Fluid/FluidTests.cpp
    Lumenite/LumeniteTests.cpp
    Lumenite/LuminiteRtSdkTests.cpp
    ParticleCore/ParticleCoreTests.cpp
    LumeX/LumeXTests.cpp
    LumeXEditor/LumeXEditorTests.cpp
    XGraph/XGraphBindingTests.cpp
    XGraph/XGraphCompilerTests.cpp
    XGraph/XGraphSceneSystemTests.cpp
    XGraph/ThirdPersonCameraNodeTests.cpp
    ${CMAKE_SOURCE_DIR}/Editor/LumaEditor/XGraphGraphModel.cpp
    Editor/MeshPlacementTests.cpp
    Editor/TransformGizmoTests.cpp
    Editor/BackgroundTasksTests.cpp
    Editor/InstanceParametersTests.cpp
    Editor/MaterialGraphModelTests.cpp
    Editor/MaterialGraphEditorTests.cpp
    Editor/AssetWindowsTests.cpp
    GraphEditor/GraphEditorCoreTests.cpp
    GraphEditor/GraphControllerTests.cpp
    GraphEditor/GraphEditorWidgetTests.cpp
    GraphEditor/GraphPaletteTests.cpp
    GraphEditor/DrawListAntiAliasTests.cpp
    VFS/PathTests.cpp
    VFS/VFSTests.cpp
    VFS/FileWatcherTests.cpp
    Packaging/PackagingTests.cpp
    Rendering/ClusterGridTests.cpp
    Rendering/LtcAreaLightTests.cpp
    Rendering/QualityTierTests.cpp
    Rendering/PostProcessGraphTests.cpp
    Rendering/TemporalJitterTests.cpp
    Rendering/VelocityTests.cpp
    Rendering/LuminiteDenoiseInputsTests.cpp
    Rendering/LuminiteFinalGatherTests.cpp
    Rendering/TaaResolveTests.cpp
    Rendering/ColorGradeTests.cpp
    Rendering/SsaoTests.cpp
    Rendering/VolumeClusterTests.cpp
    Rendering/MeshGeometryTests.cpp
    Rendering/MeshSimplifyTests.cpp
    Rendering/PerformanceSettingsTests.cpp
    Rendering/MaterialGpuDescTests.cpp
    Rendering/DebugDrawTests.cpp
    Rendering/BakeCameraMesh.cpp
    Rendering/VulkanTextureCacheTests.cpp
    Rendering/VulkanUITextureTests.cpp
    Rendering/VulkanMaterialSystemTests.cpp
    API/RegistryTests.cpp
    API/SceneApiTests.cpp
    API/RuntimeApiTests.cpp
    Fixtures/GenerateMaterialShowcase.cpp)

target_link_libraries(LumaTests PRIVATE Luma::EngineAPI Luma::Core Luma::Jobs Luma::Tasks Luma::Project Luma::Plugins Luma::EditorPlugins Luma::CodeEditor Luma::Serialization Luma::Scene Luma::Slate Luma::UIRuntime Luma::Asset Luma::Audio Luma::VFS Luma::Packaging Luma::Material Luma::MaterialCompiler Luma::ShaderCompiler Luma::AssetImport Luma::PanelContentBrowserForTest Luma::PanelConsole Luma::Gizmo Luma::Mesh Luma::ProMesh Luma::SceneRender Luma::PanelMaterialEditor Luma::PanelInspector Luma::PanelWorldOutliner Luma::PanelProjectSettings Luma::PanelBackgroundTasks Luma::PanelImportDialog Luma::PanelViewport Luma::RenderVulkan Luma::MaterialEditors Luma::GraphEditor Luma::AssetWindows Luma::CanvasEditor Luma::GraphicsSettings Luma::ProjectSettings Luma::Profiling Luma::Rig Luma::Terrain Luma::Navigation Catch2::Catch2WithMain)

add_executable(LumaFluidTests Fluid/FluidTests.cpp)
target_link_libraries(LumaFluidTests PRIVATE Luma::Fluid Luma::Scene Catch2::Catch2WithMain)
set_target_properties(LumaFluidTests PROPERTIES FOLDER "Tests")
add_test(NAME LumaFluidTests COMMAND LumaFluidTests)

set_target_properties(LumaTests PROPERTIES FOLDER "Tests")

add_executable(LumaPreferencesTests Editor/PreferencesTests.cpp)
target_compile_definitions(LumaPreferencesTests PRIVATE LUMA_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_link_libraries(LumaPreferencesTests PRIVATE Luma::PanelPreferences Catch2::Catch2WithMain)
set_target_properties(LumaPreferencesTests PROPERTIES FOLDER "Tests")
add_test(NAME LumaPreferencesTests COMMAND LumaPreferencesTests)

# Gameplay Input System (Task 011). A focused binary linking only Luma::Input so
# input tests build and run without the full editor/renderer test target.
add_executable(LumaInputTests
    Input/ControlPathTests.cpp
    Input/InputValueTests.cpp
    Input/GuidTests.cpp
    Input/DeviceTests.cpp
    Input/EventQueueTests.cpp
    Input/BridgeTests.cpp
    Input/AssetSerializationTests.cpp
    Input/ProcessorTests.cpp
    Input/CompositeTests.cpp
    Input/InteractionTests.cpp
    Input/EvaluationTests.cpp
    Input/RuntimeTests.cpp
    Input/ContextRebindTests.cpp
    Input/PlayerTests.cpp
    Input/PlayInputStateTests.cpp
    Input/GamepadTests.cpp)
target_link_libraries(LumaInputTests PRIVATE Luma::Input Catch2::Catch2WithMain)
set_target_properties(LumaInputTests PROPERTIES FOLDER "Tests")
add_test(NAME LumaInputTests COMMAND LumaInputTests)

# Integration tests for Luma::InputEngine (Asset Registry etc.). Separate target
# because it links the heavier Asset module.
add_executable(LumaInputEngineTests Input/AssetTypeTests.cpp)
target_link_libraries(LumaInputEngineTests PRIVATE Luma::InputEngine Catch2::Catch2WithMain)
set_target_properties(LumaInputEngineTests PROPERTIES FOLDER "Tests")
add_test(NAME LumaInputEngineTests COMMAND LumaInputEngineTests)

add_executable(LumaInputEditorTests Input/InputEditorTests.cpp)
target_link_libraries(LumaInputEditorTests PRIVATE Luma::InputEditor Catch2::Catch2WithMain)
set_target_properties(LumaInputEditorTests PROPERTIES FOLDER "Tests")
add_test(NAME LumaInputEditorTests COMMAND LumaInputEditorTests)

# Runtime audio: mixer bus graph, spatialization math, mixer file round-trip,
# and the agent-facing AudioApi (mixer + scene authoring). Links Luma::AudioEngine
# (which brings Luma::Audio + Luma::Scene) so no device or renderer is needed.
add_executable(LumaAudioTests Audio/AudioMixerTests.cpp Audio/AudioEffectTests.cpp)
target_link_libraries(LumaAudioTests PRIVATE Luma::Audio Luma::AudioEngine Catch2::Catch2WithMain)
set_target_properties(LumaAudioTests PROPERTIES FOLDER "Tests")
add_test(NAME LumaAudioTests COMMAND LumaAudioTests)

# One ctest entry that runs the whole Catch2 binary (reports per-assertion on
# failure). Fine-grained catch_discover_tests can be adopted later.
add_test(NAME LumaTests COMMAND LumaTests)

set(LUMA_DLL_FIXTURE_ROOT "${CMAKE_BINARY_DIR}/DllPluginFixtures")
add_library(DllProbeDll SHARED Plugins/Fixtures/DllProbeModule.cpp)
target_include_directories(DllProbeDll PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Plugins/Fixtures)
target_link_libraries(DllProbeDll PRIVATE Luma::Plugins Luma::Scene)
target_compile_definitions(DllProbeDll PRIVATE LUMA_MODULE_DLL=1)
set_target_properties(DllProbeDll PROPERTIES
    FOLDER "Tests/Fixtures"
    OUTPUT_NAME "LumaEditor-DllProbe"
    WINDOWS_EXPORT_ALL_SYMBOLS ON
    RUNTIME_OUTPUT_DIRECTORY "${LUMA_DLL_FIXTURE_ROOT}/DllProbe/Binaries/Win64/$<CONFIG>"
    LIBRARY_OUTPUT_DIRECTORY "${LUMA_DLL_FIXTURE_ROOT}/DllProbe/Binaries/Win64/$<CONFIG>"
    ARCHIVE_OUTPUT_DIRECTORY "${LUMA_DLL_FIXTURE_ROOT}/DllProbe/Binaries/Win64/$<CONFIG>")

add_library(DllProbeBadApiDll SHARED Plugins/Fixtures/DllProbeBadApi.cpp)
target_link_libraries(DllProbeBadApiDll PRIVATE Luma::Plugins)
target_compile_definitions(DllProbeBadApiDll PRIVATE LUMA_MODULE_DLL=1)
set_target_properties(DllProbeBadApiDll PROPERTIES
    FOLDER "Tests/Fixtures"
    OUTPUT_NAME "LumaEditor-DllProbeBadApi"
    WINDOWS_EXPORT_ALL_SYMBOLS ON
    RUNTIME_OUTPUT_DIRECTORY "${LUMA_DLL_FIXTURE_ROOT}/DllProbeBadApi/Binaries/Win64/$<CONFIG>"
    LIBRARY_OUTPUT_DIRECTORY "${LUMA_DLL_FIXTURE_ROOT}/DllProbeBadApi/Binaries/Win64/$<CONFIG>"
    ARCHIVE_OUTPUT_DIRECTORY "${LUMA_DLL_FIXTURE_ROOT}/DllProbeBadApi/Binaries/Win64/$<CONFIG>")
add_library(DllProbeNoExportDll SHARED Plugins/Fixtures/DllProbeNoExport.cpp)
set_target_properties(DllProbeNoExportDll PROPERTIES
    FOLDER "Tests/Fixtures"
    OUTPUT_NAME "LumaEditor-DllProbeNoExport"
    WINDOWS_EXPORT_ALL_SYMBOLS ON
    RUNTIME_OUTPUT_DIRECTORY "${LUMA_DLL_FIXTURE_ROOT}/DllProbeNoExport/Binaries/Win64/$<CONFIG>"
    LIBRARY_OUTPUT_DIRECTORY "${LUMA_DLL_FIXTURE_ROOT}/DllProbeNoExport/Binaries/Win64/$<CONFIG>"
    ARCHIVE_OUTPUT_DIRECTORY "${LUMA_DLL_FIXTURE_ROOT}/DllProbeNoExport/Binaries/Win64/$<CONFIG>")
add_dependencies(LumaTests DllProbeDll DllProbeBadApiDll DllProbeNoExportDll)

set(LUMA_WIZARD_FIXTURE_ROOT "${CMAKE_BINARY_DIR}/WizardFixtures")
set(_wizard_engine_range ">=${PROJECT_VERSION} <1.0.0")

function(luma_wizard_fixture_dll pluginName moduleName source)
    cmake_parse_arguments(WF "" "" "INCLUDES;LIBS" ${ARGN})
    add_library(${pluginName}Dll SHARED ${source})
    if(WF_INCLUDES)
        target_include_directories(${pluginName}Dll PRIVATE ${WF_INCLUDES})
    endif()
    target_link_libraries(${pluginName}Dll PRIVATE ${WF_LIBS})
    target_compile_definitions(${pluginName}Dll PRIVATE LUMA_MODULE_DLL=1)
    set_target_properties(${pluginName}Dll PROPERTIES
        FOLDER "Tests/Fixtures"
        OUTPUT_NAME "LumaEditor-${moduleName}"
        WINDOWS_EXPORT_ALL_SYMBOLS ON
        RUNTIME_OUTPUT_DIRECTORY "${LUMA_WIZARD_FIXTURE_ROOT}/${pluginName}/Binaries/Win64/$<CONFIG>"
        LIBRARY_OUTPUT_DIRECTORY "${LUMA_WIZARD_FIXTURE_ROOT}/${pluginName}/Binaries/Win64/$<CONFIG>"
        ARCHIVE_OUTPUT_DIRECTORY "${LUMA_WIZARD_FIXTURE_ROOT}/${pluginName}/Binaries/Win64/$<CONFIG>")
    add_dependencies(LumaTests ${pluginName}Dll)
endfunction()

luma_scaffold_plugin(Blank "${LUMA_WIZARD_FIXTURE_ROOT}/WizardBlank" WizardBlank
    FRIENDLY "Wizard Blank" AUTHOR "Luma" DESCRIPTION "Blank fixture" CATEGORY "Tests"
    ENGINE_VERSION "${_wizard_engine_range}")
luma_wizard_fixture_dll(WizardBlank WizardBlank
    "${LUMA_WIZARD_FIXTURE_ROOT}/WizardBlank/Source/WizardBlank/Private/WizardBlankModule.cpp"
    LIBS Luma::Plugins)

luma_scaffold_plugin(ContentOnly "${LUMA_WIZARD_FIXTURE_ROOT}/WizardContent" WizardContent
    FRIENDLY "Wizard Content" AUTHOR "Luma" DESCRIPTION "Content fixture" CATEGORY "Tests"
    ENGINE_VERSION "${_wizard_engine_range}")

luma_scaffold_plugin(EditorToolbarButton "${LUMA_WIZARD_FIXTURE_ROOT}/WizardToolbar" WizardToolbar
    FRIENDLY "Wizard Toolbar" AUTHOR "Luma" DESCRIPTION "Toolbar fixture" CATEGORY "Tests"
    ENGINE_VERSION "${_wizard_engine_range}")
luma_wizard_fixture_dll(WizardToolbar WizardToolbarEditor
    "${LUMA_WIZARD_FIXTURE_ROOT}/WizardToolbar/Source/WizardToolbarEditor/Private/WizardToolbarEditorModule.cpp"
    LIBS Luma::Plugins Luma::EditorFramework Luma::Slate)

luma_scaffold_plugin(EditorStandaloneWindow "${LUMA_WIZARD_FIXTURE_ROOT}/WizardWindow" WizardWindow
    FRIENDLY "Wizard Window" AUTHOR "Luma" DESCRIPTION "Window fixture" CATEGORY "Tests"
    ENGINE_VERSION "${_wizard_engine_range}")
luma_wizard_fixture_dll(WizardWindow WizardWindowEditor
    "${LUMA_WIZARD_FIXTURE_ROOT}/WizardWindow/Source/WizardWindowEditor/Private/WizardWindowEditorModule.cpp"
    LIBS Luma::Plugins Luma::EditorFramework Luma::Slate)

luma_scaffold_plugin(RuntimeComponent "${LUMA_WIZARD_FIXTURE_ROOT}/WizardComp" WizardComp
    FRIENDLY "Wizard Comp" AUTHOR "Luma" DESCRIPTION "Component fixture" CATEGORY "Tests"
    ENGINE_VERSION "${_wizard_engine_range}")
luma_wizard_fixture_dll(WizardComp WizardComp
    "${LUMA_WIZARD_FIXTURE_ROOT}/WizardComp/Source/WizardComp/Private/WizardCompModule.cpp"
    INCLUDES "${LUMA_WIZARD_FIXTURE_ROOT}/WizardComp/Source/WizardComp/Public"
    LIBS Luma::Plugins Luma::Scene)

target_compile_definitions(LumaTests PRIVATE
    LUMA_ENGINE_LINK_DUMP="${CMAKE_BINARY_DIR}/generated/LumaEngineLinkLibraries.txt")
target_compile_definitions(LumaTests PRIVATE LUMA_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_compile_definitions(LumaTests PRIVATE LUMA_DLL_FIXTURE_ROOT="${LUMA_DLL_FIXTURE_ROOT}")
target_compile_definitions(LumaTests PRIVATE LUMA_WIZARD_FIXTURE_ROOT="${LUMA_WIZARD_FIXTURE_ROOT}")
target_compile_definitions(LumaTests PRIVATE
    LUMA_SHADER_DIR="${CMAKE_BINARY_DIR}/shaders"
    LUMA_SHADER_SOURCE_DIR="${CMAKE_SOURCE_DIR}/Engine/Rendering/Vulkan/shaders")

# Backend tests drive the Vulkan module's internal classes on a real device.
target_include_directories(LumaTests PRIVATE ${CMAKE_SOURCE_DIR}/Engine/Rendering/Vulkan/src ${CMAKE_SOURCE_DIR}/ThirdParty/stb ${CMAKE_SOURCE_DIR}/Editor/LumaEditor)
target_link_libraries(LumaTests PRIVATE Vulkan::Vulkan Luma::Renderer Luma::XGraph Luma::CRXSHEngine Luma::InputEngine Luma::Waterscape Luma::Fluid Luma::Lumenite Luma::ParticleCore Luma::LumeX Luma::LumeXEditor Luma::UIScene)

# Luminite RT SDK presence/link test (NRD denoiser + RTXDI ReSTIR).
if(TARGET NRD)
    target_link_libraries(LumaTests PRIVATE NRD)
    target_include_directories(LumaTests PRIVATE
        ${CMAKE_SOURCE_DIR}/ThirdParty/NRD/Include
        ${CMAKE_SOURCE_DIR}/ThirdParty/NRD/Integration)
    # Match the static-lib linkage NRD.h selects on NRD_STATIC_LIBRARY (else it
    # declares the API extern "C" and the mangled static symbols go unresolved).
    target_compile_definitions(LumaTests PRIVATE LUMA_WITH_RT_SDKS=1 NRD_STATIC_LIBRARY)
endif()
if(TARGET Rtxdi)
    target_link_libraries(LumaTests PRIVATE Rtxdi)
endif()
