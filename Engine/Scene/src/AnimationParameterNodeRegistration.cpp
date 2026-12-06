#include "AnimationNodeRegistration.h"

namespace Luma {
void RegisterAnimationParameterNodes(AnimationNodeRegistry& registry) {
    registry.Register(MakeAnimationNode(
        "BoolParameter", "Boolean Parameter", "Animation|Parameters",
        "Reads a per-instance Boolean animation variable", {"bool", "condition", "variable"}, {},
        {{"Value", AnimationGraphPinType::Boolean}},
        {AnimationNodeProperty("name", AnimationGraphPropertyType::String,
                               MaterialGraph::PropertyValue("Condition"), true),
         AnimationNodeProperty("defaultValue", AnimationGraphPropertyType::Boolean,
                               MaterialGraph::PropertyValue(false))}));
    registry.Register(MakeAnimationNode(
        "FloatParameter", "Float Parameter", "Animation|Parameters",
        "Reads a per-instance float animation variable", {"float", "speed", "axis", "variable"}, {},
        {{"Value", AnimationGraphPinType::Float}},
        {AnimationNodeProperty("name", AnimationGraphPropertyType::String,
                               MaterialGraph::PropertyValue("Speed"), true),
         AnimationNodeProperty("defaultValue", AnimationGraphPropertyType::Float,
                               MaterialGraph::PropertyValue(0.0f))}));
    registry.Register(MakeAnimationNode(
        "BoolNot", "NOT Boolean", "Animation|Transition Rules|Boolean",
        "Inverts a Boolean transition-rule value", {"not", "invert", "boolean"},
        {{"Value", AnimationGraphPinType::Boolean}}, {{"Result", AnimationGraphPinType::Boolean}},
        {AnimationNodeProperty("defaultValue", AnimationGraphPropertyType::Boolean,
                               MaterialGraph::PropertyValue(false))}));
    registry.Register(MakeAnimationNode(
        "BoolAnd", "AND Boolean", "Animation|Transition Rules|Boolean",
        "True only when both Boolean inputs are true", {"and", "boolean", "all"},
        {{"A", AnimationGraphPinType::Boolean}, {"B", AnimationGraphPinType::Boolean}},
        {{"Result", AnimationGraphPinType::Boolean}},
        {AnimationNodeProperty("defaultA", AnimationGraphPropertyType::Boolean,
                               MaterialGraph::PropertyValue(false)),
         AnimationNodeProperty("defaultB", AnimationGraphPropertyType::Boolean,
                               MaterialGraph::PropertyValue(false))}));
    registry.Register(MakeAnimationNode(
        "BoolOr", "OR Boolean", "Animation|Transition Rules|Boolean",
        "True when either Boolean input is true", {"or", "boolean", "any"},
        {{"A", AnimationGraphPinType::Boolean}, {"B", AnimationGraphPinType::Boolean}},
        {{"Result", AnimationGraphPinType::Boolean}},
        {AnimationNodeProperty("defaultA", AnimationGraphPropertyType::Boolean,
                               MaterialGraph::PropertyValue(false)),
         AnimationNodeProperty("defaultB", AnimationGraphPropertyType::Boolean,
                               MaterialGraph::PropertyValue(false))}));

    const auto comparison = [&registry](const char* type, const char* title,
                                        const char* description, std::vector<std::string> keywords) {
        registry.Register(MakeAnimationNode(
            type, title, "Animation|Transition Rules|Comparison", description, std::move(keywords),
            {{"A", AnimationGraphPinType::Float}, {"B", AnimationGraphPinType::Float}},
            {{"Result", AnimationGraphPinType::Boolean}},
            {AnimationNodeProperty("defaultA", AnimationGraphPropertyType::Float,
                                   MaterialGraph::PropertyValue(0.0f)),
             AnimationNodeProperty("defaultB", AnimationGraphPropertyType::Float,
                                   MaterialGraph::PropertyValue(0.0f))}));
    };
    comparison("FloatGreater", "Float > Float", "Tests whether A is greater than B",
               {"greater", "comparison", "float"});
    comparison("FloatGreaterEqual", "Float >= Float", "Tests whether A is greater than or equal to B",
               {"greater equal", "comparison", "float"});
    comparison("FloatLess", "Float < Float", "Tests whether A is less than B",
               {"less", "comparison", "float"});
    comparison("FloatLessEqual", "Float <= Float", "Tests whether A is less than or equal to B",
               {"less equal", "comparison", "float"});
    comparison("FloatEqual", "Float Nearly Equal", "Tests two floats using a small tolerance",
               {"equal", "nearly", "comparison", "float"});
}
}  // namespace Luma
