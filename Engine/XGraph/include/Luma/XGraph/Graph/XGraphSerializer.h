#pragma once

#include <string>
#include <string_view>

#include "Luma/Serialization/SerialValue.h"
#include "Luma/XGraph/Core/XGraphDiagnostics.h"
#include "Luma/XGraph/Core/XGraphRegistry.h"
#include "Luma/XGraph/Graph/XGraph.h"

namespace Luma::XGraph {

class GraphSerializer {
public:
    static SerialValue ToSerial(const Graph& graph);
    static bool FromSerial(const SerialValue& root, const NodeRegistry& registry,
                           Graph& outGraph, DiagnosticLog* diagnostics = nullptr);

    static std::string ToJson(const Graph& graph, bool pretty = true);
    static bool FromJson(std::string_view jsonText, const NodeRegistry& registry,
                         Graph& outGraph, DiagnosticLog* diagnostics = nullptr);

    static bool SaveToFile(const Graph& graph, std::string_view path, std::string* outError = nullptr);
    static bool LoadFromFile(std::string_view path, const NodeRegistry& registry,
                             Graph& outGraph, DiagnosticLog* diagnostics = nullptr);
};

}  // namespace Luma::XGraph
