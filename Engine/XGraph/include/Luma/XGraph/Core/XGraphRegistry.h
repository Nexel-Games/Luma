#pragma once

#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "Luma/Core/Registration.h"
#include "Luma/XGraph/Core/XGraphDiagnostics.h"
#include "Luma/XGraph/Core/XGraphNode.h"
#include "Luma/XGraph/Runtime/ExecutionContext.h"

namespace Luma::XGraph {

struct NodeCoverageSummary {
    usize totalExpected = 0;
    usize totalRegistered = 0;
    usize totalEditorReady = 0;
    usize totalRuntimeBound = 0;
    usize totalVerified = 0;
    usize totalApiPending = 0;
    usize totalDeprecated = 0;
    std::vector<std::string> missingDependencies;
    std::vector<std::string> missingIcons;
};

class NodeRegistry {
public:
    NodeRegistry();

    bool RegisterNodeDefinition(NodeDefinition def, std::string owner = "XGraph",
                                std::string* outError = nullptr);
    RegistrationToken RegisterNodeScoped(NodeDefinition def, std::string owner,
                                         std::string* outError = nullptr);
    bool UnregisterNodeDefinition(std::string_view nodeTypeId);

    const NodeDefinition* FindNodeDefinition(std::string_view nodeTypeId) const;
    bool IsNodeRegistered(std::string_view nodeTypeId) const;

    std::vector<const NodeDefinition*> GetNodeDefinitions() const;
    std::vector<const NodeDefinition*> GetNodesByCategory(std::string_view category) const;
    std::vector<const NodeDefinition*> GetNodesForGraphContext(GraphContextKind ctx) const;
    std::vector<const NodeDefinition*> SearchNodes(std::string_view query,
                                                   GraphContextKind ctx = GraphContextKind::All) const;
    std::vector<std::string> Categories() const;

    // Associates a runtime execution handler with a registered nodeTypeId (and updates status).
    bool RegisterRuntimeBinding(std::string_view nodeTypeId, NodeExecuteFn fn,
                                ImplementationStatus status = ImplementationStatus::RuntimeBound);
    const NodeExecuteFn* FindRuntimeBinding(std::string_view nodeTypeId) const;

    // Validates all registered definitions (pins, types, duplicates, icons, bindings).
    void ValidateRegistry(DiagnosticLog& outDiagnostics) const;
    NodeCoverageSummary ComputeCoverageSummary() const;

    usize Size() const noexcept { return m_order.size(); }

    // Process-wide XGraph node registry, auto-populated with all built-in & catalog nodes.
    static NodeRegistry& Default();

private:
    std::unordered_map<std::string, NodeDefinition> m_definitions;
    std::unordered_map<std::string, NodeExecuteFn> m_bindings;
    std::vector<std::string> m_order;
    std::shared_ptr<void> m_alive;
};

}  // namespace Luma::XGraph
