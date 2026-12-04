#pragma once

#include <string>

#include "Luma/XGraph/Core/XGraphDiagnostics.h"
#include "Luma/XGraph/Core/XGraphTypes.h"

namespace Luma::XGraph {

class Graph;

struct ConnectionCheckResult {
    bool allowed = false;
    bool replaceExisting = false;
    bool requiresAutoConversion = false;
    std::string reason;
    std::string expectedType;
    std::string actualType;
};

class ConnectionValidator {
public:
    static ConnectionCheckResult CanConnect(const Graph& graph, PinId pinA, PinId pinB);
    static bool WouldCreatePureCycle(const Graph& graph, NodeId producerNode, NodeId consumerNode);
};

}  // namespace Luma::XGraph
