# LumaPackage - command-line project cook/packaging tool.

add_executable(LumaPackage main.cpp)

target_link_libraries(LumaPackage
    PRIVATE Luma::Core Luma::Packaging Luma::Project Luma::Plugins Luma::Platform Luma::VFS)

set_target_properties(LumaPackage PROPERTIES
    OUTPUT_NAME "LumaPackage"
    FOLDER "Tools")
