# Luma::RenderVulkan - Vulkan 1.3 backend implementing Luma::RHI.
# All Vulkan types are confined to this module (Vulkan linked PRIVATE).

add_library(LumaRenderVulkan ${LUMA_LIBRARY_TYPE}
    src/Vulkan/VulkanCommon.cpp
    src/Vulkan/VulkanInstance.cpp
    src/Vulkan/VulkanDevice.cpp
    src/Vulkan/VulkanSwapchain.cpp
    src/Vulkan/VulkanShader.cpp
    src/Vulkan/VulkanMemory.cpp
    src/Vulkan/VulkanTexture.cpp
    src/Vulkan/Textures/VulkanTextureCache.cpp
    src/Vulkan/Meshes/VulkanMeshCache.cpp
    src/Vulkan/RayTracing/VulkanAccelerationStructures.cpp
    src/Vulkan/RayTracing/VulkanLumeniteHardware.cpp
    src/Vulkan/Denoise/LuminiteDenoiseInputs.cpp
    src/Vulkan/RayTracing/LuminiteRayPasses.cpp
    src/Vulkan/Denoise/NrdIntegration.cpp
    src/Vulkan/Fluid/FluidDepthSmoother.cpp
    src/Vulkan/Ocean/VulkanOcean.cpp
    src/Vulkan/Waterscape/VulkanShallowWater.cpp
    src/Vulkan/Materials/VulkanMaterialLayout.cpp
    src/Vulkan/Materials/VulkanMaterialPipelines.cpp
    src/Vulkan/Materials/VulkanMaterialSystem.cpp
    src/Vulkan/Selection/VulkanSelectionOutlinePass.cpp
    src/Vulkan/UI/VulkanUIPass.cpp
    src/Vulkan/Grid/VulkanGridPass.cpp
    src/Vulkan/Overlay/VulkanOverlayLinePass.cpp
    src/Vulkan/Overlay/VulkanOverlaySurfacePass.cpp
    src/Vulkan/SkyLight/VulkanSkyLight.cpp
    src/Vulkan/EyeAdaptation/VulkanEyeAdaptation.cpp
    src/Vulkan/VulkanRenderer.cpp
    src/Vulkan/RuntimePaths.cpp
    src/Vulkan/Profiling/VulkanGpuTimer.cpp
    src/Vulkan/Clustered/ClusterGrid.cpp
    src/Vulkan/Clustered/QualityNegotiation.cpp
    src/Vulkan/Lighting/LtcAreaLight.cpp
    src/Vulkan/PostProcess/PostProcessGraph.cpp
    src/Vulkan/PostProcess/TemporalJitter.cpp
    src/Vulkan/PostProcess/Velocity.cpp
    src/Vulkan/PostProcess/TaaResolve.cpp
    src/Vulkan/PostProcess/ColorGrade.cpp
    src/Vulkan/PostProcess/Ssao.cpp
    src/Vulkan/LumeX/VolumeClusters.cpp
    src/Vulkan/LumeX/GpuParticleSim.cpp
    src/VulkanDeferredRenderer.cpp)

# RTXGI 1.3.7 nests two generated namespace headers and MSVC reports C4515;
# suppress that vendor-header-only warning for the integration translation unit.
set_source_files_properties(src/Vulkan/RayTracing/VulkanLumeniteHardware.cpp
    PROPERTIES COMPILE_OPTIONS "$<$<CXX_COMPILER_ID:MSVC>:/wd4515>")

add_library(Luma::RenderVulkan ALIAS LumaRenderVulkan)

# Embed Debug information in each object to avoid concurrent compiler writes
# to a single module PDB during Ninja builds.
if(MSVC)
    target_compile_options(LumaRenderVulkan PRIVATE "$<$<CONFIG:Debug>:/Z7>")
endif()

# --- Shader compilation: GLSL -> SPIR-V via glslc -------------------------
set(_luma_shader_src ${CMAKE_CURRENT_SOURCE_DIR}/shaders)
set(_luma_shader_out ${CMAKE_BINARY_DIR}/shaders)
file(MAKE_DIRECTORY ${_luma_shader_out})

