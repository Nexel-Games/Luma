#include "Luma/XGraph/Graph/XGraphSerializer.h"

#include <fstream>
#include <sstream>

#include "Luma/Serialization/Json.h"
#include "Luma/XGraph/Core/XGraphNodeFactory.h"

namespace Luma::XGraph {

namespace {

const SerialValue& Field(const SerialValue& obj, std::string_view key) {
    static const SerialValue kNull;
    if (const SerialValue* v = obj.Find(key)) return *v;
    return kNull;
}

SerialValue PinToSerial(const PinInstance& p) {
    SerialValue obj = SerialValue::MakeObject();
    obj["pinId"] = SerialValue(static_cast<i64>(p.pinId));
    obj["definitionId"] = SerialValue(p.definitionId);
    obj["name"] = SerialValue(p.name);
    obj["typeId"] = SerialValue(p.typeId);
    if (!p.resolvedTypeId.empty()) obj["resolvedTypeId"] = SerialValue(p.resolvedTypeId);
    obj["container"] = SerialValue(std::string(ToString(p.containerKind)));
    obj["isExec"] = SerialValue(p.isExec);
    obj["isDynamic"] = SerialValue(p.isDynamic);
    if (!p.defaultValue.IsNull()) obj["defaultValue"] = p.defaultValue;
    return obj;
}

PinInstance PinFromSerial(const SerialValue& v, PinDirection dir) {
    PinInstance p;
    p.pinId = static_cast<PinId>(Field(v, "pinId").AsInt(0));
    p.definitionId = Field(v, "definitionId").AsString();
    p.name = Field(v, "name").AsString();
    p.displayName = p.name;
    p.direction = dir;
    p.typeId = Field(v, "typeId").AsString("Any");
    p.resolvedTypeId = Field(v, "resolvedTypeId").AsString();
    p.isExec = Field(v, "isExec").AsBool(p.typeId == "Exec");
    p.isDynamic = Field(v, "isDynamic").AsBool(false);
    p.classification = p.isExec ? PinClassification::Execution : PinClassification::Data;
    p.allowMultipleLinks = (dir == PinDirection::Output && !p.isExec) || (dir == PinDirection::Input && p.isExec);
    if (const auto* dv = v.Find("defaultValue")) p.defaultValue = *dv;
    return p;
}

SerialValue NodeToSerial(const NodeInstance& n) {
    if (n.isUnresolved && !n.unresolvedRawData.IsNull()) {
        // Preserve unknown nodes losslessly!
        return n.unresolvedRawData;
    }
    SerialValue obj = SerialValue::MakeObject();
    obj["nodeId"] = SerialValue(static_cast<i64>(n.nodeId));
    obj["nodeTypeId"] = SerialValue(n.nodeTypeId);
    obj["schemaVersion"] = SerialValue(static_cast<i64>(n.schemaVersion));
    obj["displayTitle"] = SerialValue(n.displayTitle);
    obj["x"] = SerialValue(static_cast<f64>(n.position.x));
    obj["y"] = SerialValue(static_cast<f64>(n.position.y));
    obj["w"] = SerialValue(static_cast<f64>(n.size.x));
    obj["h"] = SerialValue(static_cast<f64>(n.size.y));
    obj["enabled"] = SerialValue(n.enabled);
    obj["compactMode"] = SerialValue(n.compactMode);
    if (!n.comment.empty()) obj["comment"] = SerialValue(n.comment);

    SerialValue inArr = SerialValue::MakeArray();
    for (const auto& p : n.inputs) inArr.PushBack(PinToSerial(p));
    obj["inputs"] = std::move(inArr);

    SerialValue outArr = SerialValue::MakeArray();
    for (const auto& p : n.outputs) outArr.PushBack(PinToSerial(p));
    obj["outputs"] = std::move(outArr);

    SerialValue props = SerialValue::MakeObject();
    for (const auto& [k, val] : n.properties) {
        props[k] = val;
    }
    obj["properties"] = std::move(props);
    return obj;
}

}  // namespace

SerialValue GraphSerializer::ToSerial(const Graph& graph) {
    SerialValue root = SerialValue::MakeObject();
    root["schemaVersion"] = SerialValue(static_cast<i64>(graph.SchemaVersion()));
    root["graphId"] = SerialValue(static_cast<i64>(graph.Id()));
    root["name"] = SerialValue(graph.Name());
    root["context"] = SerialValue(std::string(ToString(graph.Context())));

    SerialValue vars = SerialValue::MakeArray();
    for (const auto& v : graph.Variables()) {
        SerialValue vo = SerialValue::MakeObject();
        vo["id"] = SerialValue(static_cast<i64>(v.id));
        vo["name"] = SerialValue(v.name);
        vo["typeId"] = SerialValue(v.typeId);
        vo["isPublic"] = SerialValue(v.isPublic);
        vo["defaultValue"] = v.defaultValue;
        vars.PushBack(std::move(vo));
    }
    root["variables"] = std::move(vars);

    SerialValue funcs = SerialValue::MakeArray();
    for (const auto& f : graph.Functions()) {
        SerialValue fo = SerialValue::MakeObject();
        fo["id"] = SerialValue(static_cast<i64>(f.id));
        fo["name"] = SerialValue(f.name);
        fo["isPure"] = SerialValue(f.isPure);
        fo["subgraphId"] = SerialValue(static_cast<i64>(f.subgraphId));
        funcs.PushBack(std::move(fo));
    }
    root["functions"] = std::move(funcs);

    SerialValue nodes = SerialValue::MakeArray();
    for (const auto& n : graph.Nodes()) {
        nodes.PushBack(NodeToSerial(*n));
    }
    root["nodes"] = std::move(nodes);

    SerialValue links = SerialValue::MakeArray();
    for (const auto& l : graph.Links()) {
        SerialValue lo = SerialValue::MakeObject();
        lo["linkId"] = SerialValue(static_cast<i64>(l.linkId));
        lo["fromNode"] = SerialValue(static_cast<i64>(l.fromNodeId));
        lo["fromPin"] = SerialValue(static_cast<i64>(l.fromPinId));
        lo["toNode"] = SerialValue(static_cast<i64>(l.toNodeId));
        lo["toPin"] = SerialValue(static_cast<i64>(l.toPinId));
        links.PushBack(std::move(lo));
    }
    root["links"] = std::move(links);

    SerialValue subs = SerialValue::MakeArray();
    for (const auto& sg : graph.Subgraphs()) {
        subs.PushBack(ToSerial(*sg));
    }
    root["subgraphs"] = std::move(subs);
    return root;
}

bool GraphSerializer::FromSerial(const SerialValue& root, const NodeRegistry& registry,
                                 Graph& outGraph, DiagnosticLog* diagnostics) {
    if (!root.IsObject()) {
        if (diagnostics) diagnostics->Error("XG_SER_INVALID", "Serialized graph root is not an object.");
        return false;
    }

    GraphId gid = static_cast<GraphId>(Field(root, "graphId").AsInt(1));
    std::string gname = Field(root, "name").AsString("MainGraph");
    outGraph = Graph(gid, std::move(gname), GraphContextKind::GameplayEventGraph);
    outGraph.SetSchemaVersion(static_cast<i32>(Field(root, "schemaVersion").AsInt(Graph::kCurrentSchemaVersion)));

    const auto& vars = Field(root, "variables");
    if (vars.IsArray()) {
        for (const auto& vo : vars.Elements()) {
            outGraph.AddVariable(Field(vo, "name").AsString("Var"),
                                 Field(vo, "typeId").AsString("Float"),
                                 Field(vo, "defaultValue"));
        }
    }

    const auto& nodes = Field(root, "nodes");
    if (nodes.IsArray()) {
        for (const auto& no : nodes.Elements()) {
            NodeId nid = static_cast<NodeId>(Field(no, "nodeId").AsInt(0));
            std::string typeId = Field(no, "nodeTypeId").AsString();
            Math::Vec2 pos{static_cast<f32>(Field(no, "x").AsFloat(0.0)),
                           static_cast<f32>(Field(no, "y").AsFloat(0.0))};

            PinId dummyPin = 1;
            auto inst = NodeFactory::CreateNode(registry, typeId, gid, nid, dummyPin, pos, diagnostics);
            inst->size = {static_cast<f32>(Field(no, "w").AsFloat(0.0)),
                          static_cast<f32>(Field(no, "h").AsFloat(0.0))};
            inst->enabled = Field(no, "enabled").AsBool(true);
            inst->compactMode = Field(no, "compactMode").AsBool(false);
            inst->comment = Field(no, "comment").AsString();
            inst->schemaVersion = static_cast<i32>(Field(no, "schemaVersion").AsInt(1));

            if (inst->isUnresolved) {
                inst->unresolvedRawData = no;
            }

            // Restore serialized pins so stable PinIds and dynamic pins are preserved.
            const auto& inArr = Field(no, "inputs");
            if (inArr.IsArray() && !inArr.Elements().empty()) {
                inst->inputs.clear();
                for (const auto& po : inArr.Elements()) {
                    inst->inputs.push_back(PinFromSerial(po, PinDirection::Input));
                }
            }
            const auto& outArr = Field(no, "outputs");
            if (outArr.IsArray() && !outArr.Elements().empty()) {
                inst->outputs.clear();
                for (const auto& po : outArr.Elements()) {
                    inst->outputs.push_back(PinFromSerial(po, PinDirection::Output));
                }
            }

            const auto& props = Field(no, "properties");
            if (props.IsObject()) {
                for (const auto& [k, v] : props.Members()) {
                    inst->properties[k] = v;
                }
            }

            outGraph.AddExistingNode(std::move(inst));
        }
    }

    const auto& links = Field(root, "links");
    if (links.IsArray()) {
        for (const auto& lo : links.Elements()) {
            PinId fp = static_cast<PinId>(Field(lo, "fromPin").AsInt(0));
            PinId tp = static_cast<PinId>(Field(lo, "toPin").AsInt(0));
            outGraph.Connect(fp, tp, diagnostics);
        }
    }

    const auto& subs = Field(root, "subgraphs");
    if (subs.IsArray()) {
        for (const auto& so : subs.Elements()) {
            Graph* sg = outGraph.AddSubgraph(Field(so, "name").AsString("Subgraph"),
                                             GraphContextKind::FunctionGraph);
            FromSerial(so, registry, *sg, diagnostics);
        }
    }
    return true;
}

std::string GraphSerializer::ToJson(const Graph& graph, bool pretty) {
    return WriteJson(ToSerial(graph), pretty);
}

bool GraphSerializer::FromJson(std::string_view jsonText, const NodeRegistry& registry,
                               Graph& outGraph, DiagnosticLog* diagnostics) {
    std::string err;
    auto parsed = ParseJson(jsonText, &err);
    if (!parsed) {
        if (diagnostics) diagnostics->Error("XG_SER_PARSE", "JSON parse error: " + err);
        return false;
    }
    return FromSerial(*parsed, registry, outGraph, diagnostics);
}

bool GraphSerializer::SaveToFile(const Graph& graph, std::string_view path, std::string* outError) {
    std::ofstream ofs(std::string(path), std::ios::binary);
    if (!ofs) {
        if (outError) *outError = "Failed to open file for writing: " + std::string(path);
        return false;
    }
    ofs << ToJson(graph, true);
    return ofs.good();
}

bool GraphSerializer::LoadFromFile(std::string_view path, const NodeRegistry& registry,
                                   Graph& outGraph, DiagnosticLog* diagnostics) {
    std::ifstream ifs(std::string(path), std::ios::binary);
    if (!ifs) {
        if (diagnostics) {
            diagnostics->Error("XG_SER_IO", "Failed to open file: " + std::string(path));
        }
        return false;
    }
    std::ostringstream oss;
    oss << ifs.rdbuf();
    return FromJson(oss.str(), registry, outGraph, diagnostics);
}

}  // namespace Luma::XGraph
