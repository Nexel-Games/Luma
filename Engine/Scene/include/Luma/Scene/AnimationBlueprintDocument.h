#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "Luma/MaterialGraph/Graph.h"

namespace Luma {

// Persistent graph ownership for a Luma Animation Blueprint. Runtime/compiler
// code consumes graph data only; editor navigation and view state are metadata.
enum class AnimationBlueprintGraphKind : u8 {
    Animation, StateMachine, StatePose, TransitionRule
};

enum class AnimationVariableType : u8 { Boolean, Integer, Float };

// Variables belong to the blueprint document rather than to an individual
// graph. Getter nodes reference the stable id, so renaming a variable cannot
// silently break transition rules or pose graphs.
struct AnimationBlueprintVariable {
    u64 id = 0;
    std::string name;
    AnimationVariableType type = AnimationVariableType::Boolean;
    MaterialGraph::PropertyValue defaultValue{false};
};

struct AnimationBlueprintGraph {
    u64 id = 0;
    u64 parentId = 0;
    MaterialGraph::NodeId ownerNodeId = 0;
    AnimationBlueprintGraphKind kind = AnimationBlueprintGraphKind::Animation;
    std::string name;
    MaterialGraph::Graph graph;
    f32 zoom = 1.0f;
    f32 panX = 0.0f;
    f32 panY = 0.0f;
};

class AnimationBlueprintDocument {
public:
    static constexpr u32 kVersion = 2;

    AnimationBlueprintDocument();
    explicit AnimationBlueprintDocument(MaterialGraph::Graph root);

    u64 RootGraphId() const noexcept { return m_rootGraphId; }
    u64 NextGraphId() const noexcept { return m_nextGraphId; }
    const std::vector<AnimationBlueprintGraph>& Graphs() const noexcept { return m_graphs; }
    const std::vector<AnimationBlueprintVariable>& Variables() const noexcept { return m_variables; }
    AnimationBlueprintVariable* FindVariable(u64 id) noexcept;
    const AnimationBlueprintVariable* FindVariable(u64 id) const noexcept;
    AnimationBlueprintVariable* FindVariable(std::string_view name) noexcept;
    const AnimationBlueprintVariable* FindVariable(std::string_view name) const noexcept;
    AnimationBlueprintVariable* AddVariable(std::string name, AnimationVariableType type);
    bool RemoveVariable(u64 id);
    bool RenameVariable(u64 id, std::string name, std::string* error = nullptr);
    bool SetVariableDefault(u64 id, MaterialGraph::PropertyValue value,
                            std::string* error = nullptr);
    AnimationBlueprintGraph* FindGraph(u64 id) noexcept;
    const AnimationBlueprintGraph* FindGraph(u64 id) const noexcept;
    AnimationBlueprintGraph* FindOwnedGraph(u64 parentId, MaterialGraph::NodeId owner,
                                            AnimationBlueprintGraphKind kind) noexcept;
    const AnimationBlueprintGraph* FindOwnedGraph(u64 parentId, MaterialGraph::NodeId owner,
                                                  AnimationBlueprintGraphKind kind) const noexcept;

    // Creates one durable child graph per owner node. State-machine graphs are
    // initialized with their non-removable Entry node; other graph kinds start
    // with the standard result node supplied by MaterialGraph::Graph.
    AnimationBlueprintGraph* CreateOwnedGraph(u64 parentId, MaterialGraph::NodeId owner,
                                               AnimationBlueprintGraphKind kind,
                                               std::string name);
    bool RemoveOwnedGraph(u64 parentId, MaterialGraph::NodeId owner,
                          AnimationBlueprintGraphKind kind);

    bool Validate(std::string* error = nullptr) const;
    std::string ToJsonText() const;
    static bool FromJsonText(std::string_view text, AnimationBlueprintDocument& out,
                             std::string* error = nullptr);

private:
    void NormalizeStateMachineTransitionPins();
    u64 m_rootGraphId = 0;
    u64 m_nextGraphId = 1;
    u64 m_nextVariableId = 1;
    std::vector<AnimationBlueprintGraph> m_graphs;
    std::vector<AnimationBlueprintVariable> m_variables;
};

} // namespace Luma