if(NOT Vulkan_GLSLC_EXECUTABLE)
    message(FATAL_ERROR "Luma: glslc not found (needed to compile shaders)")
endif()

set(_luma_spv_outputs)
foreach(shader ui.vert ui.frag
               lumenite_gi.rgen lumenite_gi.rmiss lumenite_gi.rchit
               lumenite_ddgi_extract.comp
               luminite_denoise_inputs.comp
               luminite_finalgather.rgen
               grid.vert grid.frag
               deferred_lighting.vert deferred_lighting.frag deferred_lighting_rt.frag
               fxaa.frag
               taa_resolve.frag
               ssao.frag
               bloom_downsample.frag bloom_upsample.frag bloom_composite.frag
               skylight_capture.comp skylight_downsample.comp
               skylight_filter.comp skylight_sh.comp
               cluster_build.comp light_cull.comp
               fluid/FluidPredict.comp fluid/FluidHashClear.comp fluid/FluidSpatialHash.comp
               fluid/FluidLambda.comp fluid/FluidCorrection.comp fluid/FluidApply.comp fluid/FluidVelocity.comp
               fluid/FluidWater.frag fluid/FluidDensity.frag fluid/FluidDepthSmooth.comp
               fluid/FluidAnisotropy.comp fluid/FluidEllipsoid.vert fluid/FluidEllipsoidDepth.frag
               fluid/FluidFoam.vert fluid/FluidFoam.frag
               ocean/OceanSpectrum.comp ocean/OceanFFT.comp ocean/OceanAssemble.comp
               ocean/Ocean.vert ocean/Ocean.frag
               waterscape/ShallowWaterStep.comp waterscape/ShallowWater.vert waterscape/ShallowWater.frag
               eye_histogram.comp eye_adapt.comp
               overlay_line.vert overlay_line.frag
               overlay_surface.vert overlay_surface.frag
               selection_outline.vert selection_outline.frag
               lumex/ParticleSpawn.comp
               lumex/ParticleUpdate.comp
               lumex/ParticleCollision.comp
               lumex/ParticleInit.comp
               lumex/ParticleCompact.comp
               lumex/ParticleBitonicSort.comp
               lumex/ParticleToRender.comp
               lumex/ParticleSprite.vert lumex/ParticleSprite.frag lumex/ParticleHeatHaze.frag
               lumex/ParticleRibbon.vert lumex/ParticleRibbon.frag
               lumex/ParticleMesh.vert lumex/ParticleMesh.frag
               lumex/ParticleVolumeBin.comp
               lumex/ParticleVolumeAccum.comp
               lumex/ParticleVolumeLight.comp
               lumex/ParticleVolumeRaymarch.comp
               lumex/ParticleVolumeComposite.vert lumex/ParticleVolumeComposite.frag)
    get_filename_component(_shader_out_dir "${_luma_shader_out}/${shader}.spv" DIRECTORY)
    set(_gi_deps)
    if(shader MATCHES "^deferred_lighting.*frag$" OR shader MATCHES "^lumenite_gi" OR shader MATCHES "^luminite_finalgather")
        list(APPEND _gi_deps ${_luma_shader_src}/deferred_lighting_body.glsl ${_luma_shader_src}/lumenite_hit.glsl ${_luma_shader_src}/lumenite_gather.glsl)
    endif()
    add_custom_command(
        OUTPUT ${_luma_shader_out}/${shader}.spv
        COMMAND ${CMAKE_COMMAND} -E make_directory "${_shader_out_dir}"
        COMMAND ${Vulkan_GLSLC_EXECUTABLE} --target-env=vulkan1.3
                -I ${_luma_shader_src}
                -I ${_luma_shader_src}/lumex
                -I ${_luma_shader_src}/fluid
                ${_luma_shader_src}/${shader}
                -o ${_luma_shader_out}/${shader}.spv
        DEPENDS ${_luma_shader_src}/${shader} ${_gi_deps}
                ${_luma_shader_src}/sky_atmosphere.glsl
                ${_luma_shader_src}/skylight_common.glsl
                ${_luma_shader_src}/lighting_common.glsl
                ${_luma_shader_src}/cluster_lookup.glsl
                ${_luma_shader_src}/light_shapes.glsl
                ${_luma_shader_src}/lumex/ParticleCommon.glsl
                ${_luma_shader_src}/lumex/ParticleSpriteMaterial.glsl
                ${_luma_shader_src}/fluid/FluidCommon.glsl
                ${_luma_shader_src}/waterscape/WaterscapeOptics.glsl
                ${_luma_shader_src}/ocean/OceanCommon.glsl
                ${_luma_shader_src}/waterscape/ShallowWaterCommon.glsl
                ${_luma_shader_src}/waterscape/ShallowWaterDraw.glsl
                ${_luma_shader_src}/waterscape/WaterSurfaceCommon.glsl
        COMMENT "glslc ${shader}"
        VERBATIM)
    list(APPEND _luma_spv_outputs ${_luma_shader_out}/${shader}.spv)
