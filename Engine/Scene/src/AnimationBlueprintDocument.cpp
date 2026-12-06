#include "Luma/Scene/AnimationBlueprintDocument.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <unordered_map>
#include <unordered_set>

#include "Luma/Material/GraphAssets.h"
#include "Luma/Serialization/Json.h"

namespace Luma {
namespace {
const char* KindName(AnimationBlueprintGraphKind kind) {
    switch (kind) {
    case AnimationBlueprintGraphKind::Animation: return "Animation";
    case AnimationBlueprintGraphKind::StateMachine: return "StateMachine";
    case AnimationBlueprintGraphKind::StatePose: return "StatePose";
    case AnimationBlueprintGraphKind::TransitionRule: return "TransitionRule";
    }
    return "Animation";
}

bool ParseKind(std::string_view name, AnimationBlueprintGraphKind& out) {
    if (name == "Animation") out = AnimationBlueprintGraphKind::Animation;
    else if (name == "StateMachine") out = AnimationBlueprintGraphKind::StateMachine;
    else if (name == "StatePose") out = AnimationBlueprintGraphKind::StatePose;
    else if (name == "TransitionRule") out = AnimationBlueprintGraphKind::TransitionRule;
    else return false;
    return true;
}

const char* VariableTypeName(AnimationVariableType type) {
    switch (type) {
    case AnimationVariableType::Boolean: return "Boolean";
    case AnimationVariableType::Integer: return "Integer";
    case AnimationVariableType::Float: return "Float";
    }
    return "Boolean";
}

bool ParseVariableType(std::string_view name, AnimationVariableType& out) {
    if (name == "Boolean") out = AnimationVariableType::Boolean;
    else if (name == "Integer") out = AnimationVariableType::Integer;
    else if (name == "Float") out = AnimationVariableType::Float;
    else return false;
    return true;
}

bool ValidVariableName(std::string_view name) {
    if (name.empty() || name.size() > 64) return false;
    const auto first = static_cast<unsigned char>(name.front());
    if (std::isalpha(first) == 0 && name.front() != '_') return false;
    return std::all_of(name.begin() + 1, name.end(), [](char character) {
        const auto value = static_cast<unsigned char>(character);
        return std::isalnum(value) != 0 || character == '_';
    });
}

MaterialGraph::PropertyValue DefaultVariableValue(AnimationVariableType type) {
    switch (type) {
    case AnimationVariableType::Boolean: return MaterialGraph::PropertyValue(false);
    case AnimationVariableType::Integer: return MaterialGraph::PropertyValue(i64{0});
    case AnimationVariableType::Float: return MaterialGraph::PropertyValue(0.0f);
    }
    return MaterialGraph::PropertyValue(false);
}

bool VariableDefaultMatches(const AnimationBlueprintVariable& variable) {
    switch (variable.type) {
    case AnimationVariableType::Boolean: return variable.defaultValue.IsBool();
    case AnimationVariableType::Integer: return variable.defaultValue.IsInt();
    case AnimationVariableType::Float: return variable.defaultValue.IsFloat();
    }
    return false;
}

bool ReadGraphValue(const SerialValue& value, MaterialGraph::Graph& graph, std::string* error) {
    if (Material::GraphFromJsonText(WriteJson(value, false), graph, error)) return true;
    if (error && error->empty()) *error = "Could not deserialize the animation graph payload.";
    return false;
}
} // namespace

AnimationBlueprintDocument::AnimationBlueprintDocument() : AnimationBlueprintDocument(MaterialGraph::Graph{}) {}

AnimationBlueprintDocument::AnimationBlueprintDocument(MaterialGraph::Graph root) {
    AnimationBlueprintGraph record;
    record.id = m_nextGraphId++;
    record.kind = AnimationBlueprintGraphKind::Animation;
    record.name = "AnimGraph";
    record.graph = std::move(root);
    m_rootGraphId = record.id;
    m_graphs.push_back(std::move(record));
}

AnimationBlueprintVariable* AnimationBlueprintDocument::FindVariable(u64 id) noexcept {
    const auto found = std::find_if(m_variables.begin(), m_variables.end(),
                                    [id](const auto& variable) { return variable.id == id; });
    return found == m_variables.end() ? nullptr : &*found;
}

const AnimationBlueprintVariable* AnimationBlueprintDocument::FindVariable(u64 id) const noexcept {
    const auto found = std::find_if(m_variables.begin(), m_variables.end(),
                                    [id](const auto& variable) { return variable.id == id; });
    return found == m_variables.end() ? nullptr : &*found;
}

AnimationBlueprintVariable* AnimationBlueprintDocument::FindVariable(std::string_view name) noexcept {
    const auto found = std::find_if(m_variables.begin(), m_variables.end(),
                                    [name](const auto& variable) { return variable.name == name; });
    return found == m_variables.end() ? nullptr : &*found;
}

const AnimationBlueprintVariable* AnimationBlueprintDocument::FindVariable(std::string_view name) const noexcept {
    const auto found = std::find_if(m_variables.begin(), m_variables.end(),
                                    [name](const auto& variable) { return variable.name == name; });
    return found == m_variables.end() ? nullptr : &*found;
}

AnimationBlueprintVariable* AnimationBlueprintDocument::AddVariable(std::string name,
                                                                     AnimationVariableType type) {
    if (!ValidVariableName(name) || FindVariable(name) != nullptr || m_nextVariableId == 0) return nullptr;
    AnimationBlueprintVariable variable;
    variable.id = m_nextVariableId++;
    variable.name = std::move(name);
    variable.type = type;
    variable.defaultValue = DefaultVariableValue(type);
    m_variables.push_back(std::move(variable));
    return &m_variables.back();
}

bool AnimationBlueprintDocument::RemoveVariable(u64 id) {
    if (id == 0) return false;
    for (const auto& graph : m_graphs) {
        for (const auto& node : graph.graph.Nodes()) {
            const auto reference = node.properties.find("variableId");
            if (reference != node.properties.end() && static_cast<u64>(reference->second.AsInt()) == id)
                return false;
        }
    }
    const auto previous = m_variables.size();
    std::erase_if(m_variables, [id](const auto& variable) { return variable.id == id; });
    return previous != m_variables.size();
}

bool AnimationBlueprintDocument::RenameVariable(u64 id, std::string name, std::string* error) {
    auto fail = [error](const char* message) { if (error) *error = message; return false; };
    auto* variable = FindVariable(id);
    if (!variable) return fail("Animation variable does not exist.");
    if (!ValidVariableName(name))
        return fail("Animation variable names must start with a letter or underscore and contain at most 64 letters, digits, or underscores.");
    if (const auto* duplicate = FindVariable(name); duplicate && duplicate->id != id)
        return fail("Animation variable names must be unique.");
    variable->name = std::move(name);
    for (auto& graph : m_graphs) {
        for (const auto& savedNode : graph.graph.Nodes()) {
            auto* node = graph.graph.Find(savedNode.id);
            const auto reference = node->properties.find("variableId");
            if (reference != node->properties.end() && static_cast<u64>(reference->second.AsInt()) == id)
                node->properties["name"] = MaterialGraph::PropertyValue(variable->name);
        }
    }
    if (error) error->clear();
    return true;
}

bool AnimationBlueprintDocument::SetVariableDefault(u64 id, MaterialGraph::PropertyValue value,
                                                     std::string* error) {
    auto fail = [error](const char* message) { if (error) *error = message; return false; };
    auto* variable = FindVariable(id);
    if (!variable) return fail("Animation variable does not exist.");
    const bool matches = (variable->type == AnimationVariableType::Boolean && value.IsBool()) ||
                         (variable->type == AnimationVariableType::Integer && value.IsInt()) ||
                         (variable->type == AnimationVariableType::Float && value.IsFloat());
    if (!matches) return fail("Animation variable default value does not match its type.");
    variable->defaultValue = std::move(value);
    for (auto& graph : m_graphs) {
        for (const auto& savedNode : graph.graph.Nodes()) {
            auto* node = graph.graph.Find(savedNode.id);
            const auto reference = node->properties.find("variableId");
            if (reference != node->properties.end() && static_cast<u64>(reference->second.AsInt()) == id)
                node->properties["defaultValue"] = variable->defaultValue;
        }
    }
    if (error) error->clear();
    return true;
}

AnimationBlueprintGraph* AnimationBlueprintDocument::FindGraph(u64 id) noexcept {
    auto it = std::find_if(m_graphs.begin(), m_graphs.end(), [id](const auto& g) { return g.id == id; });
    return it == m_graphs.end() ? nullptr : &*it;
}
const AnimationBlueprintGraph* AnimationBlueprintDocument::FindGraph(u64 id) const noexcept {
    auto it = std::find_if(m_graphs.begin(), m_graphs.end(), [id](const auto& g) { return g.id == id; });
    return it == m_graphs.end() ? nullptr : &*it;
}
AnimationBlueprintGraph* AnimationBlueprintDocument::FindOwnedGraph(
    u64 parent, MaterialGraph::NodeId owner, AnimationBlueprintGraphKind kind) noexcept {
    auto it = std::find_if(m_graphs.begin(), m_graphs.end(), [=](const auto& g) {
        return g.parentId == parent && g.ownerNodeId == owner && g.kind == kind;
    });
    return it == m_graphs.end() ? nullptr : &*it;
}
const AnimationBlueprintGraph* AnimationBlueprintDocument::FindOwnedGraph(
    u64 parent, MaterialGraph::NodeId owner, AnimationBlueprintGraphKind kind) const noexcept {
    auto it = std::find_if(m_graphs.begin(), m_graphs.end(), [=](const auto& g) {
        return g.parentId == parent && g.ownerNodeId == owner && g.kind == kind;
    });
    return it == m_graphs.end() ? nullptr : &*it;
}

AnimationBlueprintGraph* AnimationBlueprintDocument::CreateOwnedGraph(
    u64 parent, MaterialGraph::NodeId owner, AnimationBlueprintGraphKind kind, std::string name) {
    auto* parentGraph = FindGraph(parent);
    if (!parentGraph || owner == 0 || !parentGraph->graph.Find(owner) ||
        FindOwnedGraph(parent, owner, kind)) return nullptr;
    AnimationBlueprintGraph record;
    record.id = m_nextGraphId++;
    record.parentId = parent;
    record.ownerNodeId = owner;
    record.kind = kind;
    record.name = std::move(name);
    if (kind == AnimationBlueprintGraphKind::StateMachine) {
        const auto entry = record.graph.AddNode("StateMachineEntry", {80.0f, 140.0f});
        if (auto* node = record.graph.Find(entry)) {
            node->properties["name"] = MaterialGraph::PropertyValue("Entry");
            node->properties["protected"] = MaterialGraph::PropertyValue(true);
        }
    } else if (kind == AnimationBlueprintGraphKind::StatePose) {
        if (auto* output = record.graph.Find(record.graph.OutputNode())) {
            output->type = "AnimationPoseOutput";
            output->properties["graphKind"] = MaterialGraph::PropertyValue("StatePose");
        }
    } else if (kind == AnimationBlueprintGraphKind::TransitionRule) {
        if (auto* output = record.graph.Find(record.graph.OutputNode())) {
            output->type = "TransitionResult";
            output->properties["defaultValue"] = MaterialGraph::PropertyValue(false);
            output->properties["graphKind"] = MaterialGraph::PropertyValue("TransitionRule");
        }
    }
    m_graphs.push_back(std::move(record));
    return &m_graphs.back();
}

bool AnimationBlueprintDocument::RemoveOwnedGraph(u64 parent, MaterialGraph::NodeId owner,
                                                   AnimationBlueprintGraphKind kind) {
    auto it = std::find_if(m_graphs.begin(), m_graphs.end(), [=](const auto& g) {
        return g.parentId == parent && g.ownerNodeId == owner && g.kind == kind;
    });
    if (it == m_graphs.end() || it->id == m_rootGraphId) return false;
    const u64 id = it->id;
    // Descendants are owned by the deleted definition and must not dangle.
    std::unordered_set<u64> removed{id};
    bool grew = true;
    while (grew) {
        grew = false;
        for (const auto& g : m_graphs)
            if (removed.contains(g.parentId) && removed.insert(g.id).second) grew = true;
    }
    std::erase_if(m_graphs, [&](const auto& g) { return removed.contains(g.id); });
    return true;
}

bool AnimationBlueprintDocument::Validate(std::string* error) const {
    auto fail = [error](const char* message) { if (error) *error = message; return false; };
    if (m_graphs.empty() || !FindGraph(m_rootGraphId)) return fail("Animation Blueprint has no root graph.");
    std::unordered_set<u64> ids;
    std::unordered_set<u64> ownerKeys;
    for (const auto& record : m_graphs) {
        if (record.id == 0 || !ids.insert(record.id).second) return fail("Animation Blueprint graph IDs must be unique and non-zero.");
        if (!std::isfinite(record.zoom) || record.zoom <= 0.0f ||
            !std::isfinite(record.panX) || !std::isfinite(record.panY))
            return fail("Animation Blueprint graph view settings are invalid.");
        if (record.id == m_rootGraphId) {
            if (record.parentId != 0 || record.ownerNodeId != 0 || record.kind != AnimationBlueprintGraphKind::Animation)
                return fail("Animation Blueprint root graph ownership is invalid.");
            continue;
        }
        const auto* parent = FindGraph(record.parentId);
        if (!parent || record.ownerNodeId == 0 || !parent->graph.Find(record.ownerNodeId))
            return fail("Animation Blueprint contains a graph with a missing owner.");
        const u64 ownerKey = record.parentId * 0x9e3779b97f4a7c15ull ^ record.ownerNodeId ^
                             (static_cast<u64>(record.kind) << 57);
        if (!ownerKeys.insert(ownerKey).second) return fail("An animation node owns duplicate graphs of the same type.");
        if (record.kind == AnimationBlueprintGraphKind::StateMachine) {
            usize entries = 0;
            for (const auto& node : record.graph.Nodes()) if (node.type == "StateMachineEntry") ++entries;
            if (entries != 1) return fail("Each state machine must contain exactly one Entry node.");
        }
    }
    if (m_nextGraphId == 0 || m_nextGraphId <= std::max_element(m_graphs.begin(), m_graphs.end(),
            [](const auto& a, const auto& b) { return a.id < b.id; })->id)
        return fail("Animation Blueprint next graph ID is not ahead of existing graph IDs.");
    std::unordered_set<u64> variableIds;
    std::unordered_set<std::string> variableNames;
    for (const auto& variable : m_variables) {
        if (variable.id == 0 || !variableIds.insert(variable.id).second)
            return fail("Animation Blueprint variable IDs must be unique and non-zero.");
        if (!ValidVariableName(variable.name) || !variableNames.insert(variable.name).second)
            return fail("Animation Blueprint variable names must be valid and unique.");
        if (!VariableDefaultMatches(variable))
            return fail("Animation Blueprint variable default value does not match its type.");
    }
    if (m_nextVariableId == 0 || (!m_variables.empty() &&
        m_nextVariableId <= std::max_element(m_variables.begin(), m_variables.end(),
            [](const auto& a, const auto& b) { return a.id < b.id; })->id))
        return fail("Animation Blueprint next variable ID is not ahead of existing variable IDs.");
    if (error) error->clear();
    return true;
}

void AnimationBlueprintDocument::NormalizeStateMachineTransitionPins() {
    for (auto& record : m_graphs) {
        if (record.kind != AnimationBlueprintGraphKind::StateMachine) continue;
        std::unordered_map<MaterialGraph::NodeId, u32> nextTransitionPin;
        const std::vector<MaterialGraph::Link> links = record.graph.Links();
        for (const auto& link : links) {
            const auto* from = record.graph.Find(link.from.node);
            const auto* to = record.graph.Find(link.to.node);
            if (!from || !to || from->type != "Transition" || to->type != "AnimationState") continue;
            const u32 pin = nextTransitionPin[to->id]++ + 1;
            record.graph.RetargetLink(link.from, link.to, {to->id, pin});
        }
    }
}

std::string AnimationBlueprintDocument::ToJsonText() const {
    SerialValue root = SerialValue::MakeObject();
    root["format"] = "LumaAnimationBlueprint";
    root["version"] = static_cast<i64>(kVersion);
    root["rootGraphId"] = static_cast<i64>(m_rootGraphId);
    root["nextGraphId"] = static_cast<i64>(m_nextGraphId);
    root["nextVariableId"] = static_cast<i64>(m_nextVariableId);
    SerialValue variables = SerialValue::MakeArray();
    for (const auto& variable : m_variables) {
        SerialValue value = SerialValue::MakeObject();
        value["id"] = static_cast<i64>(variable.id);
        value["name"] = variable.name;
        value["type"] = VariableTypeName(variable.type);
        switch (variable.type) {
        case AnimationVariableType::Boolean: value["default"] = variable.defaultValue.AsBool(); break;
        case AnimationVariableType::Integer: value["default"] = variable.defaultValue.AsInt(); break;
        case AnimationVariableType::Float: value["default"] = variable.defaultValue.AsFloat(); break;
        }
        variables.PushBack(std::move(value));
    }
    root["variables"] = std::move(variables);
    SerialValue graphs = SerialValue::MakeArray();
    for (const auto& graph : m_graphs) {
        SerialValue record = SerialValue::MakeObject();
        record["id"] = static_cast<i64>(graph.id);
        record["parentId"] = static_cast<i64>(graph.parentId);
        record["ownerNodeId"] = static_cast<i64>(graph.ownerNodeId);
        record["kind"] = KindName(graph.kind);
        record["name"] = graph.name;
        record["zoom"] = graph.zoom;
        record["panX"] = graph.panX;
        record["panY"] = graph.panY;
        std::string graphError;
        auto graphValue = ParseJson(Material::GraphToJsonText(graph.graph), &graphError);
        if (!graphValue) return {};
        record["graph"] = std::move(*graphValue);
        graphs.PushBack(std::move(record));
    }
    root["graphs"] = std::move(graphs);
    return WriteJson(root);
}

bool AnimationBlueprintDocument::FromJsonText(std::string_view text,
                                               AnimationBlueprintDocument& out,
                                               std::string* error) {
    auto parsed = ParseJson(text, error);
    if (!parsed || !parsed->IsObject()) return false;
    const SerialValue* format = parsed->Find("format");
    if (!format) {
        // Version-zero LABG assets were a raw MaterialGraph JSON object.
        MaterialGraph::Graph legacy;
        if (!Material::GraphFromJsonText(text, legacy, error)) return false;
        out = AnimationBlueprintDocument(std::move(legacy));
        if (error) error->clear();
        return true;
    }
    if (format->AsString() != "LumaAnimationBlueprint") {
        if (error) *error = "File is not a Luma Animation Blueprint.";
        return false;
    }
    const auto* version = parsed->Find("version");
    if (!version || (version->AsInt() != 1 && version->AsInt() != kVersion)) {
        if (error) *error = "Unsupported Luma Animation Blueprint document version.";
        return false;
    }
    const auto* graphs = parsed->Find("graphs");
    if (!graphs || !graphs->IsArray() || graphs->Size() == 0) {
        if (error) *error = "Animation Blueprint document has no graph definitions.";
        return false;
    }
    AnimationBlueprintDocument result;
    result.m_graphs.clear();
    result.m_rootGraphId = static_cast<u64>(parsed->Find("rootGraphId") ? parsed->Find("rootGraphId")->AsInt() : 0);
    result.m_nextGraphId = static_cast<u64>(parsed->Find("nextGraphId") ? parsed->Find("nextGraphId")->AsInt() : 0);
    result.m_nextVariableId = static_cast<u64>(parsed->Find("nextVariableId")
        ? parsed->Find("nextVariableId")->AsInt() : 1);
    if (const auto* variables = parsed->Find("variables")) {
        if (!variables->IsArray()) {
            if (error) *error = "Animation Blueprint variables must be an array.";
            return false;
        }
        for (const auto& value : variables->Elements()) {
            AnimationBlueprintVariable variable;
            const auto* id = value.Find("id");
            const auto* name = value.Find("name");
            const auto* type = value.Find("type");
            const auto* defaultValue = value.Find("default");
            if (!value.IsObject() || !id || !name || !type || !defaultValue || id->AsInt() <= 0 ||
                !ParseVariableType(type->AsString(), variable.type)) {
                if (error) *error = "Animation Blueprint variable record is malformed.";
                return false;
            }
            variable.id = static_cast<u64>(id->AsInt());
            variable.name = name->AsString();
            switch (variable.type) {
            case AnimationVariableType::Boolean:
                variable.defaultValue = MaterialGraph::PropertyValue(defaultValue->AsBool()); break;
            case AnimationVariableType::Integer:
                variable.defaultValue = MaterialGraph::PropertyValue(defaultValue->AsInt()); break;
            case AnimationVariableType::Float:
                variable.defaultValue = MaterialGraph::PropertyValue(defaultValue->AsFloat()); break;
            }
            result.m_variables.push_back(std::move(variable));
        }
    }
    for (const auto& value : graphs->Elements()) {
        AnimationBlueprintGraph record;
        const auto* kind = value.Find("kind");
        const auto* graph = value.Find("graph");
        if (!value.IsObject() || !kind || !graph ||
            !ParseKind(kind->AsString(), record.kind) || !ReadGraphValue(*graph, record.graph, error)) {
            if (error && error->empty()) *error = "Animation Blueprint graph record is malformed.";
            return false;
        }
        auto readInt = [&](const char* key) -> u64 {
            const auto* item = value.Find(key);
            return item && item->AsInt() >= 0 ? static_cast<u64>(item->AsInt()) : 0;
        };
        record.id = readInt("id");
        record.parentId = readInt("parentId");
        record.ownerNodeId = readInt("ownerNodeId");
        record.name = value.Find("name") ? value.Find("name")->AsString() : std::string{};
        record.zoom = static_cast<f32>(value.Find("zoom") ? value.Find("zoom")->AsFloat(1.0) : 1.0);
        record.panX = static_cast<f32>(value.Find("panX") ? value.Find("panX")->AsFloat() : 0.0);
        record.panY = static_cast<f32>(value.Find("panY") ? value.Find("panY")->AsFloat() : 0.0);
        result.m_graphs.push_back(std::move(record));
    }
    result.NormalizeStateMachineTransitionPins();
    if (!result.Validate(error)) return false;
    out = std::move(result);
    return true;
}

} // namespace Luma
