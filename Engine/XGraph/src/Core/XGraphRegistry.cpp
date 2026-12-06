#include "Luma/XGraph/Core/XGraphRegistry.h"

#include <algorithm>
#include <cctype>
#include <unordered_set>

#include "Luma/XGraph/Nodes/BuiltinNodes.h"
#include "Luma/XGraph/Types/TypeRegistry.h"

namespace Luma::XGraph {

namespace {
std::string ToLower(std::string_view s) {
    std::string out(s);
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}
}  // namespace

NodeRegistry::NodeRegistry() : m_alive(std::make_shared<int>(0)) {}

bool NodeRegistry::RegisterNodeDefinition(NodeDefinition def, std::string /*owner*/,
                                          std::string* outError) {
    if (def.nodeTypeId.empty()) {
        if (outError) *outError = "NodeTypeId cannot be empty";
        return false;
    }
    if (m_definitions.contains(def.nodeTypeId)) {
        if (outError) *outError = "Duplicate nodeTypeId: " + def.nodeTypeId;
        return false;
    }
    std::string id = def.nodeTypeId;
    m_definitions.emplace(id, std::move(def));
    m_order.push_back(std::move(id));
    return true;
}

RegistrationToken NodeRegistry::RegisterNodeScoped(NodeDefinition def, std::string owner,
                                                   std::string* outError) {
    std::string id = def.nodeTypeId;
    if (!RegisterNodeDefinition(std::move(def), std::move(owner), outError)) {
        return {};
    }
    std::weak_ptr<void> weak = m_alive;
    return RegistrationToken(weak, [this, weak, id = std::move(id)]() {
        if (weak.expired()) return;
        UnregisterNodeDefinition(id);
    });
}

bool NodeRegistry::UnregisterNodeDefinition(std::string_view nodeTypeId) {
    auto it = m_definitions.find(std::string(nodeTypeId));
    if (it == m_definitions.end()) return false;
    m_definitions.erase(it);
    m_bindings.erase(std::string(nodeTypeId));
    std::erase(m_order, nodeTypeId);
    return true;
}

const NodeDefinition* NodeRegistry::FindNodeDefinition(std::string_view nodeTypeId) const {
    auto it = m_definitions.find(std::string(nodeTypeId));
    return it != m_definitions.end() ? &it->second : nullptr;
}

bool NodeRegistry::IsNodeRegistered(std::string_view nodeTypeId) const {
    return m_definitions.contains(std::string(nodeTypeId));
}

std::vector<const NodeDefinition*> NodeRegistry::GetNodeDefinitions() const {
    std::vector<const NodeDefinition*> out;
    out.reserve(m_order.size());
    for (const auto& id : m_order) {
        if (auto it = m_definitions.find(id); it != m_definitions.end()) {
            out.push_back(&it->second);
        }
    }
    return out;
}

std::vector<const NodeDefinition*> NodeRegistry::GetNodesByCategory(std::string_view category) const {
    std::vector<const NodeDefinition*> out;
    for (const auto& id : m_order) {
        auto it = m_definitions.find(id);
        if (it != m_definitions.end() && it->second.category == category) {
            out.push_back(&it->second);
        }
    }
    return out;
}

std::vector<const NodeDefinition*> NodeRegistry::GetNodesForGraphContext(GraphContextKind ctx) const {
    std::vector<const NodeDefinition*> out;
    for (const auto& id : m_order) {
        auto it = m_definitions.find(id);
        if (it != m_definitions.end() && HasContext(it->second.allowedContexts, ctx)) {
            out.push_back(&it->second);
        }
    }
    return out;
}

std::vector<const NodeDefinition*> NodeRegistry::SearchNodes(std::string_view query,
                                                             GraphContextKind ctx) const {
    std::string q = ToLower(query);
    std::vector<const NodeDefinition*> out;
    for (const auto& id : m_order) {
        auto it = m_definitions.find(id);
        if (it == m_definitions.end()) continue;
        const auto& def = it->second;
        if (!HasContext(def.allowedContexts, ctx)) continue;
        if (q.empty()) {
            out.push_back(&def);
            continue;
        }
        if (ToLower(def.displayName).find(q) != std::string::npos ||
            ToLower(def.nodeTypeId).find(q) != std::string::npos ||
            ToLower(def.category).find(q) != std::string::npos ||
            ToLower(def.description).find(q) != std::string::npos) {
            out.push_back(&def);
            continue;
        }
        for (const auto& kw : def.keywords) {
            if (ToLower(kw).find(q) != std::string::npos) {
                out.push_back(&def);
                break;
            }
        }
    }
    return out;
}

std::vector<std::string> NodeRegistry::Categories() const {
    std::vector<std::string> cats;
    std::unordered_set<std::string> seen;
    for (const auto& id : m_order) {
        auto it = m_definitions.find(id);
        if (it != m_definitions.end() && seen.insert(it->second.category).second) {
            cats.push_back(it->second.category);
        }
    }
    return cats;
}

bool NodeRegistry::RegisterRuntimeBinding(std::string_view nodeTypeId, NodeExecuteFn fn,
                                          ImplementationStatus status) {
    auto it = m_definitions.find(std::string(nodeTypeId));
    if (it == m_definitions.end()) return false;
    m_bindings[std::string(nodeTypeId)] = std::move(fn);
    it->second.availability = status;
    it->second.missingDependencies.clear();
    return true;
}

const NodeExecuteFn* NodeRegistry::FindRuntimeBinding(std::string_view nodeTypeId) const {
    auto it = m_bindings.find(std::string(nodeTypeId));
    return it != m_bindings.end() ? &it->second : nullptr;
}

void NodeRegistry::ValidateRegistry(DiagnosticLog& outDiagnostics) const {
    const auto& types = TypeRegistry::Default();
    for (const auto& id : m_order) {
        const auto& def = m_definitions.at(id);
        if (def.displayName.empty()) {
            outDiagnostics.Warning("XG_REG_EMPTY_NAME", "Node has empty displayName: " + def.nodeTypeId);
        }
        if (def.iconId.empty()) {
            outDiagnostics.Warning("XG_REG_MISSING_ICON", "Node has empty iconId: " + def.nodeTypeId);
        }
        std::unordered_set<std::string> pinIds;
        auto checkPins = [&](const std::vector<PinDefinition>& pins, const char* dirLabel) {
            for (const auto& p : pins) {
                if (p.id.empty()) {
                    outDiagnostics.Error("XG_REG_EMPTY_PIN_ID",
                                         def.nodeTypeId + " has empty " + dirLabel + " pin id");
                } else if (!pinIds.insert(std::string(dirLabel) + ":" + p.id).second) {
                    outDiagnostics.Error("XG_REG_DUP_PIN_ID",
                                         def.nodeTypeId + " has duplicate " + dirLabel + " pin id: " + p.id);
                }
                if (!p.isExec && !types.HasType(p.typeId)) {
                    outDiagnostics.Warning("XG_REG_UNKNOWN_TYPE",
                                           def.nodeTypeId + " pin '" + p.name + "' uses unregistered type '" + p.typeId + "'");
                }
            }
        };
        checkPins(def.inputPins, "in");
        checkPins(def.outputPins, "out");
    }
}

NodeCoverageSummary NodeRegistry::ComputeCoverageSummary() const {
    NodeCoverageSummary s;
    s.totalExpected = m_order.size();
    s.totalRegistered = m_order.size();
    std::unordered_set<std::string> deps;
    for (const auto& id : m_order) {
        const auto& def = m_definitions.at(id);
        switch (def.availability) {
            case ImplementationStatus::EditorReady:  ++s.totalEditorReady; break;
            case ImplementationStatus::RuntimeBound: ++s.totalRuntimeBound; break;
            case ImplementationStatus::Verified:     ++s.totalVerified; break;
            case ImplementationStatus::ApiPending:   ++s.totalApiPending; break;
            case ImplementationStatus::Deprecated:   ++s.totalDeprecated; break;
            default: break;
        }
        for (const auto& d : def.missingDependencies) {
            deps.insert(d);
        }
    }
    s.missingDependencies.assign(deps.begin(), deps.end());
    std::sort(s.missingDependencies.begin(), s.missingDependencies.end());
    return s;
}

NodeRegistry& NodeRegistry::Default() {
    static NodeRegistry instance = []() {
        NodeRegistry reg;
        RegisterBuiltinNodeCatalog(reg);
        RegisterCoreExecutionBindings(reg);
        RegisterCoreExtendedBindings(reg);
        RegisterMathContainerBindings(reg);
        RegisterMathContainerExtendedBindings(reg);
        RegisterGameplayBindings(reg);
        RegisterThirdPersonBindings(reg);
        RegisterWaterscapeBindings(reg);
        RegisterFrameworkBindings(reg);
        RegisterTransformBindings(reg);
        RegisterRandomNoiseBindings(reg);
        RegisterTextFormatBindings(reg);
        RegisterContainerBindings(reg);
        RegisterDebugDrawBindings(reg);
        RegisterStateMachineBindings(reg);
        RegisterTimerBindings(reg);
        RegisterSceneExtBindings(reg);
        RegisterNavigationBindings(reg);
        RegisterLumeniteBindings(reg);
        RegisterLumeXBindings(reg);
        RegisterEngineApiBindings(reg);
        return reg;
    }();
    return instance;
}

}  // namespace Luma::XGraph