endforeach()

# Compile NVIDIA RTXGI-DDGI HLSL compute shaders to SPIR-V using Vulkan SDK dxc.
find_program(Vulkan_DXC_EXECUTABLE NAMES dxc HINTS "$ENV{VULKAN_SDK}/Bin" "${Vulkan_ROOT}/Bin" "D:/VulkanSDK/1.4.341.1/Bin")
if(Vulkan_DXC_EXECUTABLE AND EXISTS "${PROJECT_SOURCE_DIR}/ThirdParty/RTXGI-DDGI/rtxgi-sdk/shaders/ddgi")
    set(_rtxgi_shader_src "${PROJECT_SOURCE_DIR}/ThirdParty/RTXGI-DDGI/rtxgi-sdk/shaders/ddgi")
    set(_rtxgi_shader_out "${_luma_shader_out}/rtxgi")
    file(MAKE_DIRECTORY "${_rtxgi_shader_out}")
    set(_rtxgi_common_defs
        -spirv -fspv-target-env=vulkan1.2 -T cs_6_6
        -D__spirv__
        -DHLSL
        -DRTXGI_COORDINATE_SYSTEM=2
        -DRTXGI_DDGI_RESOURCE_MANAGEMENT=1
        -DRTXGI_DDGI_SHADER_REFLECTION=0
        -DRTXGI_DDGI_BINDLESS_RESOURCES=0
        -DRTXGI_DDGI_BLEND_SCROLL_SHARED_MEMORY=0
        -DRTXGI_PUSH_CONSTS_TYPE=1
        -DVOLUME_CONSTS_REGISTER=0 -DVOLUME_CONSTS_SPACE=0
        -DRAY_DATA_REGISTER=1 -DRAY_DATA_SPACE=0
        -DOUTPUT_SPACE=0
        -DPROBE_DATA_REGISTER=4 -DPROBE_DATA_SPACE=0
        -DPROBE_VARIABILITY_REGISTER=5 -DPROBE_VARIABILITY_SPACE=0
        -DPROBE_VARIABILITY_AVERAGE_REGISTER=6
        -DRTXGI_DDGI_DEBUG_PROBE_INDEXING=0
        -DRTXGI_DDGI_DEBUG_OCTAHEDRAL_INDEXING=0
        -DRTXGI_DDGI_DEBUG_BORDER_COPY_INDEXING=0
        -I "${PROJECT_SOURCE_DIR}/ThirdParty/RTXGI-DDGI/rtxgi-sdk/shaders"
        -I "${_rtxgi_shader_src}" -I "${_rtxgi_shader_src}/include"
    )
    function(luma_compile_rtxgi_shader out_name src_file entry)
        set(_out "${_rtxgi_shader_out}/${out_name}")
        # DXC infers rgba32f from the SDK's float4 UAVs. Specialize the
        # bound declarations to the formats actually allocated by Lumenite.
        set(_src "${_rtxgi_shader_src}/${src_file}")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_src}")
        file(READ "${_src}" _hlsl)
        set(_output_format rgba16f)
        if(out_name MATCHES "BlendingDistance")
            set(_output_format rg32f)
        endif()
        foreach(_pair "Output:${_output_format}" "ProbeData:rgba16f" "ProbeVariability:r16f" "ProbeVariabilityAverage:rg32f")
            string(REPLACE ":" ";" _parts "${_pair}")
            list(GET _parts 0 _name)
            list(GET _parts 1 _format)
            string(REPLACE "RWTexture2DArray<float4> ${_name} " "[[vk::image_format(\"${_format}\")]] RWTexture2DArray<float4> ${_name} " _hlsl "${_hlsl}")
        endforeach()
        set(_typed "${_rtxgi_shader_out}/${out_name}.hlsl")
        file(GENERATE OUTPUT "${_typed}" CONTENT "${_hlsl}")
        add_custom_command(
            OUTPUT "${_out}"
            COMMAND ${CMAKE_COMMAND} -E make_directory "${_rtxgi_shader_out}"
            COMMAND "${Vulkan_DXC_EXECUTABLE}" ${_rtxgi_common_defs} ${ARGN}
                    -E "${entry}" "${_typed}" -Fo "${_out}"
            DEPENDS "${_typed}" "${_rtxgi_shader_src}/${src_file}"
            COMMENT "dxc rtxgi/${out_name}"
            VERBATIM)
        list(APPEND _luma_spv_outputs "${_out}")
        set(_luma_spv_outputs "${_luma_spv_outputs}" PARENT_SCOPE)
    endfunction()

    luma_compile_rtxgi_shader("ProbeBlendingIrradiance.comp.spv" "ProbeBlendingCS.hlsl" "DDGIProbeBlendingCS"
        -DRTXGI_DDGI_BLEND_RADIANCE=1 -DOUTPUT_REGISTER=2
        -DRTXGI_DDGI_PROBE_NUM_TEXELS=8 -DRTXGI_DDGI_PROBE_NUM_INTERIOR_TEXELS=6
        -DRTXGI_DDGI_BLEND_SHARED_MEMORY=0)
    luma_compile_rtxgi_shader("ProbeBlendingDistance.comp.spv" "ProbeBlendingCS.hlsl" "DDGIProbeBlendingCS"
        -DRTXGI_DDGI_BLEND_RADIANCE=0 -DOUTPUT_REGISTER=3
        -DRTXGI_DDGI_PROBE_NUM_TEXELS=16 -DRTXGI_DDGI_PROBE_NUM_INTERIOR_TEXELS=14
        -DRTXGI_DDGI_BLEND_SHARED_MEMORY=0)
    luma_compile_rtxgi_shader("ProbeRelocationUpdate.comp.spv" "ProbeRelocationCS.hlsl" "DDGIProbeRelocationCS"
        -DOUTPUT_REGISTER=2)
    luma_compile_rtxgi_shader("ProbeRelocationReset.comp.spv" "ProbeRelocationCS.hlsl" "DDGIProbeRelocationResetCS"
        -DOUTPUT_REGISTER=2)
    luma_compile_rtxgi_shader("ProbeClassificationUpdate.comp.spv" "ProbeClassificationCS.hlsl" "DDGIProbeClassificationCS"
        -DOUTPUT_REGISTER=2)
    luma_compile_rtxgi_shader("ProbeClassificationReset.comp.spv" "ProbeClassificationCS.hlsl" "DDGIProbeClassificationResetCS"
        -DOUTPUT_REGISTER=2)
    luma_compile_rtxgi_shader("Reduction.comp.spv" "ReductionCS.hlsl" "DDGIReductionCS"
        -DOUTPUT_REGISTER=2 -DRTXGI_DDGI_PROBE_NUM_INTERIOR_TEXELS=6 -DRTXGI_DDGI_WAVE_LANE_COUNT=32)
    luma_compile_rtxgi_shader("ExtraReduction.comp.spv" "ReductionCS.hlsl" "DDGIExtraReductionCS"
        -DOUTPUT_REGISTER=2 -DRTXGI_DDGI_PROBE_NUM_INTERIOR_TEXELS=6 -DRTXGI_DDGI_WAVE_LANE_COUNT=32)
