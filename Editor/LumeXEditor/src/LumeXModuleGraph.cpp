#include "Luma/LumeXEditor/LumeXEditor.h"

#include <algorithm>
#include <any>
#include <set>

#include "LumeXEditorInternal.h"
#include "Luma/Serialization/Json.h"

namespace Luma {

class LumeXEditor::ModuleGraphModel final : public GraphEditor::IGraphModel {
public:
    explicit ModuleGraphModel(LumeXEditor& editor) : e(editor) {}

    std::vector<GraphEditor::NodeView> Nodes() const override {
        std::vector<GraphEditor::NodeView> nodes;
        const auto* em = e.SelectedEmitter();
        if (!em) return nodes;
        const auto& g = e.m_graphs[static_cast<usize>(e.m_selection.emitter)];
        GraphEditor::NodeView output;
        output.id = 1;
        output.title = "Emitter Output";
        output.subtitle = em->name;
        output.position = {680, 60};
        output.removable = false;
        output.headerColor = Slate::Color::RGB(115, 70, 30);
        for (const auto& module : em->modules)
            output.inputs.push_back({module.type, Slate::Color::RGB(238, 155, 47), "Module execution"});
        nodes.push_back(std::move(output));
        for (usize i = 0; i < em->modules.size(); ++i) {
            const auto& module = em->modules[i];
            const ModuleDef* def = FindModuleDef(module.type);
            GraphEditor::NodeView node;
            node.id = i + 2;
            node.title = def ? def->label : module.type;
            node.subtitle = def ? def->category : "Module";
            node.position = i < g.modulePositions.size() ? g.modulePositions[i]
                                                           : Slate::Vec2{260, static_cast<f32>(i) * 88};
            node.headerColor = Slate::Color::RGB(110, 65, 23);
            node.outputs.push_back({"Module", Slate::Color::RGB(238, 155, 47), "Connect to emitter output"});
            if (def) for (const auto& p : def->params)
                node.inputs.push_back({p.label, Slate::Color::RGB(128, 190, 105), p.key,
                                       FormatFloat(ModuleValue(module, p.key, p.def), 2)});
            nodes.push_back(std::move(node));
        }
        return nodes;
    }

    std::vector<GraphEditor::LinkView> Links() const override {
        std::vector<GraphEditor::LinkView> links;
        const auto* em = e.SelectedEmitter();
        if (!em) return links;
        const auto& g = e.m_graphs[static_cast<usize>(e.m_selection.emitter)];
        for (usize i = 0; i < em->modules.size(); ++i)
            if (i >= g.moduleConnected.size() || g.moduleConnected[i])
                links.push_back({{i + 2, GraphEditor::PinDir::Output, 0},
                                 {1, GraphEditor::PinDir::Input, static_cast<u32>(i)},
                                 Slate::Color::RGB(238, 155, 47)});
        return links;
    }

