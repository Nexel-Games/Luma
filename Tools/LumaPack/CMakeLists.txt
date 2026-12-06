# Command-line package staging tool.  Keeping the command outside the editor
# lets CI and build machines produce the exact same layout as the editor action.
add_executable(LumaPack main.cpp)
target_link_libraries(LumaPack PRIVATE Luma::Plugins)
set_target_properties(LumaPack PROPERTIES FOLDER "Tools")
