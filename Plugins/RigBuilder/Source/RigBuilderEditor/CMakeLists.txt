luma_add_module(RigBuilderEditor
    PLUGIN RigBuilder
    TYPE Editor
    SOURCES Private/RigBuilderEditorModule.cpp
    DEPENDS Luma::Plugins Luma::EditorFramework)

add_library(Luma::RigBuilderEditor ALIAS RigBuilderEditor)
if(TARGET RigBuilderEditorDll)
    add_library(Luma::RigBuilderEditorDll ALIAS RigBuilderEditorDll)
endif()
