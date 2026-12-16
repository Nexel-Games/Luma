# Luma::Audio — decode, waveform peaks, one-shot preview, and the runtime audio
# engine (mixer bus graph, spatialized voice pool, metering) + mixer asset.

luma_require_miniaudio()

add_library(LumaAudio ${LUMA_LIBRARY_TYPE}
    src/AudioDecode.cpp
    src/AudioPreview.cpp
    src/AudioBus.cpp
    src/AudioEffect.cpp
    src/Dsp/EffectDsp.cpp
    src/Spatial.cpp
    src/AudioMixer.cpp
    src/AudioEngine.cpp)

add_library(Luma::Audio ALIAS LumaAudio)

target_include_directories(LumaAudio
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

target_link_libraries(LumaAudio
    PUBLIC Luma::Core Luma::Math Luma::Serialization
    PRIVATE luma_miniaudio)

set_target_properties(LumaAudio PROPERTIES FOLDER "Engine")

# Luma::AudioEngine — integration layer that bridges the runtime audio engine to
# the Scene (the Audio scene system that drives sources/listener in play mode)
# and the agent-facing command API (UI-independent audio authoring, the single
# surface the editor UI, scene system, and future Python/MCP binding call). Kept
# separate so Luma::Audio itself never depends on Scene/Asset (modular
# boundaries), mirroring the Luma::Input / Luma::InputEngine split.
add_library(LumaAudioEngine ${LUMA_LIBRARY_TYPE}
    src/AudioSceneSystem.cpp
    src/AudioApi.cpp)

add_library(Luma::AudioEngine ALIAS LumaAudioEngine)

target_include_directories(LumaAudioEngine
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

target_link_libraries(LumaAudioEngine
    PUBLIC Luma::Audio Luma::Scene Luma::Asset)

set_target_properties(LumaAudioEngine PROPERTIES FOLDER "Engine")
