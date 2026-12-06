#pragma once

#include <string>
#include <vector>

#include "Luma/Serialization/SerialValue.h"
#include "Luma/XGraph/Core/XGraphTypes.h"

namespace Luma::XGraph {

struct PinDefinition {
    std::string id;                // stable within node definition (e.g. "in", "condition")
    std::string name;              // internal name
    std::string displayName;       // UI label
    std::string tooltip;
    PinDirection direction = PinDirection::Input;
    PinClassification classification = PinClassification::Data;
    std::string typeId = "Any";    // base type ID (e.g. "Bool", "Float", "ActorRef", "T")
    ContainerKind containerKind = ContainerKind::None;
    std::string keyTypeId;         // for Map<K,V>
    std::string genericParam;      // "T", "K", "V", "U", or empty
    TypeConstraint typeConstraint = TypeConstraint::None;
    std::string constraintGroup;   // pins sharing a group resolve together
    SerialValue defaultValue;      // default literal value
    bool isExec = false;
    bool isConst = false;
    bool isReference = false;
    bool isOptional = false;
    bool isAdvanced = false;
    bool isHidden = false;
    bool isDynamic = false;
    bool isVariadic = false;       // e.g. Then[N], Options:T[N]
    bool allowMultipleLinks = false;
    u32 displayOrder = 0;
    i32 schemaVersion = 1;
};

struct PinInstance {
    PinId pinId = kInvalidPinId;
    std::string definitionId;      // links back to PinDefinition::id
    std::string name;
    std::string displayName;
    std::string tooltip;
    PinDirection direction = PinDirection::Input;
    PinClassification classification = PinClassification::Data;
    std::string typeId = "Any";
    std::string resolvedTypeId;    // non-empty when wildcard/generic is resolved
    ContainerKind containerKind = ContainerKind::None;
    ContainerKind resolvedContainerKind = ContainerKind::None;
    std::string keyTypeId;
    std::string genericParam;
    std::string constraintGroup;
    SerialValue defaultValue;
    bool isExec = false;
    bool isConst = false;
    bool isReference = false;
    bool isOptional = false;
    bool isAdvanced = false;
    bool isHidden = false;
    bool isDynamic = false;
    bool allowMultipleLinks = false;
    std::vector<LinkId> connectedLinkIds;
    std::string validationError;

    // Effective type after wildcard resolution.
    const std::string& EffectiveTypeId() const noexcept {
        return !resolvedTypeId.empty() ? resolvedTypeId : typeId;
    }
    ContainerKind EffectiveContainerKind() const noexcept {
        return resolvedContainerKind != ContainerKind::None ? resolvedContainerKind : containerKind;
    }
    bool IsConnected() const noexcept { return !connectedLinkIds.empty(); }
};

}  // namespace Luma::XGraph
