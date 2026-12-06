#pragma once
#include <filesystem>
#include <fstream>
#include <sstream>
#include "Luma/Material/GraphAssets.h"
#include "Luma/Scene/AnimationBlueprintDocument.h"
namespace Luma::LABGEditorDetail {
inline MaterialGraph::Graph ReadGraph(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return {};
    std::ostringstream text;
    text << in.rdbuf();
    MaterialGraph::Graph graph;
    if (!Material::GraphFromJsonText(text.str(), graph, nullptr)) return {};
    return graph;
}
inline AnimationBlueprintDocument ReadDocument(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return {};
    std::ostringstream text;
    text << in.rdbuf();
    AnimationBlueprintDocument document;
    if (!AnimationBlueprintDocument::FromJsonText(text.str(), document, nullptr)) return {};
    return document;
}
}
