# LumaImport: headless asset import CLI (editor-free source -> .lasset).
add_executable(LumaImport main.cpp)
target_link_libraries(LumaImport PRIVATE
    Luma::AssetImport Luma::Material Luma::Asset Luma::Core)
set_target_properties(LumaImport PROPERTIES FOLDER "Tools")