endif()

add_custom_target(LumaShaders DEPENDS ${_luma_spv_outputs})
add_dependencies(LumaRenderVulkan LumaShaders)

target_include_directories(LumaRenderVulkan
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src
            ${PROJECT_SOURCE_DIR}/ThirdParty/stb
            ${PROJECT_SOURCE_DIR}/Engine/Rendering/Renderer/include)

target_link_libraries(LumaRenderVulkan
    PUBLIC Luma::Core Luma::RHI Luma::Platform Luma::Profiling
    PRIVATE Vulkan::Vulkan Luma::Math Luma::Mesh Luma::Asset
            $<$<TARGET_EXISTS:RTXGI-VK>:RTXGI-VK>
            $<$<TARGET_EXISTS:NRD>:NRD>
            $<$<TARGET_EXISTS:Rtxdi>:Rtxdi>)

# Luminite RT SDKs (NRD denoiser + RTXDI ReSTIR): headers for the per-pixel RT
# passes. Linked via the generator expressions above; targets are defined after
# this module in the root CMake, so include dirs are resolved by path, not target.
if(LUMA_ENABLE_RT_SDKS AND EXISTS ${PROJECT_SOURCE_DIR}/ThirdParty/NRD/Include/NRD.h)
    target_include_directories(LumaRenderVulkan PRIVATE
        ${PROJECT_SOURCE_DIR}/ThirdParty/NRD/Include
        ${PROJECT_SOURCE_DIR}/ThirdParty/NRD/Integration)
    # NRD.h: without NRD_STATIC_LIBRARY, NRD_API becomes extern "C"; the static
    # lib was built with it defined (C++-mangled), so consumers must match.
    target_compile_definitions(LumaRenderVulkan PRIVATE LUMA_WITH_NRD=1 NRD_STATIC_LIBRARY)
