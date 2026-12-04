# LandscapeMaterialGen - writes + verifies an auto landscape material (.lmat)
# from a JSON spec (same builder as the Landscape panel's Paint tab).
#   LandscapeMaterialGen <spec.json> <out.lmat>
add_executable(LandscapeMaterialGen main.cpp)
target_link_libraries(LandscapeMaterialGen PRIVATE
    Luma::Core Luma::Serialization Luma::Material Luma::MaterialGraph Luma::MaterialCompiler)
set_target_properties(LandscapeMaterialGen PROPERTIES FOLDER "Tools")
