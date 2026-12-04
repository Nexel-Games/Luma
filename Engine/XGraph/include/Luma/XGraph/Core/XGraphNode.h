#pragma once

#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "Luma/Math/Math.h"
#include "Luma/Serialization/SerialValue.h"
#include "Luma/XGraph/Core/XGraphPin.h"
#include "Luma/XGraph/Core/XGraphTypes.h"

namespace Luma::XGraph {

struct PropertyDescriptor {
    std::string id;
    std::string displayName;
    std::string description;
    std::string category = "General";
    std::string typeId = "String";
    SerialValue defaultValue;
    SerialValue minValue;
    SerialValue maxValue;
    bool hasMin = false;
    bool hasMax = false;
    std::vector<std::string> enumOptions;
    bool readOnly = false;
    bool advanced = false;
    std::string unitLabel;
};

struct BreakpointMetadata {
    bool enabled = false;
    std::string condition;
};

struct NodeDefinition {
    std::string nodeTypeId;          // stable namespaced ID: "xg.flow_and_execution.branch"
    std::string displayName;
    std::string internalName;
    std::string category;
    std::string subcategory;
    std::string description;
    std::string tooltip;
    std::vector<std::string> keywords;
    std::string iconId;              // e.g. "xg/branch"
    ColorRGBA headerColor = ColorRGBA::RGB(60, 80, 110);
    NodeKind kind = NodeKind::Action;
    ExecutionPhase phase = ExecutionPhase::Core;
    GraphContextKind allowedContexts = GraphContextKind::AllGameplay;

    std::vector<PinDefinition> inputPins;
    std::vector<PinDefinition> outputPins;
    std::vector<PropertyDescriptor> properties;

    std::string executionBinding;    // e.g. "XGraph.Core.Flow.Branch" or "EngineAPI:Transform.SetPosition"
    std::vector<std::string> apiRequirements;
    std::vector<std::string> missingDependencies;

    bool isDeprecated = false;
    std::string replacementNodeId;
    i32 version = 1;
    ImplementationStatus availability = ImplementationStatus::EditorReady;
    ThreadPolicy threadPolicy = ThreadPolicy::MainThread;
    AuthorityPolicy authorityPolicy = AuthorityPolicy::Any;
    LatencyPolicy latencyPolicy = LatencyPolicy::Synchronous;

    bool supportsDynamicInputPins = false;
    bool supportsDynamicOutputPins = false;
    std::string dynamicPinPrefix = "Item";
    std::string dynamicPinTypeId = "T";
    bool dynamicPinIsExec = false;
};

struct NodeInstance {
    NodeId nodeId = kInvalidNodeId;
    std::string nodeTypeId;
    GraphId ownerGraphId = kInvalidGraphId;
    std::string displayTitle;
    std::string subtitle;
    Math::Vec2 position{0.0f, 0.0f};
    Math::Vec2 size{0.0f, 0.0f};

    std::vector<PinInstance> inputs;
    std::vector<PinInstance> outputs;
    std::unordered_map<std::string, SerialValue> properties;
    std::unordered_map<std::string, std::string> resolvedGenericTypes;

    bool enabled = true;
    bool compactMode = false;
    bool advancedPinsVisible = false;
    std::string comment;
    std::optional<BreakpointMetadata> breakpoint;
    i32 schemaVersion = 1;

    // Preserved data when a loaded graph references an unknown/unregistered nodeTypeId.
    bool isUnresolved = false;
    SerialValue unresolvedRawData;
    std::vector<std::string> validationErrors;

    PinInstance* FindInput(PinId id) noexcept;
    const PinInstance* FindInput(PinId id) const noexcept;
    PinInstance* FindOutput(PinId id) noexcept;
    const PinInstance* FindOutput(PinId id) const noexcept;
    PinInstance* FindPin(PinId id) noexcept;
    const PinInstance* FindPin(PinId id) const noexcept;
    PinInstance* FindPinByName(std::string_view name, PinDirection dir) noexcept;
    const PinInstance* FindPinByName(std::string_view name, PinDirection dir) const noexcept;

    const SerialValue* GetProperty(std::string_view id) const noexcept;
    void SetProperty(std::string id, SerialValue value);
};

}  // namespace Luma::XGraph