endif()
if(EXISTS ${PROJECT_SOURCE_DIR}/ThirdParty/RTXDI/Libraries/Rtxdi/Include/Rtxdi/RtxdiParameters.h)
    target_include_directories(LumaRenderVulkan PRIVATE
        ${PROJECT_SOURCE_DIR}/ThirdParty/RTXDI/Libraries/Rtxdi/Include)
    target_compile_definitions(LumaRenderVulkan PRIVATE LUMA_WITH_RTXDI=1)
endif()

# Let the engine locate the SDK's validation layer even when it isn't registered
# with the loader (common on machines without VULKAN_SDK set globally).
if(DEFINED ENV{VULKAN_SDK})
    set(_luma_vk_layer_dir "$ENV{VULKAN_SDK}/Bin")
elseif(Vulkan_ROOT)
    set(_luma_vk_layer_dir "${Vulkan_ROOT}/Bin")
endif()
if(_luma_vk_layer_dir)
    # VULKAN_SDK is usually a Windows path (D:\VulkanSDK\...): normalise to
    # forward slashes so it is a valid C++ string literal.
    file(TO_CMAKE_PATH "${_luma_vk_layer_dir}" _luma_vk_layer_dir)
    target_compile_definitions(LumaRenderVulkan PRIVATE
        LUMA_VULKAN_LAYER_PATH="${_luma_vk_layer_dir}")
endif()

# Engine content (sky HDR, default textures) in this checkout.
file(TO_CMAKE_PATH "${PROJECT_SOURCE_DIR}/Content" _luma_content_dir)
target_compile_definitions(LumaRenderVulkan PRIVATE
    LUMA_SHADER_DIR="${_luma_shader_out}"
    LUMA_CONTENT_DIR="${_luma_content_dir}")

set_target_properties(LumaRenderVulkan PROPERTIES FOLDER "Engine")
