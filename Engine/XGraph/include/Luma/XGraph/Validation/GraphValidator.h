#pragma once

#include "Luma/XGraph/Core/XGraphDiagnostics.h"
#include "Luma/XGraph/Core/XGraphRegistry.h"
#include "Luma/XGraph/Graph/XGraph.h"

namespace Luma::XGraph {

class GraphValidator {
public:
    static bool Validate(const Graph& graph, const NodeRegistry& registry, DiagnosticLog& outDiagnostics);
};

}  // namespace Luma::XGraph
