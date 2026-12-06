# Luma::ProjectSettings - backend-agnostic per-project settings data models
# (physics, audio, time, input, tags & layers, navigation, general/identity),
# each serialized to a section of a Config/*.json file. Shared by the editor's
# Project Settings window and by the runtime, which reads the same files.

add_library(LumaProjectSettings STATIC
    src/GeneralSettings.cpp
    src/PhysicsSettings.cpp
    src/AudioSettings.cpp
    src/TimeSettings.cpp
    src/LayerSettings.cpp
    src/NavigationSettings.cpp
    src/InputSettings.cpp
    src/PackagingSettings.cpp)

add_library(Luma::ProjectSettings ALIAS LumaProjectSettings)

target_include_directories(LumaProjectSettings
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

target_link_libraries(LumaProjectSettings
    PUBLIC Luma::Core Luma::Math Luma::Serialization)

set_target_properties(LumaProjectSettings PROPERTIES FOLDER "Engine")
