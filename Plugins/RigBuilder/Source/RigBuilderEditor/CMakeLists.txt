luma_add_module(RigBuilderEditor
    PLUGIN RigBuilder
    TYPE Editor
    SOURCES Private/RigBuilderEditorModule.cpp
    DEPENDS Luma::Plugins Luma::EditorFramework Luma::Slate Luma::Scene Luma::Rig)

add_library(Luma::RigBuilderEditor ALIAS RigBuilderEditor)
if(TARGET RigBuilderEditorDll)
    add_library(Luma::RigBuilderEditorDll ALIAS RigBuilderEditorDll)
endif()
