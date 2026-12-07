# Luma::Fluid - particle fluid simulation interfaces and CPU reference solver.
add_library(LumaFluid ${LUMA_LIBRARY_TYPE}
    src/Collision/AnalyticFluidField.cpp
    src/Actors/FluidActors.cpp
    src/Components/FluidComponents.cpp
    src/Components/FluidReflection.cpp
    src/Core/FluidMaterial.cpp
    src/Core/FluidParticlePool.cpp
    src/Core/FluidSpatialGrid.cpp
    src/Ocean/FluidOceanService.cpp
    src/Ocean/OceanSpectrum.cpp
    src/Ocean/OceanSurface.cpp
    src/Plugin/WaterscapePlugin.cpp
    src/ShallowWater/ShallowWaterService.cpp
    src/ShallowWater/ShallowWaterSolver.cpp
    src/Solvers/CPUReferenceSolver.cpp
    src/Runtime/FluidSimulationService.cpp
    src/System/FluidSceneSystem.cpp
)

add_library(Luma::Fluid ALIAS LumaFluid)

target_include_directories(LumaFluid
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

target_link_libraries(LumaFluid
    PUBLIC
        Luma::Core
        Luma::Math
        Luma::Serialization
        Luma::Scene
        Luma::Spline
        Luma::Plugins
        Luma::CRXSHEngine)

set_target_properties(LumaFluid PROPERTIES FOLDER "Engine")
