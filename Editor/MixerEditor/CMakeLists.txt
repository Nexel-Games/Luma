# Luma::MixerEditor — the native Audio Mixer editor (channel strips with dB
# faders, pan, mute/solo, VU meters, and bus routing). Edits a .lmix asset
# entirely through the Luma::Audio::Api command surface.

add_library(LumaMixerEditor ${LUMA_LIBRARY_TYPE}
    src/MixerEditor.cpp)

add_library(Luma::MixerEditor ALIAS LumaMixerEditor)

target_include_directories(LumaMixerEditor PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(LumaMixerEditor PUBLIC Luma::Core Luma::Slate Luma::AudioEngine)
set_target_properties(LumaMixerEditor PROPERTIES FOLDER "Editor")
