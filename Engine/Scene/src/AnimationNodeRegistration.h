#pragma once
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>
#include "Luma/MaterialGraph/Graph.h"
#include "Luma/Scene/AnimationGraph.h"
namespace Luma {
inline AnimationNodeDefinition MakeAnimationNode(
    std::string type, std::string displayName, std::string category, std::string description,
    std::vector<std::string> keywords, std::vector<AnimationGraphPinDefinition> inputs,
    std::vector<AnimationGraphPinDefinition> outputs,
    std::vector<AnimationNodePropertyDefinition> properties = {}) {
    AnimationNodeDefinition definition;
    definition.type = std::move(type);
    definition.displayName = std::move(displayName);
    definition.category = std::move(category);
    definition.description = std::move(description);
    definition.keywords = std::move(keywords);
    definition.inputs = std::move(inputs);
    definition.outputs = std::move(outputs);
    definition.properties = std::move(properties);
    definition.iconReference = "labg." + definition.type;
    definition.runtimeImplemented = true;
    return definition;
}
inline AnimationNodePropertyDefinition AnimationNodeProperty(
    std::string name, AnimationGraphPropertyType type, MaterialGraph::PropertyValue defaultValue,
    bool required = false) {
    return {std::move(name), type, std::move(defaultValue), required};
}
void RegisterAnimationPlaybackNodes(AnimationNodeRegistry& registry);
void RegisterAnimationBlendingNodes(AnimationNodeRegistry& registry);
void RegisterAnimationStateMachineNodes(AnimationNodeRegistry& registry);
void RegisterAnimationParameterNodes(AnimationNodeRegistry& registry);
void RegisterAnimationOutputNodes(AnimationNodeRegistry& registry);
}
