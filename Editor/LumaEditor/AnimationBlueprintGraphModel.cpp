#include "AnimationBlueprintEditor.h"
#include "AnimationBlueprintEditorInternal.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <map>
#include <string>

#include "Luma/Material/GraphAssets.h"
#include "Luma/Slate/Icons.h"

namespace Luma {
namespace {
const char* TypeName(const MaterialGraph::Node& node) { return node.type.c_str(); }
Slate::Color NodeColor(std::string_view type) {
    if (type == "AnimationState") return Slate::Color::RGB(46, 104, 152);
    if (type == "Transition") return Slate::Color::RGB(144, 91, 40);
    if (type == "BoolParameter") return Slate::Color::RGB(67, 119, 71);
    return Slate::Color::RGB(93, 79, 116);
}
Slate::Color PinColor(AnimationGraphPinType type) {
    switch (type) {
    case AnimationGraphPinType::Boolean: return Slate::Color::RGB(220, 90, 90);
    case AnimationGraphPinType::Integer: return Slate::Color::RGB(80, 190, 210);
    case AnimationGraphPinType::Float: return Slate::Color::RGB(156, 190, 102);
    case AnimationGraphPinType::StateTransition: return Slate::Color::RGB(223, 156, 66);
    default: return Slate::Color::RGB(70, 160, 220);
    }
}
Slate::Icon NodeIcon(std::string_view reference) {
    if (reference == "labg.AnimationState") return Slate::Icon::AnimationClip;
    if (reference == "labg.Transition") return Slate::Icon::Refresh;
    if (reference == "labg.BoolParameter") return Slate::Icon::Check;
    if (reference == "labg.FloatParameter") return Slate::Icon::Dot;
    if (reference == "labg.ReferencePose") return Slate::Icon::Skeleton;
    if (reference == "labg.SequencePlayer" || reference == "labg.BlendSpace1D" ||
        reference == "labg.BlendSpace2D") return Slate::Icon::AnimationClip;
    if (reference == "labg.BlendPoses") return Slate::Icon::Duplicate;
    if (reference == "labg.MaterialOutput") return Slate::Icon::SkeletalMesh;
    return Slate::Icon::None;
}
}  // namespace
MaterialGraph::Graph& AnimationBlueprintEditor::Model::ActiveGraph() {
    auto* record = document.FindGraph(activeGraphId);
    if (!record) record = document.FindGraph(document.RootGraphId());
    return record->graph;
}
const MaterialGraph::Graph& AnimationBlueprintEditor::Model::ActiveGraph() const {
    const auto* record = document.FindGraph(activeGraphId);
    if (!record) record = document.FindGraph(document.RootGraphId());
    return record->graph;
}

std::any AnimationBlueprintEditor::Model::Snapshot() const {
    SnapshotData snapshot;
    snapshot.document = document;
    snapshot.activeGraphId = activeGraphId;
    return snapshot;
}

std::vector<GraphEditor::NodeView> AnimationBlueprintEditor::Model::Nodes() const {
    using namespace GraphEditor;
    std::vector<NodeView> out;
    for (const MaterialGraph::Comment& c : ActiveGraph().Comments()) {
        NodeView n;
        n.id = (1ull << 62) | c.id;
        n.kind = NodeKind::Comment;
        n.title = c.text;
        n.position = {c.position.x, c.position.y};
        n.size = {c.size.x, c.size.y};
        n.headerColor = Slate::Color::RGBA(74, 90, 104, 190);
        out.push_back(std::move(n));
    }
    for (const MaterialGraph::Node& node : ActiveGraph().Nodes()) {
        if (node.type == "Reroute") continue;
        NodeView n;
        n.id = node.id;
        n.position = {node.position.x, node.position.y};
        n.headerColor = NodeColor(node.type);
        if (const auto* definition = BuiltinAnimationNodeRegistry().Find(node.type)) {
            n.icon = NodeIcon(definition->iconReference);
            n.tooltip = definition->description;
        }
        const auto* activeRecord = document.FindGraph(activeGraphId);
        const auto graphKind = activeRecord ? activeRecord->kind : AnimationBlueprintGraphKind::Animation;
        if (node.id == ActiveGraph().OutputNode() && graphKind == AnimationBlueprintGraphKind::StateMachine)
            continue;
        n.removable = node.id != ActiveGraph().OutputNode() && node.type != "StateMachineEntry";
        if (node.id == ActiveGraph().OutputNode()) {
            n.title = node.type == "TransitionResult" ? "Can Enter Transition" :
                      (node.type == "AnimationPoseOutput" ? "Output Animation Pose" : "Animation Blueprint Output");
            const auto source = ActiveGraph().Source({node.id, 0});
            const auto* connected = source ? ActiveGraph().Find(source->node) : nullptr;
            const bool poseGraph = connected &&
                                   (connected->type == "SequencePlayer" || connected->type == "SequenceEvaluator" || connected->type == "ReferencePose" ||
                                    connected->type == "BlendPoses" || connected->type == "BlendSpace1D" ||
                                    connected->type == "BlendSpace2D" || connected->type == "BlendListByBool" || connected->type == "StateMachine");
            n.inputs.push_back({node.type == "TransitionResult" ? "Can Enter Transition" : (poseGraph || node.type == "AnimationPoseOutput" ? "Pose" : "Default State"),
                                Slate::Color::RGB(70, 160, 220),
                                poseGraph ? "Final local-space pose" : "Initial animation state"});
            u32 transitionIndex = 0;
            for (const auto& candidate : ActiveGraph().Nodes()) if (candidate.type == "Transition") {
                n.inputs.push_back({"Transition " + std::to_string(++transitionIndex),
                                    Slate::Color::RGB(223, 156, 66), "State transition"});
            }
        } else if (node.type == "StateMachine") {
            n.title = "State Machine";
            n.subtitle = node.properties.contains("name") ? node.properties.at("name").AsString() : "State Machine";
            n.outputs.push_back({"Pose", Slate::Color::RGB(70, 160, 220), "Evaluated machine pose"});
        } else if (node.type == "StateMachineEntry") {
            n.title = "Entry";
            n.subtitle = "Initial state";
            n.removable = false;
            n.outputs.push_back({"State", Slate::Color::RGB(70, 160, 220), "Initial state connection"});
        } else if (node.type == "AnimationState") {
            n.title = graphKind == AnimationBlueprintGraphKind::StateMachine ? "State" : "Animation State";
            n.subtitle = node.properties.contains("name")
                             ? node.properties.at("name").AsString()
                             : "Animation State";
            if (n.subtitle.empty()) n.subtitle = "Animation State";
            if (graphKind == AnimationBlueprintGraphKind::StateMachine) {
                // Pin zero is reserved for the machine Entry node.  Each
                // transition has its own visible destination pin so return
                // transitions do not visually overlap the initial-state link.
                n.inputs.push_back({"Entry", Slate::Color::RGB(70, 160, 220), "Initial state selected by Entry"});
                u32 highestTransitionPin = 0;
                for (const auto& link : ActiveGraph().Links()) {
                    if (link.to.node != node.id) continue;
                    const auto* source = ActiveGraph().Find(link.from.node);
                    if (source && source->type == "Transition")
                        highestTransitionPin = std::max(highestTransitionPin, link.to.pin);
                }
                for (u32 pin = 1; pin <= highestTransitionPin + 1; ++pin)
                    n.inputs.push_back({"Transition " + std::to_string(pin), Slate::Color::RGB(70, 160, 220),
                                        "Incoming transition"});
            }
            n.outputs.push_back({"State", Slate::Color::RGB(70, 160, 220), "Animation state"});
        } else if (node.type == "SequencePlayer" || node.type == "SequenceEvaluator") {
            const bool evaluator = node.type == "SequenceEvaluator";
            n.title = evaluator ? "Sequence Evaluator" : "Sequence Player";
            n.subtitle = node.properties.contains("clip")
                             ? node.properties.at("clip").AsString()
                             : "Assign an animation clip";
            if (!n.subtitle.empty()) {
                n.tooltip = n.subtitle;
                const auto slash = n.subtitle.find_last_of("/\\");
                if (slash != std::string::npos) n.subtitle.erase(0, slash + 1);
                const auto dot = n.subtitle.find_last_of('.');
                if (dot != std::string::npos) n.subtitle.resize(dot);
            }
            if (n.subtitle.empty()) n.subtitle = "Assign an animation clip";
            if (evaluator) {
                PinView time{"Explicit Time", Slate::Color::RGB(156, 190, 102), "Time in seconds used for sampling"};
                time.inlineValue = node.properties.contains("explicitTime")
                    ? std::to_string(node.properties.at("explicitTime").AsFloat()) : "0.000000";
                n.inputs.push_back(std::move(time));
            }
            n.outputs.push_back({"Pose", Slate::Color::RGB(70, 160, 220), "Evaluated local-space pose"});
        } else if (node.type == "ReferencePose") {
            n.title = "Reference Pose";
            n.subtitle = "Skeleton bind pose";
            n.outputs.push_back({"Pose", Slate::Color::RGB(70, 160, 220), "Reference local-space pose"});
        } else if (node.type == "BlendPoses") {
            n.title = "Blend Poses";
            n.inputs.push_back({"Pose A", Slate::Color::RGB(70, 160, 220), "First local-space pose"});
            n.inputs.push_back({"Pose B", Slate::Color::RGB(70, 160, 220), "Second local-space pose"});
            PinView alpha{"Alpha", Slate::Color::RGB(156, 190, 102), "Blend weight from 0 to 1"};
            alpha.inlineValue = node.properties.contains("alpha")
                                    ? std::to_string(node.properties.at("alpha").AsFloat())
                                    : "0.5";
            n.inputs.push_back(std::move(alpha));
            n.outputs.push_back({"Pose", Slate::Color::RGB(70, 160, 220), "Blended local-space pose"});
        } else if (node.type == "BlendListByBool") {
            n.title = "Blend List by Bool";
            n.inputs.push_back({"False Pose", Slate::Color::RGB(70, 160, 220), "Pose used when the Boolean is false"});
            n.inputs.push_back({"True Pose", Slate::Color::RGB(70, 160, 220), "Pose used when the Boolean is true"});
            PinView active{"Active Value", Slate::Color::RGB(220, 90, 90), "Boolean parameter selecting the target pose"};
            active.inlineValue = node.properties.contains("parameter") ? node.properties.at("parameter").AsString() : "";
            n.inputs.push_back(std::move(active));
            n.outputs.push_back({"Pose", Slate::Color::RGB(70, 160, 220), "Smoothed local-space pose"});
        } else if (node.type == "BlendSpace1D" || node.type == "BlendSpace2D") {
            const bool twoDimensional = node.type == "BlendSpace2D";
            n.title = twoDimensional ? "Blend Space 2D" : "Blend Space 1D";
            const auto parameterX = node.properties.find("parameterX");
            n.inputs.push_back({parameterX == node.properties.end() || parameterX->second.AsString().empty()
                                    ? "X" : parameterX->second.AsString(),
                                Slate::Color::RGB(156, 190, 102), "Runtime float blend coordinate"});
            if (twoDimensional) {
                const auto parameterY = node.properties.find("parameterY");
                n.inputs.push_back({parameterY == node.properties.end() || parameterY->second.AsString().empty()
                                        ? "Y" : parameterY->second.AsString(),
                                    Slate::Color::RGB(156, 190, 102), "Runtime float blend coordinate"});
            }
            const i64 samples = node.properties.contains("sampleCount")
                                    ? node.properties.at("sampleCount").AsInt() : (twoDimensional ? 3 : 2);
            n.subtitle = std::to_string(std::max<i64>(0, samples)) + " animation samples";
            n.outputs.push_back({"Pose", Slate::Color::RGB(70, 160, 220), "Blended local-space pose"});
        } else if (node.type == "Transition") {
            n.title = "Transition";
            if (graphKind == AnimationBlueprintGraphKind::StateMachine) {
                n.inputs.push_back({"From", Slate::Color::RGB(70, 160, 220), "Transition source state"});
                n.outputs.push_back({"To", Slate::Color::RGB(70, 160, 220), "Transition destination state"});
            } else {
                n.inputs.push_back({"From State", Slate::Color::RGB(70, 160, 220), "Source animation state"});
                n.inputs.push_back({"To State", Slate::Color::RGB(70, 160, 220), "Destination animation state"});
                n.inputs.push_back({"Condition", Slate::Color::RGB(220, 90, 90), "Boolean transition condition"});
                PinView duration{"Blend Duration", Slate::Color::RGB(160, 160, 160), "Cross-fade duration in seconds"};
                const auto durationIt = node.properties.find("duration");
                duration.inlineValue = durationIt == node.properties.end() ? "0.2" : std::to_string(durationIt->second.AsFloat());
                n.inputs.push_back(std::move(duration));
                n.outputs.push_back({"Transition", Slate::Color::RGB(223, 156, 66), "Transition result"});
            }
        } else if (node.type == "BoolParameter") {
            n.title = "Boolean Parameter";
            const auto variableId = node.properties.find("variableId");
            const auto* variable = variableId == node.properties.end() ? nullptr :
                document.FindVariable(static_cast<u64>(variableId->second.AsInt()));
            n.subtitle = variable ? variable->name :
                (node.properties.contains("name") ? node.properties.at("name").AsString() : "bParameter");
            PinView parameter{"Value", Slate::Color::RGB(220, 90, 90), "Runtime boolean parameter"};
            if (!variable) parameter.inlineValue = n.subtitle;
            n.outputs.push_back(std::move(parameter));
        } else if (node.type == "FloatParameter") {
            n.title = "Float Parameter";
            const auto variableId = node.properties.find("variableId");
            const auto* variable = variableId == node.properties.end() ? nullptr :
                document.FindVariable(static_cast<u64>(variableId->second.AsInt()));
            n.subtitle = variable ? variable->name :
                (node.properties.contains("name") ? node.properties.at("name").AsString() : "Parameter");
            PinView parameter{"Value", Slate::Color::RGB(156, 190, 102), "Runtime float parameter"};
            if (!variable) parameter.inlineValue = node.properties.contains("defaultValue")
                ? std::to_string(node.properties.at("defaultValue").AsFloat()) : "0.000000";
            n.outputs.push_back(std::move(parameter));
        } else if (const auto* definition = BuiltinAnimationNodeRegistry().Find(node.type);
                   definition && definition->category.starts_with("Animation|Transition Rules")) {
            n.title = definition->displayName;
            auto defaultProperty = [&](usize index) -> const MaterialGraph::PropertyValue* {
                const char* key = definition->inputs.size() == 1 ? "defaultValue" :
                                  (index == 0 ? "defaultA" : "defaultB");
                const auto found = node.properties.find(key);
                return found == node.properties.end() ? nullptr : &found->second;
            };
            for (usize index = 0; index < definition->inputs.size(); ++index) {
                const auto& input = definition->inputs[index];
                PinView pin{input.name, PinColor(input.type), definition->description};
                if (const auto* value = defaultProperty(index))
                    pin.inlineValue = input.type == AnimationGraphPinType::Boolean
                        ? (value->AsBool() ? "true" : "false")
                        : std::to_string(value->AsFloat());
                n.inputs.push_back(std::move(pin));
            }
            for (const auto& output : definition->outputs)
                n.outputs.push_back({output.name, PinColor(output.type), definition->description});
        } else {
            n.title = TypeName(node);
            n.error = "Unsupported LABG node type";
        }
        out.push_back(std::move(n));
    }
    return out;
}

std::vector<GraphEditor::LinkView> AnimationBlueprintEditor::Model::Links() const {
    std::vector<GraphEditor::LinkView> links;
    for (const auto& l : ActiveGraph().Links())
        links.push_back({{l.from.node, GraphEditor::PinDir::Output, l.from.pin},
                         {l.to.node, GraphEditor::PinDir::Input, l.to.pin},
                         Slate::Color::RGB(100, 170, 225)});
    return links;
}

GraphEditor::ConnectCheck AnimationBlueprintEditor::Model::CanConnect(GraphEditor::PinKey output,
                                                                       GraphEditor::PinKey input) const {
    using namespace GraphEditor;
    const auto* record = document.FindGraph(activeGraphId);
    const auto kind = record ? record->kind : AnimationBlueprintGraphKind::Animation;
    const auto* from = ActiveGraph().Find(output.node);
    const auto* to = ActiveGraph().Find(input.node);
    if (!from || !to || from->id == ActiveGraph().OutputNode() || output.dir != PinDir::Output || input.dir != PinDir::Input)
        return {ConnectResponse::Disallow, "Invalid animation graph pin"};
    bool valid = false;
    if (kind == AnimationBlueprintGraphKind::StateMachine) {
        valid = ((from->type == "StateMachineEntry" && to->type == "AnimationState" &&
                  input.index == 0 && output.index == 0) ||
                 (from->type == "Transition" && to->type == "AnimationState" &&
                  input.index > 0 && output.index == 0) ||
                (from->type == "AnimationState" &&
                 ((to->type == "Transition" && input.index == 0) ||
                  (to->type == "AnimationState" && input.index > 0)) && output.index == 0));
    } else if (kind == AnimationBlueprintGraphKind::TransitionRule) {
        const auto* fromDefinition = BuiltinAnimationNodeRegistry().Find(from->type);
        const auto* toDefinition = BuiltinAnimationNodeRegistry().Find(to->type);
        if (fromDefinition && output.index < fromDefinition->outputs.size()) {
            const auto outputType = fromDefinition->outputs[output.index].type;
            if (to->type == "TransitionResult")
                valid = input.index == 0 && outputType == AnimationGraphPinType::Boolean;
            else if (toDefinition && input.index < toDefinition->inputs.size())
                valid = outputType == toDefinition->inputs[input.index].type;
        }
    } else if (kind == AnimationBlueprintGraphKind::StatePose) {
        if (from->type == "SequencePlayer" || from->type == "SequenceEvaluator" || from->type == "ReferencePose" ||
            from->type == "BlendPoses" || from->type == "BlendListByBool" || from->type == "BlendSpace1D" || from->type == "BlendSpace2D")
            valid = to->id == ActiveGraph().OutputNode() && input.index == 0;
        if (from->type == "SequencePlayer" || from->type == "SequenceEvaluator" || from->type == "ReferencePose")
            valid = valid || ((to->type == "BlendPoses" || to->type == "BlendListByBool") && input.index < 2);
        if (from->type == "FloatParameter")
            valid = (to->type == "BlendSpace1D" && input.index == 0) ||
                    (to->type == "BlendSpace2D" && input.index < 2) ||
                    (to->type == "SequenceEvaluator" && input.index == 0);
        if (from->type == "BoolParameter") valid = to->type == "BlendListByBool" && input.index == 2;
    } else {
    if (from->type == "StateMachine") valid = to->id == ActiveGraph().OutputNode() && input.index == 0;
    if (from->type == "AnimationState") valid = to->type == "Transition" || to->type == "MaterialOutput";
    if (from->type == "SequencePlayer" || from->type == "SequenceEvaluator" || from->type == "ReferencePose")
        valid = (to->type == "MaterialOutput" && input.index == 0) ||
                ((to->type == "BlendPoses" || to->type == "BlendListByBool") && input.index < 2);
    if (from->type == "BlendPoses" || from->type == "BlendListByBool") valid = to->type == "MaterialOutput" && input.index == 0;
    if (from->type == "BlendSpace1D" || from->type == "BlendSpace2D")
        valid = to->type == "MaterialOutput" && input.index == 0;
    if (from->type == "BoolParameter") valid = (to->type == "Transition" && input.index == 2) ||
                                                    (to->type == "BlendListByBool" && input.index == 2);
    if (from->type == "FloatParameter")
        valid = (to->type == "BlendSpace1D" && input.index == 0) ||
                (to->type == "BlendSpace2D" && input.index < 2) ||
                (to->type == "SequenceEvaluator" && input.index == 0);
    if (from->type == "Transition" && to->type == "MaterialOutput") {
        u32 transitionCount = 0;
        for (const auto& node : ActiveGraph().Nodes()) if (node.type == "Transition") ++transitionCount;
        valid = input.index > 0 && input.index <= transitionCount;
    }
    }
    if (!valid) return {ConnectResponse::Disallow, "These animation pins are incompatible"};
    if (kind == AnimationBlueprintGraphKind::StateMachine && from->type == "Transition" &&
        to->type == "AnimationState")
        return {ConnectResponse::Make, {}};
    if (ActiveGraph().Source({input.node, input.index})) return {ConnectResponse::Replace, "Replace existing link"};
    return {ConnectResponse::Make, {}};
}

bool AnimationBlueprintEditor::Model::Connect(GraphEditor::PinKey o, GraphEditor::PinKey i) {
    const auto* record = document.FindGraph(activeGraphId);
    const auto* from = ActiveGraph().Find(o.node);
    const auto* to = ActiveGraph().Find(i.node);
    // State-machine graphs use Transition nodes as the serializable edge. A
    // direct state-to-state gesture creates that edge and immediately opens
    // its rule graph, which is where the user can drop Speed / IsMoving.
    if (record && record->kind == AnimationBlueprintGraphKind::StateMachine && from && to &&
        from->type == "AnimationState" && to->type == "AnimationState" &&
        o.dir == GraphEditor::PinDir::Output && i.dir == GraphEditor::PinDir::Input &&
        o.index == 0 && i.index > 0) {
        const MaterialGraph::NodeId fromId = from->id;
        const MaterialGraph::NodeId toId = to->id;
        const GraphEditor::Vec2 position{
            (from->position.x + to->position.x) * 0.5f,
            (from->position.y + to->position.y) * 0.5f};
        const auto transition = Spawn("Transition", position);
        if (transition == 0) return false;
        if (!ActiveGraph().Connect({fromId, 0}, {transition, 0}, nullptr) ||
            !ActiveGraph().ConnectAdditional({transition, 0}, {toId, i.index}, nullptr)) {
            RemoveNode(transition);
            return false;
        }
        if (onOpenNode) onOpenNode(transition);
        return true;
    }
    if (record && record->kind == AnimationBlueprintGraphKind::StateMachine && from && to &&
        from->type == "Transition" && to->type == "AnimationState" &&
        o.dir == GraphEditor::PinDir::Output && i.dir == GraphEditor::PinDir::Input)
        return ActiveGraph().ConnectAdditional({o.node, o.index}, {i.node, i.index}, nullptr);
    return CanConnect(o, i).Allowed() && ActiveGraph().Connect({o.node, o.index}, {i.node, i.index}, nullptr);
}
void AnimationBlueprintEditor::Model::BreakLinks(GraphEditor::PinKey p) {
    if (p.dir == GraphEditor::PinDir::Input) { ActiveGraph().Disconnect({p.node, p.index}); return; }
    std::vector<MaterialGraph::PinRef> targets;
    for (const auto& l : ActiveGraph().Links()) if (l.from.node == p.node && l.from.pin == p.index) targets.push_back(l.to);
    for (auto to : targets) ActiveGraph().Disconnect(to);
}
void AnimationBlueprintEditor::Model::SetPosition(GraphEditor::NodeId id, GraphEditor::Vec2 p) {
    if (auto* n = ActiveGraph().Find(id)) n->position = {p.x, p.y};
    else for (auto& c : ActiveGraph().Comments()) if (((1ull << 62) | c.id) == id) c.position = {p.x, p.y};
}
void AnimationBlueprintEditor::Model::SetSize(GraphEditor::NodeId id, GraphEditor::Vec2 size) {
    for (auto& c : ActiveGraph().Comments()) if (((1ull << 62) | c.id) == id) c.size = {size.x, size.y};
}
void AnimationBlueprintEditor::Model::SetCommentText(GraphEditor::NodeId id, std::string text) {
    for (auto& c : ActiveGraph().Comments()) if (((1ull << 62) | c.id) == id) c.text = std::move(text);
}
bool AnimationBlueprintEditor::Model::RemoveNode(GraphEditor::NodeId id) {
    if ((id >> 62) == 1) { auto& comments = ActiveGraph().Comments(); const auto before = comments.size();
        std::erase_if(comments, [&](const auto& c) { return ((1ull << 62) | c.id) == id; }); return comments.size() != before; }
    const auto* node = ActiveGraph().Find(id);
    if (!node || node->type == "StateMachineEntry" || id == ActiveGraph().OutputNode()) return false;
    const std::string type = node->type;
    const bool removed = ActiveGraph().RemoveNode(id);
    if (removed && (type == "StateMachine" || type == "AnimationState" || type == "Transition")) {
        const auto kind = type == "StateMachine" ? AnimationBlueprintGraphKind::StateMachine :
                          (type == "AnimationState" ? AnimationBlueprintGraphKind::StatePose :
                           AnimationBlueprintGraphKind::TransitionRule);
        document.RemoveOwnedGraph(activeGraphId, id, kind);
    }
    return removed;
}
std::vector<GraphEditor::GraphAction> AnimationBlueprintEditor::Model::Actions(const GraphEditor::PinKey*) const {
    std::vector<GraphEditor::GraphAction> actions;
    const auto* record = document.FindGraph(activeGraphId);
    if (record && record->kind == AnimationBlueprintGraphKind::Animation)
        actions.push_back({"StateMachine", "Animation|State Machines", "Add New State Machine",
                           "Creates a persistent state machine graph", "machine locomotion state"});
    if (record && record->kind == AnimationBlueprintGraphKind::StateMachine) {
        actions.push_back({"AnimationState", "State Machines", "Add State",
                           "Creates a state with its own animation pose graph", "state animation"});
        actions.push_back({"Transition", "State Machines", "Add Transition",
                           "Creates a directed transition with its own rule graph", "transition rule"});
    }
    const auto& registry = BuiltinAnimationNodeRegistry();
    actions.reserve(registry.Definitions().size());
    for (const auto& definition : registry.Definitions()) {
        if (!definition.runtimeImplemented || definition.type == "MaterialOutput" ||
            definition.type == "AnimationState" || definition.type == "Transition" ||
            definition.type == "StateMachine") continue;
        if (record && record->kind == AnimationBlueprintGraphKind::StateMachine) continue;
        if (record && record->kind == AnimationBlueprintGraphKind::TransitionRule &&
            definition.type != "BoolParameter" && definition.type != "FloatParameter" &&
            !definition.category.starts_with("Animation|Transition Rules")) continue;
        if (record && record->kind != AnimationBlueprintGraphKind::TransitionRule &&
            definition.category.starts_with("Animation|Transition Rules")) continue;
        std::string keywords;
        for (const auto& keyword : definition.keywords) {
            if (!keywords.empty()) keywords += ' ';
            keywords += keyword;
        }
        actions.push_back({definition.type, definition.category, definition.displayName,
                           definition.description, std::move(keywords)});
    }
    return actions;
}
GraphEditor::NodeId AnimationBlueprintEditor::Model::Spawn(const std::string& type, GraphEditor::Vec2 p) {
    const auto* definition = BuiltinAnimationNodeRegistry().Find(type);
    const auto* activeRecord = document.FindGraph(activeGraphId);
    if (!activeRecord) return 0;
    const auto kind = activeRecord->kind;
    const bool custom = type == "StateMachine" || type == "AnimationState" || type == "Transition";
    if ((!definition || !definition->runtimeImplemented) && !custom) return 0;
    if (type == "StateMachine" && kind != AnimationBlueprintGraphKind::Animation) return 0;
    if ((type == "AnimationState" || type == "Transition") && kind != AnimationBlueprintGraphKind::StateMachine) return 0;
    if (kind == AnimationBlueprintGraphKind::TransitionRule && definition &&
        type != "BoolParameter" && type != "FloatParameter" &&
        !definition->category.starts_with("Animation|Transition Rules")) return 0;
    if (kind != AnimationBlueprintGraphKind::TransitionRule && definition &&
        definition->category.starts_with("Animation|Transition Rules")) return 0;
    if (type == "MaterialOutput" || type == "StateMachineEntry") return 0;
    const auto id = ActiveGraph().AddNode(type, {p.x, p.y});
    if (definition) {
        auto* node = ActiveGraph().Find(id);
        for (const auto& property : definition->properties)
            node->properties[property.name] = property.defaultValue;
    }
    if (type == "StateMachine") {
        const std::string name = "StateMachine_" + std::to_string(id);
        auto* node = ActiveGraph().Find(id);
        node->properties["name"] = MaterialGraph::PropertyValue(name);
        if (auto* child = document.CreateOwnedGraph(activeGraphId, id,
                AnimationBlueprintGraphKind::StateMachine, name))
            node->properties["graphId"] = MaterialGraph::PropertyValue(static_cast<i64>(child->id));
        else { ActiveGraph().RemoveNode(id); return 0; }
        return id;
    }
    if (type == "BoolParameter") {
        std::string name = "bParameter";
        u32 suffix = 1;
        auto exists = [&](const std::string& value) {
            for (const auto& node : ActiveGraph().Nodes())
                if (node.type == "BoolParameter" && node.properties.contains("name") &&
                    node.properties.at("name").AsString() == value) return true;
            return false;
        };
        while (exists(name)) name = "bParameter_" + std::to_string(suffix++);
        ActiveGraph().Find(id)->properties["name"] = MaterialGraph::PropertyValue(name);
    }
    if (type == "FloatParameter") {
        std::string name = "Speed";
        u32 suffix = 1;
        auto exists = [&](const std::string& value) {
            for (const auto& node : ActiveGraph().Nodes())
                if (node.type == "FloatParameter" && node.properties.contains("name") &&
                    node.properties.at("name").AsString() == value) return true;
            return false;
        };
        while (exists(name)) name = "Speed_" + std::to_string(suffix++);
        ActiveGraph().Find(id)->properties["name"] = MaterialGraph::PropertyValue(name);
        ActiveGraph().Find(id)->properties["defaultValue"] = MaterialGraph::PropertyValue(0.0f);
    }
    if (type == "Transition") {
        auto* node = ActiveGraph().Find(id);
        node->properties["name"] = MaterialGraph::PropertyValue("Transition_" + std::to_string(id));
        node->properties["duration"] = MaterialGraph::PropertyValue(0.2f);
        node->properties["priority"] = MaterialGraph::PropertyValue(0);
        node->properties["automatic"] = MaterialGraph::PropertyValue(false);
        node->properties["enabled"] = MaterialGraph::PropertyValue(true);
        if (auto* child = document.CreateOwnedGraph(activeGraphId, id,
                AnimationBlueprintGraphKind::TransitionRule, "Transition_" + std::to_string(id)))
            node->properties["graphId"] = MaterialGraph::PropertyValue(static_cast<i64>(child->id));
    }
    if (type == "AnimationState") {
        auto* node = ActiveGraph().Find(id);
        const std::string name = "State_" + std::to_string(id);
        node->properties["name"] = MaterialGraph::PropertyValue(name);
        node->properties["playRate"] = MaterialGraph::PropertyValue(1.0f);
        node->properties["looping"] = MaterialGraph::PropertyValue(true);
        node->properties["alwaysResetOnEntry"] = MaterialGraph::PropertyValue(true);
        if (auto* child = document.CreateOwnedGraph(activeGraphId, id,
                AnimationBlueprintGraphKind::StatePose, name))
            node->properties["graphId"] = MaterialGraph::PropertyValue(static_cast<i64>(child->id));
    }
    if (type == "SequencePlayer") {
        ActiveGraph().Find(id)->properties["clip"] = MaterialGraph::PropertyValue(std::string{});
        ActiveGraph().Find(id)->properties["playRate"] = MaterialGraph::PropertyValue(1.0f);
        ActiveGraph().Find(id)->properties["looping"] = MaterialGraph::PropertyValue(true);
    }
    if (type == "BlendPoses") ActiveGraph().Find(id)->properties["alpha"] = MaterialGraph::PropertyValue(0.5f);
    if (type == "BlendSpace1D" || type == "BlendSpace2D") {
        auto* node = ActiveGraph().Find(id);
        const int count = type == "BlendSpace2D" ? 3 : 2;
        node->properties["sampleCount"] = MaterialGraph::PropertyValue(count);
        node->properties["parameterX"] = MaterialGraph::PropertyValue("Speed");
        node->properties["parameterY"] = MaterialGraph::PropertyValue("Direction");
        node->properties["defaultX"] = MaterialGraph::PropertyValue(0.0f);
        node->properties["defaultY"] = MaterialGraph::PropertyValue(0.0f);
        node->properties["playRate"] = MaterialGraph::PropertyValue(1.0f);
        node->properties["looping"] = MaterialGraph::PropertyValue(true);
        for (int index = 0; index < count; ++index) {
            const std::string suffix = std::to_string(index);
            node->properties["sample_" + suffix + "_clip"] = MaterialGraph::PropertyValue("");
            node->properties["sample_" + suffix + "_x"] = MaterialGraph::PropertyValue(static_cast<f32>(index));
            node->properties["sample_" + suffix + "_y"] = MaterialGraph::PropertyValue(index == 1 ? 1.0f : 0.0f);
        }
    }
    return id;
}
GraphEditor::NodeId AnimationBlueprintEditor::Model::AddReroute(GraphEditor::Vec2 p) { return ActiveGraph().AddNode("Reroute", {p.x, p.y}); }
GraphEditor::NodeId AnimationBlueprintEditor::Model::AddComment(GraphEditor::Vec2 p, GraphEditor::Vec2 s, std::string text) {
    return (1ull << 62) | ActiveGraph().AddComment({p.x, p.y}, {s.x, s.y}, std::move(text));
}
void AnimationBlueprintEditor::Model::Restore(const std::any& state) {
    if (const auto* restored = std::any_cast<SnapshotData>(&state)) {
        document = restored->document;
        activeGraphId = document.FindGraph(restored->activeGraphId)
                            ? restored->activeGraphId : document.RootGraphId();
    }
}
std::string AnimationBlueprintEditor::Model::Copy(const std::vector<GraphEditor::NodeId>& ids) const {
    MaterialGraph::Graph copy;
    std::map<GraphEditor::NodeId, GraphEditor::NodeId> remap;
    for (auto id : ids) {
        if ((id >> 62) == 1) {
            for (const auto& c : ActiveGraph().Comments()) if (((1ull << 62) | c.id) == id) {
                const auto copied = copy.AddComment(c.position, c.size, c.text);
                for (auto& target : copy.Comments()) if (target.id == copied) target.color = c.color;
            }
            continue;
        }
        const auto* node = ActiveGraph().Find(id);
        if (!node || id == ActiveGraph().OutputNode()) continue;
        auto fresh = copy.AddNode(node->type, node->position);
        copy.Find(fresh)->properties = node->properties;
        copy.Find(fresh)->comment = node->comment;
        remap[id] = fresh;
    }
    for (const auto& link : ActiveGraph().Links()) {
        auto from = remap.find(link.from.node), to = remap.find(link.to.node);
        if (from != remap.end() && to != remap.end())
            copy.Connect({from->second, link.from.pin}, {to->second, link.to.pin}, nullptr);
    }
    return Material::GraphToJsonText(copy);
}
std::vector<GraphEditor::NodeId> AnimationBlueprintEditor::Model::Paste(const std::string& text,
                                                                         GraphEditor::Vec2 topLeft) {
    MaterialGraph::Graph source;
    if (!Material::GraphFromJsonText(text, source, nullptr)) return {};
    float minX = 0.0f, minY = 0.0f;
    bool found = false;
    for (const auto& node : source.Nodes()) if (node.id != source.OutputNode()) {
        if (!found) { minX = node.position.x; minY = node.position.y; found = true; }
        else { minX = std::min(minX, node.position.x); minY = std::min(minY, node.position.y); }
    }
    std::map<GraphEditor::NodeId, GraphEditor::NodeId> remap;
    std::vector<GraphEditor::NodeId> added;
    for (const auto& node : source.Nodes()) {
        if (node.id == source.OutputNode()) continue;
        const auto id = ActiveGraph().AddNode(node.type, {topLeft.x + node.position.x - minX,
                                                  topLeft.y + node.position.y - minY});
        ActiveGraph().Find(id)->properties = node.properties;
        ActiveGraph().Find(id)->comment = node.comment;
        remap[node.id] = id;
        added.push_back(id);
    }
    for (const auto& link : source.Links()) {
        auto from = remap.find(link.from.node), to = remap.find(link.to.node);
        if (from != remap.end() && to != remap.end())
            ActiveGraph().Connect({from->second, link.from.pin}, {to->second, link.to.pin}, nullptr);
    }
    for (const auto& c : source.Comments()) {
        const auto id = ActiveGraph().AddComment({topLeft.x + c.position.x - minX, topLeft.y + c.position.y - minY},
                                         c.size, c.text);
        for (auto& addedComment : ActiveGraph().Comments()) if (addedComment.id == id) addedComment.color = c.color;
    }
    return added;
}
GraphEditor::NodeId AnimationBlueprintEditor::Model::DropAsset(const std::string& type, const std::string& path,
                                                                 GraphEditor::Vec2 position) {
    if (type == "labg/variable") {
        u64 variableId = 0;
        const auto converted = std::from_chars(path.data(), path.data() + path.size(), variableId);
        if (converted.ec != std::errc{} || converted.ptr != path.data() + path.size()) return 0;
        const auto* variable = document.FindVariable(variableId);
        const auto* record = document.FindGraph(activeGraphId);
        if (!variable || !record || record->kind == AnimationBlueprintGraphKind::StateMachine ||
            variable->type == AnimationVariableType::Integer) return 0;
        if (variable->type == AnimationVariableType::Boolean &&
            record->kind != AnimationBlueprintGraphKind::TransitionRule) return 0;
        const char* nodeType = variable->type == AnimationVariableType::Boolean
            ? "BoolParameter" : "FloatParameter";
        const auto id = Spawn(nodeType, position);
        if (id == 0) return 0;
        auto* node = ActiveGraph().Find(id);
        node->properties["variableId"] = MaterialGraph::PropertyValue(static_cast<i64>(variable->id));
        node->properties["name"] = MaterialGraph::PropertyValue(variable->name);
        node->properties["defaultValue"] = variable->defaultValue;
        return id;
    }
    if (type != "asset/animation" || path.empty()) return 0;
    const auto* record = document.FindGraph(activeGraphId);
    if (!record) return 0;
    if (record->kind == AnimationBlueprintGraphKind::StateMachine) {
        const u64 machineId = activeGraphId;
        const auto id = Spawn("AnimationState", position);
        if (id == 0) return 0;
        const auto* pose = document.FindOwnedGraph(machineId, id, AnimationBlueprintGraphKind::StatePose);
        if (!pose) return 0;
        const u64 poseId = pose->id;
        auto* poseRecord = document.FindGraph(poseId);
        const auto player = poseRecord->graph.AddNode("SequencePlayer", {120.0f, 120.0f});
        auto* playerNode = poseRecord->graph.Find(player);
        playerNode->properties["clip"] = MaterialGraph::PropertyValue(path);
        playerNode->properties["playRate"] = MaterialGraph::PropertyValue(1.0f);
        playerNode->properties["looping"] = MaterialGraph::PropertyValue(true);
        poseRecord->graph.Connect({player, 0}, {poseRecord->graph.OutputNode(), 0}, nullptr);
        for (const auto& node : ActiveGraph().Nodes()) {
            if (node.type != "StateMachineEntry") continue;
            if (!ActiveGraph().Source({id, 0})) ActiveGraph().Connect({node.id, 0}, {id, 0}, nullptr);
            break;
        }
        return id;
    }
    const auto id = Spawn("SequencePlayer", position);
    if (id == 0) return 0;
    ActiveGraph().Find(id)->properties["clip"] = MaterialGraph::PropertyValue(path);
    if (ActiveGraph().Source({ActiveGraph().OutputNode(), 0}) == std::nullopt)
        ActiveGraph().Connect({id, 0}, {ActiveGraph().OutputNode(), 0}, nullptr);
    return id;
}
bool AnimationBlueprintEditor::Model::SetInlineValue(GraphEditor::PinKey pin, const std::string& text) {
    auto* node = ActiveGraph().Find(pin.node);
    if (!node) return false;
    if (node->type == "BoolParameter" && pin.dir == GraphEditor::PinDir::Output && pin.index == 0) {
        if (node->properties.contains("variableId")) return false;
        if (text.empty() || text.size() > 64) return false;
        node->properties["name"] = MaterialGraph::PropertyValue(text);
        return true;
    }
    if (node->type == "FloatParameter" && pin.dir == GraphEditor::PinDir::Output && pin.index == 0) {
        if (node->properties.contains("variableId")) return false;
        char* end = nullptr;
        const float value = std::strtof(text.c_str(), &end);
        if (end == text.c_str() || *end != '\0' || !std::isfinite(value)) return false;
        node->properties["defaultValue"] = MaterialGraph::PropertyValue(value);
        return true;
    }
    if (node->type == "BlendPoses" && pin.dir == GraphEditor::PinDir::Input && pin.index == 2) {
        char* end = nullptr;
        const float alpha = std::strtof(text.c_str(), &end);
        if (end == text.c_str() || *end != '\0' || !std::isfinite(alpha) || alpha < 0.0f || alpha > 1.0f)
            return false;
        node->properties["alpha"] = MaterialGraph::PropertyValue(alpha);
        return true;
    }
    if (pin.dir == GraphEditor::PinDir::Input &&
        (node->type == "BoolNot" || node->type == "BoolAnd" || node->type == "BoolOr")) {
        if ((node->type == "BoolNot" && pin.index != 0) ||
            (node->type != "BoolNot" && pin.index > 1)) return false;
        bool value = false;
        if (text == "true" || text == "1") value = true;
        else if (text != "false" && text != "0") return false;
        const char* property = node->type == "BoolNot" ? "defaultValue" :
                               (pin.index == 0 ? "defaultA" : "defaultB");
        node->properties[property] = MaterialGraph::PropertyValue(value);
        return true;
    }
    if (pin.dir == GraphEditor::PinDir::Input && pin.index < 2 &&
        (node->type == "FloatGreater" || node->type == "FloatGreaterEqual" ||
         node->type == "FloatLess" || node->type == "FloatLessEqual" ||
         node->type == "FloatEqual")) {
        char* end = nullptr;
        const float value = std::strtof(text.c_str(), &end);
        if (end == text.c_str() || *end != '\0' || !std::isfinite(value)) return false;
        node->properties[pin.index == 0 ? "defaultA" : "defaultB"] =
            MaterialGraph::PropertyValue(value);
        return true;
    }
    if (node->type != "Transition" || pin.dir != GraphEditor::PinDir::Input || pin.index != 3) return false;
    char* end = nullptr;
    const float duration = std::strtof(text.c_str(), &end);
    if (end == text.c_str() || *end != '\0' || !std::isfinite(duration) || duration < 0.0f || duration > 60.0f)
        return false;
    node->properties["duration"] = MaterialGraph::PropertyValue(duration);
    return true;
}


} // namespace Luma

