#include "Luma/XGraph/Core/XGraphNodeFactory.h"

#include "Luma/XGraph/Graph/XGraph.h"
#include "Luma/XGraph/Types/TypeRegistry.h"

namespace Luma::XGraph {

namespace {
PinInstance InstantiatePin(const PinDefinition& def, PinId assignedId) {
    PinInstance p;
    p.pinId = assignedId;
    p.definitionId = def.id;
    p.name = def.name;
    p.displayName = def.displayName;
    p.tooltip = def.tooltip;
    p.direction = def.direction;
    p.classification = def.classification;
    p.typeId = def.typeId;
    p.containerKind = def.containerKind;
    p.keyTypeId = def.keyTypeId;
    p.genericParam = def.genericParam;
    p.constraintGroup = def.constraintGroup;
    p.defaultValue = def.defaultValue;
    p.isExec = def.isExec;
    p.isConst = def.isConst;
    p.isReference = def.isReference;
    p.isOptional = def.isOptional;
    p.isAdvanced = def.isAdvanced;
    p.isHidden = def.isHidden;
    p.isDynamic = def.isDynamic;
    p.allowMultipleLinks = def.allowMultipleLinks;
    return p;
}
}  // namespace

std::unique_ptr<NodeInstance> NodeFactory::CreateNode(const NodeRegistry& registry,
                                                      std::string_view nodeTypeId,
                                                      GraphId ownerGraphId,
                                                      NodeId assignedNodeId,
                                                      PinId& nextPinId,
                                                      Math::Vec2 position,
                                                      DiagnosticLog* diagnostics) {
    auto node = std::make_unique<NodeInstance>();
    node->nodeId = assignedNodeId;
    node->nodeTypeId = std::string(nodeTypeId);
    node->ownerGraphId = ownerGraphId;
    node->position = position;

    const NodeDefinition* def = registry.FindNodeDefinition(nodeTypeId);
    if (!def) {
        node->isUnresolved = true;
        node->displayTitle = std::string(nodeTypeId);
        node->validationErrors.push_back("Unregistered node type: " + std::string(nodeTypeId));
        if (diagnostics) {
            diagnostics->Warning("XG_UNRESOLVED_NODE",
                                 "Node type '" + std::string(nodeTypeId) + "' is not registered.",
                                 "Preserved as unresolved placeholder.", ownerGraphId, assignedNodeId);
        }
        return node;
    }

    node->displayTitle = def->displayName;
    node->schemaVersion = def->version;

    for (const auto& pdef : def->inputPins) {
        if (pdef.isVariadic) {
            // Variadic inputs start with 2 default pins (e.g. Option 0, Option 1)
            for (int i = 0; i < 2; ++i) {
                auto inst = InstantiatePin(pdef, nextPinId++);
                inst.definitionId = pdef.id + "_" + std::to_string(i);
                inst.name = pdef.name + " " + std::to_string(i);
                inst.displayName = inst.name;
                inst.isDynamic = true;
                node->inputs.push_back(std::move(inst));
            }
        } else {
            node->inputs.push_back(InstantiatePin(pdef, nextPinId++));
        }
    }

    for (const auto& pdef : def->outputPins) {
        if (pdef.isVariadic) {
            // Variadic outputs (e.g. Sequence Then 0 / Then 1) start with 2 default pins
            for (int i = 0; i < 2; ++i) {
                auto inst = InstantiatePin(pdef, nextPinId++);
                inst.definitionId = pdef.id + "_" + std::to_string(i);
                inst.name = pdef.name + " " + std::to_string(i);
                inst.displayName = inst.name;
                inst.isDynamic = true;
                node->outputs.push_back(std::move(inst));
            }
        } else {
            node->outputs.push_back(InstantiatePin(pdef, nextPinId++));
        }
    }

    for (const auto& prop : def->properties) {
        node->properties[prop.id] = prop.defaultValue;
    }

    return node;
}

std::unique_ptr<NodeInstance> NodeFactory::DuplicateNode(const NodeInstance& source,
                                                         NodeId newNodeId,
                                                         PinId& nextPinId,
                                                         Math::Vec2 offset) {
    auto copy = std::make_unique<NodeInstance>(source);
    copy->nodeId = newNodeId;
    copy->position = {source.position.x + offset.x, source.position.y + offset.y};
    for (auto& p : copy->inputs) {
        p.pinId = nextPinId++;
        p.connectedLinkIds.clear();
        p.validationError.clear();
    }
    for (auto& p : copy->outputs) {
        p.pinId = nextPinId++;
        p.connectedLinkIds.clear();
        p.validationError.clear();
    }
    return copy;
}

PinId NodeFactory::AddDynamicPin(const NodeRegistry& registry, NodeInstance& node,
                                 PinDirection dir, PinId& nextPinId,
                                 std::string_view customName) {
    const NodeDefinition* def = registry.FindNodeDefinition(node.nodeTypeId);
    auto& list = (dir == PinDirection::Input) ? node.inputs : node.outputs;

    PinInstance p;
    p.pinId = nextPinId++;
    p.direction = dir;
    p.isDynamic = true;

    std::string prefix = def && !def->dynamicPinPrefix.empty() ? def->dynamicPinPrefix : "Pin";
    std::string baseName = customName.empty() ? (prefix + " " + std::to_string(list.size()))
                                              : std::string(customName);
    p.definitionId = "dyn_" + std::to_string(p.pinId);
    p.name = baseName;
    p.displayName = baseName;

    if (def && def->dynamicPinIsExec) {
        p.isExec = true;
        p.classification = PinClassification::Execution;
        p.typeId = "Exec";
        p.allowMultipleLinks = (dir == PinDirection::Input);
    } else {
        auto parsed = TypeRegistry::ParseTypeString(def ? def->dynamicPinTypeId : "T");
        p.typeId = parsed.baseTypeId;
        p.containerKind = parsed.containerKind;
        p.genericParam = parsed.genericParam;
        p.constraintGroup = parsed.genericParam;
        p.classification = p.genericParam.empty() ? PinClassification::Data : PinClassification::Wildcard;
        p.allowMultipleLinks = (dir == PinDirection::Output);
    }

    list.push_back(std::move(p));
    return list.back().pinId;
}

bool NodeFactory::RemoveDynamicPin(NodeInstance& node, PinId pinId) {
    auto eraseFrom = [&](std::vector<PinInstance>& list) -> bool {
        for (auto it = list.begin(); it != list.end(); ++it) {
            if (it->pinId == pinId && it->isDynamic) {
                list.erase(it);
                return true;
            }
        }
        return false;
    };
    return eraseFrom(node.inputs) || eraseFrom(node.outputs);
}

void NodeFactory::ResolveWildcardTypes(Graph& graph, NodeId nodeId) {
    NodeInstance* node = graph.FindNode(nodeId);
    if (!node) return;

    const auto& types = TypeRegistry::Default();
    node->resolvedGenericTypes.clear();

    auto inspectPin = [&](const PinInstance& p) {
        if (p.genericParam.empty() || p.connectedLinkIds.empty()) return;
        const Connection* link = graph.FindLink(p.connectedLinkIds.front());
        if (!link) return;
        PinId otherPinId = (p.direction == PinDirection::Input) ? link->fromPinId : link->toPinId;
        auto other = graph.FindPin(otherPinId);
        if (!other.pin) return;
        const std::string& otherType = other.pin->EffectiveTypeId();
        if (!types.IsWildcardType(otherType)) {
            node->resolvedGenericTypes[p.genericParam] = otherType;
        }
    };

    for (const auto& p : node->inputs) inspectPin(p);
    for (const auto& p : node->outputs) inspectPin(p);

    auto applyResolution = [&](std::vector<PinInstance>& list) {
        for (auto& p : list) {
            if (p.genericParam.empty()) continue;
            auto it = node->resolvedGenericTypes.find(p.genericParam);
            if (it != node->resolvedGenericTypes.end()) {
                p.resolvedTypeId = it->second;
            } else {
                p.resolvedTypeId.clear();
            }
        }
    };

    applyResolution(node->inputs);
    applyResolution(node->outputs);
}

}  // namespace Luma::XGraph
