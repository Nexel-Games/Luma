# Luma::XGraph - Native Visual Scripting Framework
# Provides the node definition registry, strongly-typed pin & type system,
# graph data model, serialization, validation, runtime execution engine,
# and modular engine API bindings.

add_library(LumaXGraph ${LUMA_LIBRARY_TYPE}
    src/Core/XGraphTypes.cpp
    src/Core/XGraphPin.cpp
    src/Core/XGraphNode.cpp
    src/Core/XGraphRegistry.cpp
    src/Core/XGraphNodeFactory.cpp
    src/Core/XGraphDiagnostics.cpp
    src/Types/TypeRegistry.cpp
    src/Types/TypeConversion.cpp
    src/Graph/XGraph.cpp
    src/Graph/XGraphSerializer.cpp
    src/Validation/ConnectionValidator.cpp
    src/Validation/GraphValidator.cpp
    src/Validation/GraphCompiler.cpp
    src/Runtime/RuntimeValues.cpp
    src/Runtime/ExecutionContext.cpp
    src/Runtime/NodeExecution.cpp
    src/Runtime/XGraphSceneSystem.cpp
    src/Bindings/EngineBindings.cpp
    src/Nodes/GeneratedRegistryCatalog.cpp
    src/Nodes/CoreNodes.cpp
    src/Nodes/CoreExtendedNodes.cpp
    src/Nodes/MathContainerNodes.cpp
    src/Nodes/MathContainerExtendedNodes.cpp
    src/Nodes/GameplayNodes.cpp
    src/Nodes/ThirdPersonNodes.cpp
    src/Nodes/FrameworkNodes.cpp
    src/Nodes/TransformNodes.cpp
    src/Nodes/RandomNoiseNodes.cpp
    src/Nodes/TextFormatNodes.cpp
    src/Nodes/ContainerNodes.cpp
    src/Nodes/DebugDrawNodes.cpp
    src/Nodes/StateMachineNodes.cpp
    src/Nodes/TimerNodes.cpp
    src/Nodes/SceneExtNodes.cpp
    src/Nodes/NavigationNodes.cpp
    src/Nodes/WaterscapeNodes.cpp
    src/Nodes/LumeniteNodes.cpp
    src/Nodes/LumeXNodes.cpp
)

add_library(Luma::XGraph ALIAS LumaXGraph)

if (MSVC)
    set_source_files_properties(src/Nodes/GeneratedRegistryCatalog.cpp PROPERTIES COMPILE_OPTIONS "/bigobj")
    set_source_files_properties(src/Nodes/CoreNodes.cpp PROPERTIES COMPILE_OPTIONS "/bigobj")
    set_source_files_properties(src/Nodes/CoreExtendedNodes.cpp PROPERTIES COMPILE_OPTIONS "/bigobj")
    set_source_files_properties(src/Nodes/MathContainerNodes.cpp PROPERTIES COMPILE_OPTIONS "/bigobj")
    set_source_files_properties(src/Nodes/MathContainerExtendedNodes.cpp PROPERTIES COMPILE_OPTIONS "/bigobj")
    set_source_files_properties(src/Nodes/GameplayNodes.cpp PROPERTIES COMPILE_OPTIONS "/bigobj")
    set_source_files_properties(src/Nodes/ThirdPersonNodes.cpp PROPERTIES COMPILE_OPTIONS "/bigobj")
    set_source_files_properties(src/Nodes/FrameworkNodes.cpp PROPERTIES COMPILE_OPTIONS "/bigobj")
endif()

target_include_directories(LumaXGraph
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

target_include_directories(LumaXGraph SYSTEM
    PUBLIC ${PROJECT_SOURCE_DIR}/ThirdParty/entt/single_include)

target_link_libraries(LumaXGraph
    PUBLIC
        Luma::Core
        Luma::Math
        Luma::Serialization
        Luma::Scene
        Luma::Asset
        Luma::EngineAPI
    PRIVATE
        Luma::CRXSHEngine
        Luma::Waterscape
        Luma::Lumenite
        Luma::LumeX
        Luma::Input
        Luma::InputEngine
        Luma::Audio
        Luma::UIRuntime
        Luma::Terrain
        Luma::Navigation
        Luma::Material
        Luma::RHI
        Luma::Profiling)

set_target_properties(LumaXGraph PROPERTIES FOLDER "Engine")