    GraphEditor::ConnectCheck CanConnect(GraphEditor::PinKey out,
                                          GraphEditor::PinKey in) const override {
        const auto* em = e.SelectedEmitter();
        if (!em || out.dir != GraphEditor::PinDir::Output || in.dir != GraphEditor::PinDir::Input ||
            in.node != 1 || out.node < 2 || out.index != 0 ||
            out.node - 2 >= em->modules.size() || in.index != out.node - 2)
            return {GraphEditor::ConnectResponse::Disallow, "Connect a module to its emitter input"};
        return {GraphEditor::ConnectResponse::Make, "Connect module"};
    }
    bool Connect(GraphEditor::PinKey out, GraphEditor::PinKey in) override {
        if (!CanConnect(out, in).Allowed()) return false;
        auto& g = e.m_graphs[static_cast<usize>(e.m_selection.emitter)];
        g.moduleConnected[static_cast<usize>(out.node - 2)] = true;
        e.MarkDirty(); e.Compile();
        return true;
    }
    void BreakLinks(GraphEditor::PinKey pin) override {
        auto* em = e.SelectedEmitter();
        if (!em) return;
        auto& g = e.m_graphs[static_cast<usize>(e.m_selection.emitter)];
        if (pin.dir == GraphEditor::PinDir::Output && pin.node < 2) return;
        if (pin.dir == GraphEditor::PinDir::Input && pin.node != 1) return;
        const usize i = pin.dir == GraphEditor::PinDir::Output ? static_cast<usize>(pin.node - 2) : pin.index;
        if (i < em->modules.size()) { g.moduleConnected[i] = false; e.MarkDirty(); e.Compile(); }
    }
    void SetPosition(GraphEditor::NodeId id, Slate::Vec2 p) override {
        if (id < 2 || !e.SelectedEmitter()) return;
        auto& g = e.m_graphs[static_cast<usize>(e.m_selection.emitter)];
        if (id - 2 < g.modulePositions.size()) {
            g.modulePositions[static_cast<usize>(id - 2)] = p;
            e.m_dirty = true;
        }
    }
    bool RemoveNode(GraphEditor::NodeId id) override {
        if (id < 2 || !e.SelectedEmitter() || id - 2 >= e.SelectedEmitter()->modules.size()) return false;
        e.RemoveModule(e.m_selection.emitter, static_cast<int>(id - 2));
        return true;
    }
    std::vector<GraphEditor::GraphAction> Actions(const GraphEditor::PinKey* from) const override {
        if (from && from->dir != GraphEditor::PinDir::Input) return {};
        std::vector<GraphEditor::GraphAction> actions;
        for (const auto& def : ModuleCatalog()) actions.push_back({def.id, def.category, def.label});
        return actions;
    }
    GraphEditor::NodeId Spawn(const std::string& action, Slate::Vec2 p) override {
        if (!e.SelectedEmitter() || !FindModuleDef(action)) return 0;
        const int emitter = e.m_selection.emitter;
        e.AddModule(emitter, action);
        auto& g = e.m_graphs[static_cast<usize>(emitter)];
        g.modulePositions.back() = p;
        return g.modulePositions.size() + 1;
    }
    GraphEditor::NodeId AddReroute(Slate::Vec2) override { return 0; }
    GraphEditor::NodeId AddComment(Slate::Vec2, Slate::Vec2, std::string) override { return 0; }
    bool SetInlineValue(GraphEditor::PinKey pin, const std::string& text) override {
        auto* em = e.SelectedEmitter();
        if (!em || pin.node < 2 || pin.dir != GraphEditor::PinDir::Input ||
            pin.node - 2 >= em->modules.size()) return false;
        auto& module = em->modules[static_cast<usize>(pin.node - 2)];
        const auto* def = FindModuleDef(module.type);
        if (!def || pin.index >= def->params.size()) return false;
        try {
            const auto& p = def->params[pin.index];
            const f32 value = std::clamp(std::stof(text), p.min, p.max);
            SetModuleValue(module, p.key, p.integer ? std::round(value) : value);
            e.MarkDirty(); e.Compile();
            return true;
        } catch (...) { return false; }
    }
    std::any Snapshot() const override { return e.SaveDocument(); }
    void Restore(const std::any& value) override {
        if (const auto* document = std::any_cast<SerialValue>(&value)) e.RestoreDocument(*document);
    }
    std::string Copy(const std::vector<GraphEditor::NodeId>& ids) const override {
        const auto* em = e.SelectedEmitter();
        if (!em) return {};
        SerialValue copy = SerialValue::MakeArray();
        const auto& g = e.m_graphs[static_cast<usize>(e.m_selection.emitter)];
        for (auto id : ids) {
            if (id < 2 || id - 2 >= em->modules.size()) continue;
            const usize i = static_cast<usize>(id - 2);
            SerialValue node = SerialValue::MakeObject();
            node["type"] = em->modules[i].type;
            node["enabled"] = em->modules[i].enabled;
            node["connected"] = g.moduleConnected[i];
            node["x"] = static_cast<f64>(g.modulePositions[i].x);
            node["y"] = static_cast<f64>(g.modulePositions[i].y);
            SerialValue values = SerialValue::MakeObject();
            for (const auto& [key, v] : em->modules[i].values) values[key] = static_cast<f64>(v);
            node["values"] = std::move(values);
            copy.PushBack(std::move(node));
        }
        return WriteJson(copy);
    }
    std::vector<GraphEditor::NodeId> Paste(const std::string& text, Slate::Vec2 p) override {
        std::vector<GraphEditor::NodeId> ids;
        auto parsed = ParseJson(text);
        if (!parsed || !parsed->IsArray() || !e.SelectedEmitter()) return ids;
        f32 x0 = 0, y0 = 0;
        if (parsed->Size()) {
            if (const auto* x = parsed->At(0).Find("x")) x0 = static_cast<f32>(x->AsFloat());
            if (const auto* y = parsed->At(0).Find("y")) y0 = static_cast<f32>(y->AsFloat());
        }
        const int emitter = e.m_selection.emitter;
        for (usize i = 0; i < parsed->Size(); ++i) {
            const auto& node = parsed->At(i);
            const auto* type = node.Find("type");
            if (!type || !FindModuleDef(type->AsString())) continue;
            e.AddModule(emitter, type->AsString());
            auto& module = e.m_asset.emitters[static_cast<usize>(emitter)].modules.back();
            if (const auto* enabled = node.Find("enabled")) module.enabled = enabled->AsBool(true);
            if (const auto* values = node.Find("values"); values && values->IsObject()) {
                const auto* def = FindModuleDef(module.type);
                for (const auto& param : def->params)
                    if (const auto* value = values->Find(param.key))
                        SetModuleValue(module, param.key, static_cast<f32>(value->AsFloat()));
            }
            auto& g = e.m_graphs[static_cast<usize>(emitter)];
            g.moduleConnected.back() = node.Find("connected") ? node.Find("connected")->AsBool(true) : true;
            const auto* x = node.Find("x");
            const auto* y = node.Find("y");
            g.modulePositions.back() = {p.x + (x ? static_cast<f32>(x->AsFloat()) : x0) - x0,
                                        p.y + (y ? static_cast<f32>(y->AsFloat()) : y0) - y0};
            ids.push_back(g.modulePositions.size() + 1);
        }
        if (!ids.empty()) { e.MarkDirty(); e.Compile(); }
        return ids;
    }
private:
    LumeXEditor& e;
};

LumeXEditor::~LumeXEditor() = default;

void LumeXEditor::InitializeModuleGraph() {
    m_graphModel = std::make_unique<ModuleGraphModel>(*this);
    m_graphController = std::make_unique<GraphEditor::GraphController>(*m_graphModel);
    m_graphWidget = std::make_unique<GraphEditor::GraphEditorWidget>(*m_graphController, "lumex.graph");
    m_graphWidget->SetWatermark("LUMA FX");
    m_graphController->onSelectionChanged = [this] {
        if (m_graphController->Sel().Nodes().empty()) return;
        const auto id = *m_graphController->Sel().Nodes().begin();
        if (id >= 2) SelectModule(m_selection.emitter, static_cast<int>(id - 2));
        else SelectEmitter(m_selection.emitter);
    };
}

} // namespace Luma
