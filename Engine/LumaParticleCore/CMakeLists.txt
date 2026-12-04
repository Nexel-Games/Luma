# Luma::ParticleCore - Reusable CPU/GPU Particle Infrastructure
# Shared foundation for LumeX VFX and future particle fluid simulation.

add_library(LumaParticleCore ${LUMA_LIBRARY_TYPE}
    src/ParticleCore.cpp
)

add_library(Luma::ParticleCore ALIAS LumaParticleCore)

target_include_directories(LumaParticleCore
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

target_link_libraries(LumaParticleCore
    PUBLIC
        Luma::Core
        Luma::Math)

set_target_properties(LumaParticleCore PROPERTIES FOLDER "Engine")
