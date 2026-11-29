#include "Luma/Scene/AnimationGraph.h"

#include "AnimationNodeRegistration.h"

#include <algorithm>

namespace Luma {
bool AnimationNodeRegistry::Register(AnimationNodeDefinition definition, std::string* error) {
    if (definition.type.empty() || definition.displayName.empty()) {
        if (error) *error = "Animation node type and display name are required";
        return false;
    }
    if (Find(definition.type) != nullptr) {
        if (error) *error = "Animation node type is already registered: " + definition.type;
        return false;
    }
    auto validPins = [](const std::vector<AnimationGraphPinDefinition>& pins) {
        for (usize i = 0; i < pins.size(); ++i) {
            if (pins[i].name.empty()) return false;
            for (usize j = 0; j < i; ++j)
                if (pins[i].name == pins[j].name) return false;
        }
        return true;
    };
    if (!validPins(definition.inputs) || !validPins(definition.outputs)) {
        if (error) *error = "Animation node pin names must be non-empty and unique per direction";
        return false;
    }
    for (usize i = 0; i < definition.properties.size(); ++i) {
        const auto& property = definition.properties[i];
        if (property.name.empty()) {
            if (error) *error = "Animation node property names must be non-empty";
            return false;
        }
        for (usize j = 0; j < i; ++j) {
            if (definition.properties[j].name == property.name) {
                if (error) *error = "Animation node property names must be unique: " + property.name;
                return false;
            }
        }
        const bool typeMatches =
            (property.type == AnimationGraphPropertyType::Boolean && property.defaultValue.IsBool()) ||
            (property.type == AnimationGraphPropertyType::Integer && property.defaultValue.IsInt()) ||
            (property.type == AnimationGraphPropertyType::Float && property.defaultValue.IsFloat()) ||
            (property.type == AnimationGraphPropertyType::String && property.defaultValue.IsString());
        if (!typeMatches) {
            if (error) *error = "Animation node property default has the wrong type: " + property.name;
            return false;
        }
    }
    m_definitions.push_back(std::move(definition));
    return true;
}

const AnimationNodeDefinition* AnimationNodeRegistry::Find(std::string_view type) const noexcept {
    const auto found = std::find_if(m_definitions.begin(), m_definitions.end(),
                                    [type](const auto& definition) {
                                        return definition.type == type;
                                    });
    return found == m_definitions.end() ? nullptr : &*found;
}

AnimationNodeRegistry& BuiltinAnimationNodeRegistry() {
    static AnimationNodeRegistry registry = [] {
        AnimationNodeRegistry result;
        RegisterAnimationPlaybackNodes(result);
        RegisterAnimationBlendingNodes(result);
        RegisterAnimationStateMachineNodes(result);
        RegisterAnimationParameterNodes(result);
        RegisterAnimationOutputNodes(result);
        return result;
    }();
    return registry;
}
}  // namespace Luma
