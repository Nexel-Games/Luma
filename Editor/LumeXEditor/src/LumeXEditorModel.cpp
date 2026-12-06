#include "Luma/LumeXEditor/LumeXEditor.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>

#include "LumeXEditorInternal.h"
#include "Luma/LumeX/Settings/LumeXProjectSettings.h"
#include "Luma/Serialization/Json.h"

namespace Luma {

using Slate::Color;
using Slate::Rect;
using Slate::Vec2;

// ---------------------------------------------------------------------------
// Module catalog
// ---------------------------------------------------------------------------

namespace {

ModuleDef MakeModule(std::string id, std::string label, std::string category,
                     std::initializer_list<ModuleParamDef> params) {
    ModuleDef m;
    m.id = std::move(id);
    m.label = std::move(label);
    m.category = std::move(category);
    m.params.assign(params.begin(), params.end());
    return m;
}

std::vector<ModuleDef> BuildModuleCatalog() {
    std::vector<ModuleDef> c;
    c.push_back(MakeModule("SpawnRate", "Spawn Rate", "Emission",
                           {{"rate", "Rate", 0.0f, 10000.0f, 25.0f, false},
                            {"probability", "Probability", 0.0f, 1.0f, 1.0f, false}}));
    c.push_back(MakeModule("SpawnBurst", "Spawn Burst", "Emission",
                           {{"time", "Time", 0.0f, 120.0f, 0.0f, false},
                            {"count", "Count", 0.0f, 100000.0f, 25.0f, true},
                            {"repeatCount", "Repeat Count", 1.0f, 1000.0f, 1.0f, true},
                            {"repeatInterval", "Repeat Interval", 0.0f, 120.0f, 1.0f, false}}));
    c.push_back(MakeModule("Lifetime", "Lifetime", "Lifecycle",
                           {{"min", "Minimum", 0.01f, 120.0f, 1.0f, false},
                            {"max", "Maximum", 0.01f, 120.0f, 2.0f, false}}));
    c.push_back(MakeModule("ShapeLocation", "Shape Location", "Location",
                           {{"shape", "Shape", 0.0f, 11.0f, 0.0f, true},
                            {"radius", "Radius", 0.0f, 200.0f, 0.5f, false},
                            {"innerRadius", "Inner Radius", 0.0f, 200.0f, 0.0f, false},
                            {"extentX", "Extent X", 0.0f, 200.0f, 1.0f, false},
                            {"extentY", "Extent Y", 0.0f, 200.0f, 1.0f, false},
                            {"extentZ", "Extent Z", 0.0f, 200.0f, 1.0f, false},
                            {"coneAngle", "Cone Angle", 0.0f, 180.0f, 25.0f, false},
                            {"surface", "Surface Only", 0.0f, 1.0f, 0.0f, true}}));
    c.push_back(MakeModule("InitialVelocity", "Initial Velocity", "Velocity",
                           {{"minX", "Min X", -200.0f, 200.0f, -0.5f, false},
                            {"minY", "Min Y", -200.0f, 200.0f, 1.0f, false},
                            {"minZ", "Min Z", -200.0f, 200.0f, -0.5f, false},
                            {"maxX", "Max X", -200.0f, 200.0f, 0.5f, false},
                            {"maxY", "Max Y", -200.0f, 200.0f, 3.0f, false},
                            {"maxZ", "Max Z", -200.0f, 200.0f, 0.5f, false}}));
    c.push_back(MakeModule("ColorOverLife", "Color over Life", "Color",
                           {{"startR", "Start R", 0.0f, 1.0f, 1.0f, false},
                            {"startG", "Start G", 0.0f, 1.0f, 1.0f, false},
                            {"startB", "Start B", 0.0f, 1.0f, 1.0f, false},
                            {"startA", "Start A", 0.0f, 1.0f, 1.0f, false},
                            {"endR", "End R", 0.0f, 1.0f, 1.0f, false},
                            {"endG", "End G", 0.0f, 1.0f, 1.0f, false},
                            {"endB", "End B", 0.0f, 1.0f, 1.0f, false},
                            {"endA", "End A", 0.0f, 1.0f, 0.0f, false}}));
    c.push_back(MakeModule("SizeOverLife", "Size over Life", "Size",
                           {{"sizeX", "Base X", 0.0f, 200.0f, 0.3f, false},
                            {"sizeY", "Base Y", 0.0f, 200.0f, 0.3f, false},
                            {"maxX", "Max X", 0.0f, 200.0f, 0.3f, false},
                            {"maxY", "Max Y", 0.0f, 200.0f, 0.3f, false}}));
    c.push_back(MakeModule("Gravity", "Gravity Force", "Forces",
                           {{"x", "X", -200.0f, 200.0f, 0.0f, false},
                            {"y", "Y", -200.0f, 200.0f, -9.81f, false},
                            {"z", "Z", -200.0f, 200.0f, 0.0f, false}}));
    c.push_back(MakeModule("Wind", "Wind Force", "Forces",
                           {{"x", "X", -200.0f, 200.0f, 0.0f, false},
                            {"y", "Y", -200.0f, 200.0f, 0.0f, false},
                            {"z", "Z", -200.0f, 200.0f, 0.0f, false}}));
    c.push_back(MakeModule("Drag", "Drag", "Forces",
                           {{"drag", "Drag", 0.0f, 50.0f, 0.1f, false}}));
    c.push_back(MakeModule("CurlNoise", "Curl Noise Force", "Forces",
                           {{"amplitude", "Amplitude", 0.0f, 200.0f, 0.0f, false},
                            {"frequency", "Frequency", 0.0f, 100.0f, 1.0f, false},
                            {"speed", "Evolution Speed", 0.0f, 20.0f, 0.0f, false}}));
    c.push_back(MakeModule("Vortex", "Vortex Force", "Forces",
                           {{"strength", "Strength", -200.0f, 200.0f, 0.0f, false}}));
    c.push_back(MakeModule("RadialForce", "Radial Force", "Forces",
                           {{"strength", "Strength", -200.0f, 200.0f, 0.0f, false}}));
    c.push_back(MakeModule("PlaneCollision", "Plane Collision", "Collision",
                           {{"planeY", "Plane Y", -200.0f, 200.0f, 0.0f, false},
                            {"restitution", "Restitution", 0.0f, 1.0f, 0.4f, false},
                            {"friction", "Friction", 0.0f, 1.0f, 0.2f, false},
                            {"kill", "Kill on Collision", 0.0f, 1.0f, 0.0f, true}}));
    c.push_back(MakeModule("Renderer", "Renderer", "Render",
                           {{"kind", "Renderer", 0.0f, 8.0f, 0.0f, true},
                            {"flipbookCols", "Flipbook Columns", 1.0f, 64.0f, 1.0f, true},
                            {"flipbookRows", "Flipbook Rows", 1.0f, 64.0f, 1.0f, true},
                            {"flipbookFps", "Flipbook FPS", 1.0f, 120.0f, 12.0f, false}}));
    c.push_back(MakeModule("Material", "Material", "Render", {}));
    return c;
}

}  // namespace

const std::vector<ModuleDef>& ModuleCatalog() {
    static const std::vector<ModuleDef> catalog = BuildModuleCatalog();
    return catalog;
}

const ModuleDef* FindModuleDef(std::string_view id) {
    for (const auto& def : ModuleCatalog()) {
        if (def.id == id) return &def;
    }
    return nullptr;
}

f32 ModuleValue(const LumeX::LumeXModuleBinding& module, std::string_view key, f32 fallback) {
    const auto it = module.values.find(std::string(key));
    return it == module.values.end() ? fallback : it->second;
}

void SetModuleValue(LumeX::LumeXModuleBinding& module, std::string_view key, f32 value) {
    module.values[std::string(key)] = value;
}

std::string FormatFloat(f32 value, int decimals) {
    std::ostringstream out;
    out.setf(std::ios::fixed);
    out.precision(decimals);
    out << value;
    return out.str();
}

std::string FormatTime(f32 seconds) {
    if (seconds < 0.0f) seconds = 0.0f;
    const int mins = static_cast<int>(seconds) / 60;
    const f32 secs = seconds - static_cast<f32>(mins * 60);
    std::ostringstream out;
    out.setf(std::ios::fixed);
    out.precision(2);
    if (mins > 0) out << mins << ":";
    if (mins > 0 && secs < 10.0f) out << "0";
    out << secs << "s";
    return out.str();
}

std::string Vec3Text(const Math::Vec3& v) {
    return "(" + FormatFloat(v.x, 2) + ", " + FormatFloat(v.y, 2) + ", " +
           FormatFloat(v.z, 2) + ")";
}

std::string Vec4Text(const Math::Vec4& v) {
    return "(" + FormatFloat(v.x, 2) + ", " + FormatFloat(v.y, 2) + ", " +
           FormatFloat(v.z, 2) + ", " + FormatFloat(v.w, 2) + ")";
}

Slate::Color ToSlateColor(const Math::Vec4& c) {
    auto to8 = [](f32 v) {
        const int i = static_cast<int>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f);
        return static_cast<u8>(i);
    };
    return Color::RGBA(to8(c.x), to8(c.y), to8(c.z), to8(c.w));
}

Math::Vec4 FromSlateColor(const Slate::Color& c) {
    return {c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, c.a / 255.0f};
}

const char* EmitterShapeName(LumeX::EmitterShape shape) {
    switch (shape) {
        case LumeX::EmitterShape::Point: return "Point";
        case LumeX::EmitterShape::Line: return "Line";
        case LumeX::EmitterShape::Circle: return "Circle";
        case LumeX::EmitterShape::Ring: return "Ring";
        case LumeX::EmitterShape::Disc: return "Disc";
        case LumeX::EmitterShape::Box: return "Box";
        case LumeX::EmitterShape::Sphere: return "Sphere";
        case LumeX::EmitterShape::Hemisphere: return "Hemisphere";
        case LumeX::EmitterShape::Cone: return "Cone";
        case LumeX::EmitterShape::Cylinder: return "Cylinder";
        case LumeX::EmitterShape::Capsule: return "Capsule";
        case LumeX::EmitterShape::Torus: return "Torus";
    }
    return "Point";
}

const char* RendererKindName(LumeX::RendererKind kind) {
    switch (kind) {
        case LumeX::RendererKind::Sprite: return "Sprite";
        case LumeX::RendererKind::Mesh: return "Mesh";
        case LumeX::RendererKind::Ribbon: return "Ribbon";
        case LumeX::RendererKind::Trail: return "Trail";
        case LumeX::RendererKind::Beam: return "Beam";
        case LumeX::RendererKind::Flipbook: return "Flipbook";
        case LumeX::RendererKind::Decal: return "Decal";
        case LumeX::RendererKind::Light: return "Light";
        case LumeX::RendererKind::Volumetric: return "Volumetric";
    }
    return "Sprite";
}

const char* SimulationTargetName(LumeX::SimulationTarget target) {
    switch (target) {
        case LumeX::SimulationTarget::Auto: return "Auto";
        case LumeX::SimulationTarget::CPU: return "CPU";
        case LumeX::SimulationTarget::GPU: return "GPU";
    }
    return "Auto";
}

const char* SimulationSpaceName(LumeX::SimulationSpace space) {
    switch (space) {
        case LumeX::SimulationSpace::Local: return "Local";
        case LumeX::SimulationSpace::World: return "World";
        case LumeX::SimulationSpace::Custom: return "Custom";
    }
    return "World";
}

// ---------------------------------------------------------------------------
// Lifecycle
// ---------------------------------------------------------------------------

LumeXEditor::LumeXEditor(LumeXEditorServices services) : m_services(std::move(services)) {
    InitializeModuleGraph();
    m_dock.AddPanel("hierarchy", "System Overview",
                    [this](Slate::Context& ui, const Rect& r) { DrawHierarchy(ui, r); });
    m_dock.AddPanel("preview", "Preview",
                    [this](Slate::Context& ui, const Rect& r) { DrawPreview(ui, r); });
    m_dock.AddPanel("graph", "Graph",
                    [this](Slate::Context& ui, const Rect& r) { DrawGraph(ui, r); });
    m_dock.AddPanel("modules", "Module Stack",
                    [this](Slate::Context& ui, const Rect& r) { DrawModuleStack(ui, r); });
    m_dock.AddPanel("assets", "Asset Browser",
                    [this](Slate::Context& ui, const Rect& r) { DrawAssetBrowser(ui, r); });
    m_dock.AddPanel("timeline", "Timeline", [this](Slate::Context& ui, const Rect& r) {
        DrawTimeline(ui, r);
    });
    m_dock.AddPanel("curves", "Curve Editor", [this](Slate::Context& ui, const Rect& r) {
        DrawCurveEditor(ui, r);
    });
    m_dock.AddPanel("parameters", "Parameters", [this](Slate::Context& ui, const Rect& r) {
        DrawParameters(ui, r);
    });
    m_dock.AddPanel("performance", "Performance", [this](Slate::Context& ui, const Rect& r) {
        DrawPerformance(ui, r);
    });
    m_dock.AddPanel("details", "Details", [this](Slate::Context& ui, const Rect& r) {
        DrawDetails(ui, r);
    });

    // Niagara-style layout: the Graph owns the large centre; Preview sits top-
    // left with the System Overview (emitter list) beneath it; Details on the
    // right; module stack / curves / parameters share a strip under the graph.
    m_dock.DockRoot("graph");
    m_dock.DockWith("details", "graph", Slate::DockDir::Right, 0.24f);
    m_dock.DockWith("preview", "graph", Slate::DockDir::Left, 0.30f);
    m_dock.DockWith("hierarchy", "preview", Slate::DockDir::Down, 0.45f);
    m_dock.DockWith("modules", "graph", Slate::DockDir::Down, 0.34f);
    m_dock.DockWith("curves", "modules", Slate::DockDir::Right, 0.62f);
    m_dock.DockWith("parameters", "curves", Slate::DockDir::Right, 0.40f);
    m_dock.DockWith("assets", "modules", Slate::DockDir::Center, 0.5f);
    m_dock.DockWith("timeline", "curves", Slate::DockDir::Center, 0.5f);
    m_dock.DockWith("performance", "parameters", Slate::DockDir::Center, 0.5f);
    m_dock.FocusPanel("graph");
    m_dock.FocusPanel("modules");
    m_dock.FocusPanel("curves");
    m_dock.FocusPanel("parameters");

    m_defaultLayout = m_dock.SaveLayout();
    m_hasDefaultLayout = true;
    m_dock.onLayoutChanged = [this] { m_layoutDirty = false; };
}


void LumeXEditor::Log(std::string_view level, std::string_view message) const {
    if (m_services.log) m_services.log(level, message);
}

std::string LumeXEditor::Title() const {
    std::string name = m_assetPath.empty() ? "LumeX" : m_assetPath.stem().string();
    if (m_dirty) name += "*";
    return name;
}

bool LumeXEditor::HasCompileErrors() const {
    return std::any_of(m_diagnostics.begin(), m_diagnostics.end(), [](const Diagnostic& d) {
        return d.severity == Diagnostic::Severity::Error;
    });
}

// ---------------------------------------------------------------------------
// Load / save
// ---------------------------------------------------------------------------

bool LumeXEditor::OpenFile(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        Log("Error", "Could not open '" + file.string() + "'");
        return false;
    }
    std::ostringstream text;
    text << in.rdbuf();
    std::string error;
    const auto root = ParseJson(text.str(), &error);
    if (!root) {
        Log("Error", "Invalid JSON in '" + file.string() + "': " + error);
        return false;
    }

    LumeX::LumeXSystemAsset asset;
    if (!LumeX::LumeXSystemAsset::Deserialize(*root, asset)) {
        Log("Error", "Not a LumeX system asset: '" + file.string() + "'");
        return false;
    }

    m_asset = std::move(asset);
    m_assetPath = file;
    m_loaded = true;
    m_dirty = false;
    m_selection = {};
    m_graphs.clear();
    m_graphController->ClearSelection();
    m_graphController->History().Clear();
    m_undo.clear();
    m_redo.clear();
    m_playing = false;
    m_time = 0.0f;
    m_compileState = CompileState::Never;
    m_diagnostics.clear();

    for (usize i = 0; i < m_asset.emitters.size(); ++i) {
        EnsureModules(static_cast<int>(i));
        EnsureGraph(static_cast<int>(i));
    }
    LoadEditorData(*root);
    EnsureStandardParameters();
    if (!m_asset.emitters.empty()) SelectEmitter(0);
    else SelectSystem();

    Compile();
    m_statusMessage = "Loaded " + file.filename().string();
    m_statusTime = 3.0f;
    Log("Info", "Opened LumeX Effect '" + file.filename().string() + "'");
    return true;
}

bool LumeXEditor::Reload() {
    if (m_assetPath.empty()) return false;
    const bool wasDirty = m_dirty;
    (void)wasDirty;
    return OpenFile(m_assetPath);
}

SerialValue LumeXEditor::SaveDocument() const {
    LumeX::LumeXSystemAsset resolved = m_asset;
    ApplyAllModules(resolved);
    SerialValue root = resolved.Serialize();
    root["editor"] = SaveEditorData();
    return root;
}

bool LumeXEditor::SaveFile() {
    if (m_assetPath.empty()) return false;
    const std::string json = WriteJson(SaveDocument(), true);
    std::ofstream out(m_assetPath, std::ios::binary | std::ios::trunc);
    if (!out) {
        Log("Error", "Could not write '" + m_assetPath.string() + "'");
        return false;
    }
    out.write(json.data(), static_cast<std::streamsize>(json.size()));
    out.close();
    m_dirty = false;
    m_statusMessage = "Saved " + m_assetPath.filename().string();
    m_statusTime = 3.0f;
    Log("Info", "Saved LumeX Effect '" + m_assetPath.filename().string() + "'");
    return true;
}

SerialValue LumeXEditor::SaveEditorData() const {
    SerialValue e = SerialValue::MakeObject();
    e["selectedKind"] = static_cast<i64>(m_selection.kind);
    e["selectedEmitter"] = static_cast<i64>(m_selection.emitter);
    e["selectedModule"] = static_cast<i64>(m_selection.module);
    e["selectedKey"] = m_selection.key;

    SerialValue cam = SerialValue::MakeObject();
    cam["yaw"] = static_cast<f64>(m_camera.yaw);
    cam["pitch"] = static_cast<f64>(m_camera.pitch);
    cam["distance"] = static_cast<f64>(m_camera.distance);
    SerialValue target = SerialValue::MakeArray();
    target.PushBack(static_cast<f64>(m_camera.target.x));
    target.PushBack(static_cast<f64>(m_camera.target.y));
    target.PushBack(static_cast<f64>(m_camera.target.z));
    cam["target"] = std::move(target);
    e["camera"] = std::move(cam);

    SerialValue playback = SerialValue::MakeObject();
    playback["loop"] = m_loop;
    playback["speed"] = static_cast<f64>(m_simSpeed);
    playback["time"] = static_cast<f64>(m_time);
    e["playback"] = std::move(playback);

    SerialValue prefs = SerialValue::MakeObject();
    prefs["autoCompile"] = m_prefs.autoCompile;
    prefs["showGrid"] = m_prefs.showGrid;
    prefs["showBounds"] = m_prefs.showBounds;
    prefs["showStatsOverlay"] = m_prefs.showStatsOverlay;
    prefs["snapTimeline"] = m_prefs.snapTimelineToFrames;
    prefs["wireframe"] = m_prefs.wireframePreview;
    prefs["quality"] = static_cast<f64>(m_prefs.defaultPreviewQuality);
    e["prefs"] = std::move(prefs);

    SerialValue graphs = SerialValue::MakeArray();
    for (const auto& g : m_graphs) {
        SerialValue ga = SerialValue::MakeObject();
        ga["panX"] = static_cast<f64>(g.pan.x);
        ga["panY"] = static_cast<f64>(g.pan.y);
        ga["zoom"] = static_cast<f64>(g.zoom);
        SerialValue nodes = SerialValue::MakeArray();
        for (usize i = 0; i < g.modulePositions.size(); ++i) {
            SerialValue n = SerialValue::MakeObject();
            n["x"] = static_cast<f64>(g.modulePositions[i].x);
            n["y"] = static_cast<f64>(g.modulePositions[i].y);
            n["connected"] = i < g.moduleConnected.size() ? g.moduleConnected[i] : true;
            nodes.PushBack(std::move(n));
        }
        ga["nodes"] = std::move(nodes);
        graphs.PushBack(std::move(ga));
    }
    e["graphs"] = std::move(graphs);
    e["layout"] = m_dock.SaveLayout();
    return e;
}

void LumeXEditor::LoadEditorData(const SerialValue& root) {
    const SerialValue* e = root.Find("editor");
    if (!e || !e->IsObject()) return;

    if (const SerialValue* v = e->Find("selectedKind"))
        m_selection.kind = static_cast<SelectionKind>(v->AsInt(0));
    if (const SerialValue* v = e->Find("selectedEmitter"))
        m_selection.emitter = static_cast<int>(v->AsInt(-1));
    if (const SerialValue* v = e->Find("selectedModule"))
        m_selection.module = static_cast<int>(v->AsInt(-1));
    if (const SerialValue* v = e->Find("selectedKey")) m_selection.key = v->AsString("");

    if (const SerialValue* cam = e->Find("camera"); cam && cam->IsObject()) {
        if (const SerialValue* v = cam->Find("yaw")) m_camera.yaw = static_cast<f32>(v->AsFloat(0.7));
        if (const SerialValue* v = cam->Find("pitch")) m_camera.pitch = static_cast<f32>(v->AsFloat(0.32));
        if (const SerialValue* v = cam->Find("distance")) m_camera.distance = static_cast<f32>(v->AsFloat(7.0));
        if (const SerialValue* t = cam->Find("target"); t && t->IsArray() && t->Size() >= 3) {
            m_camera.target = {static_cast<f32>(t->At(0).AsFloat(0.0)),
                               static_cast<f32>(t->At(1).AsFloat(1.2)),
                               static_cast<f32>(t->At(2).AsFloat(0.0))};
        }
    }
    if (const SerialValue* playback = e->Find("playback"); playback && playback->IsObject()) {
        if (const SerialValue* v = playback->Find("loop")) m_loop = v->AsBool(true);
        if (const SerialValue* v = playback->Find("speed")) m_simSpeed = static_cast<f32>(v->AsFloat(1.0));
        if (const SerialValue* v = playback->Find("time")) m_time = static_cast<f32>(v->AsFloat(0.0));
    }
    if (const SerialValue* prefs = e->Find("prefs"); prefs && prefs->IsObject()) {
        if (const SerialValue* v = prefs->Find("autoCompile")) m_prefs.autoCompile = v->AsBool(true);
        if (const SerialValue* v = prefs->Find("showGrid")) m_prefs.showGrid = v->AsBool(true);
        if (const SerialValue* v = prefs->Find("showBounds")) m_prefs.showBounds = v->AsBool(true);
        if (const SerialValue* v = prefs->Find("showStatsOverlay")) m_prefs.showStatsOverlay = v->AsBool(true);
        if (const SerialValue* v = prefs->Find("snapTimeline")) m_prefs.snapTimelineToFrames = v->AsBool(true);
        if (const SerialValue* v = prefs->Find("wireframe")) m_prefs.wireframePreview = v->AsBool(false);
        if (const SerialValue* v = prefs->Find("quality")) m_prefs.defaultPreviewQuality = static_cast<f32>(v->AsFloat(2.0));
    }
    if (const SerialValue* graphs = e->Find("graphs"); graphs && graphs->IsArray()) {
        const usize count = std::min(graphs->Size(), m_graphs.size());
        for (usize i = 0; i < count; ++i) {
            const SerialValue& ga = graphs->At(i);
            if (!ga.IsObject()) continue;
            auto& g = m_graphs[i];
            if (const SerialValue* v = ga.Find("panX")) g.pan.x = static_cast<f32>(v->AsFloat(0.0));
            if (const SerialValue* v = ga.Find("panY")) g.pan.y = static_cast<f32>(v->AsFloat(0.0));
            if (const SerialValue* v = ga.Find("zoom")) g.zoom = static_cast<f32>(v->AsFloat(1.0));
            if (const SerialValue* nodes = ga.Find("nodes"); nodes && nodes->IsArray()) {
                const usize nc = std::min(nodes->Size(), g.modulePositions.size());
                for (usize n = 0; n < nc; ++n) {
                    const SerialValue& no = nodes->At(n);
                    if (!no.IsObject()) continue;
                    if (const SerialValue* v = no.Find("x")) g.modulePositions[n].x = static_cast<f32>(v->AsFloat(0.0));
                    if (const SerialValue* v = no.Find("y")) g.modulePositions[n].y = static_cast<f32>(v->AsFloat(0.0));
                    if (const SerialValue* v = no.Find("connected"))
                        g.moduleConnected[n] = v->AsBool(true);
                }
            }
        }
    }

    if (const SerialValue* layout = e->Find("layout"); layout && layout->IsObject()) {
        m_dock.ApplyLayout(*layout, {"hierarchy", "preview", "graph", "modules", "assets",
                                     "timeline", "curves", "parameters", "performance",
                                     "details"});
    }

    // Selection sanity.
    if (m_selection.emitter >= static_cast<int>(m_asset.emitters.size()))
        m_selection.emitter = m_asset.emitters.empty() ? -1 : 0;
    if (m_selection.module >= 0) {
        const auto* em = SelectedEmitter();
        if (!em || m_selection.module >= static_cast<int>(em->modules.size()))
            m_selection.module = -1;
    }
    m_curveMode = CurveMode::Size;
}

// ---------------------------------------------------------------------------
// Document editing
// ---------------------------------------------------------------------------

void LumeXEditor::MarkDirty() {
    m_dirty = true;
    MarkCompileDirty();
}

void LumeXEditor::MarkCompileDirty() {
    ++m_editRevision;
    if (m_compileState != CompileState::Compiling) m_compileState = CompileState::Dirty;
    m_lastEditTime = m_lastUiTime;
}

void LumeXEditor::PushUndo(std::string_view reason) {
    const f32 now = m_lastUiTime;
    if (reason.empty() && !m_undo.empty() && now - m_lastUndoTime < 0.35f) return;
    m_undo.push_back(SaveDocument());
    if (m_undo.size() > 80) m_undo.erase(m_undo.begin());
    m_redo.clear();
    m_lastUndoTime = now;
}

bool LumeXEditor::Undo() {
    if (m_undo.empty()) return false;
    m_redo.push_back(SaveDocument());
    SerialValue previous = std::move(m_undo.back());
    m_undo.pop_back();
    RestoreDocument(previous);
    m_statusMessage = "Undo";
    m_statusTime = 3.0f;
    return true;
}

bool LumeXEditor::Redo() {
    if (m_redo.empty()) return false;
    m_undo.push_back(SaveDocument());
    SerialValue next = std::move(m_redo.back());
    m_redo.pop_back();
    RestoreDocument(next);
    m_statusMessage = "Redo";
    m_statusTime = 3.0f;
    return true;
}

void LumeXEditor::ResetLayout() {
    if (m_hasDefaultLayout) {
        m_dock.ApplyLayout(m_defaultLayout, {"hierarchy", "preview", "graph", "modules", "assets",
                                             "timeline", "curves", "parameters", "performance",
                                             "details"});
    }
    m_statusMessage = "Layout reset";
    m_statusTime = 3.0f;
}

bool LumeXEditor::PlayPause() {
    if (m_compileState == CompileState::Failed) {
        m_statusMessage = "Fix compile errors before playing";
        m_statusTime = 3.0f;
        return false;
    }
    if (m_compileState != CompileState::Compiled) Compile();
    if (m_compileState != CompileState::Compiled) return false;
    if (!m_hasPreviewInstance) ResetPreview();
    if (!m_hasPreviewInstance) return false;
    m_playing = !m_playing;
    m_statusMessage = m_playing ? "Playing" : "Paused";
    m_statusTime = 3.0f;
    return true;
}

void LumeXEditor::StopAndReset() {
    m_playing = false;
    SeekTo(0.0f);
    m_statusMessage = "Reset";
    m_statusTime = 3.0f;
}

void LumeXEditor::RestoreDocument(const SerialValue& root) {
    LumeX::LumeXSystemAsset asset;
    if (!LumeX::LumeXSystemAsset::Deserialize(root, asset)) return;
    m_asset = std::move(asset);
    for (usize i = 0; i < m_asset.emitters.size(); ++i) {
        EnsureModules(static_cast<int>(i));
        EnsureGraph(static_cast<int>(i));
    }
    LoadEditorData(root);
    m_dirty = true;
    m_compileState = CompileState::Dirty;
    Compile();
}

LumeXEmitterAsset* LumeXEditor::SelectedEmitter() {
    if (m_selection.emitter < 0 ||
        m_selection.emitter >= static_cast<int>(m_asset.emitters.size()))
        return nullptr;
    return &m_asset.emitters[static_cast<usize>(m_selection.emitter)];
}

const LumeXEmitterAsset* LumeXEditor::SelectedEmitter() const {
    if (m_selection.emitter < 0 ||
        m_selection.emitter >= static_cast<int>(m_asset.emitters.size()))
        return nullptr;
    return &m_asset.emitters[static_cast<usize>(m_selection.emitter)];
}

LumeX::LumeXModuleBinding* LumeXEditor::SelectedModule() {
    auto* em = SelectedEmitter();
    if (!em || m_selection.module < 0 ||
        m_selection.module >= static_cast<int>(em->modules.size()))
        return nullptr;
    return &em->modules[static_cast<usize>(m_selection.module)];
}

void LumeXEditor::SelectSystem() {
    m_selection = {};
    m_selection.kind = SelectionKind::System;
    m_graphSelectedNode = -1;
    m_detailsScroll = 0.0f;
}

void LumeXEditor::SelectEmitter(int index) {
    if (index < 0 || index >= static_cast<int>(m_asset.emitters.size())) return;
    m_selection.kind = SelectionKind::Emitter;
    m_selection.emitter = index;
    m_selection.module = -1;
    m_selection.key.clear();
    m_graphSelectedNode = -1;
    m_detailsScroll = 0.0f;
    EnsureGraph(index);
}

void LumeXEditor::SelectModule(int emitterIndex, int moduleIndex) {
    SelectEmitter(emitterIndex);
    auto* em = SelectedEmitter();
    if (!em || moduleIndex < 0 || moduleIndex >= static_cast<int>(em->modules.size())) return;
    m_selection.kind = SelectionKind::Module;
    m_selection.module = moduleIndex;
    m_graphSelectedNode = moduleIndex;
    m_detailsScroll = 0.0f;
}

std::string LumeXEditor::UniqueEmitterName(std::string_view base) const {
    std::string candidate(base.empty() ? "Emitter" : std::string(base));
    std::string final = candidate;
    for (int n = 1;; ++n) {
        bool used = false;
        for (const auto& em : m_asset.emitters) {
            if (em.name == final) { used = true; break; }
        }
        if (!used) return final;
        final = candidate + "_" + std::to_string(n);
    }
}

void LumeXEditor::AddEmitter() {
    PushUndo("add emitter");
    // Niagara "Empty" emitter: engine defaults only, nothing pre-authored.
    LumeX::LumeXEmitterAsset em;
    em.name = UniqueEmitterName("Emitter");
    em.id = "Emitter_" + std::to_string(m_asset.emitters.size());
    m_asset.emitters.push_back(std::move(em));
    const int index = static_cast<int>(m_asset.emitters.size()) - 1;
    EnsureModules(index);
    EnsureGraph(index);
    SelectEmitter(index);
    MarkDirty();
    Compile();
}

void LumeXEditor::DuplicateEmitter(int index) {
    if (index < 0 || index >= static_cast<int>(m_asset.emitters.size())) return;
    PushUndo("duplicate emitter");
    LumeX::LumeXEmitterAsset copy = m_asset.emitters[static_cast<usize>(index)];
    copy.name = UniqueEmitterName(copy.name);
    copy.id = "Emitter_" + std::to_string(m_asset.emitters.size());
    m_asset.emitters.insert(m_asset.emitters.begin() + index + 1, copy);
    m_graphs.insert(m_graphs.begin() + index + 1, m_graphs[static_cast<usize>(index)]);
    EnsureModules(index + 1);
    EnsureGraph(index + 1);
    SelectEmitter(index + 1);
    MarkDirty();
    Compile();
}

void LumeXEditor::DeleteEmitter(int index) {
    if (index < 0 || index >= static_cast<int>(m_asset.emitters.size())) return;
    PushUndo("delete emitter");
    m_asset.emitters.erase(m_asset.emitters.begin() + index);
    if (index < static_cast<int>(m_graphs.size()))
        m_graphs.erase(m_graphs.begin() + index);
    m_selection = {};
    if (m_asset.emitters.empty()) SelectSystem();
    else SelectEmitter(std::min(index, static_cast<int>(m_asset.emitters.size()) - 1));
    MarkDirty();
    Compile();
}

void LumeXEditor::EnsureModules(int emitterIndex) {
    if (emitterIndex < 0 || emitterIndex >= static_cast<int>(m_asset.emitters.size())) return;
    auto& em = m_asset.emitters[static_cast<usize>(emitterIndex)];
    if (!em.modules.empty()) return;

    auto add = [&](std::string_view id) -> LumeX::LumeXModuleBinding& {
        const ModuleDef* def = FindModuleDef(id);
        LumeX::LumeXModuleBinding m;
        m.type = std::string(id);
        m.enabled = true;
        if (def) {
            for (const auto& p : def->params) m.values[p.key] = p.def;
        }
        em.modules.push_back(std::move(m));
        return em.modules.back();
    };

    {
        auto& m = add("SpawnRate");
        SetModuleValue(m, "rate", em.spawnRate);
        SetModuleValue(m, "probability", em.spawnProbability);
    }
    for (const auto& b : em.bursts) {
        auto& m = add("SpawnBurst");
        SetModuleValue(m, "time", b.timeSeconds);
        SetModuleValue(m, "count", static_cast<f32>(b.count));
        SetModuleValue(m, "repeatCount", static_cast<f32>(b.repeatCount));
        SetModuleValue(m, "repeatInterval", b.repeatInterval);
    }
    {
        auto& m = add("Lifetime");
        SetModuleValue(m, "min", em.lifetimeMin);
        SetModuleValue(m, "max", em.lifetimeMax);
    }
    {
        auto& m = add("ShapeLocation");
        SetModuleValue(m, "shape", static_cast<f32>(em.shape));
        SetModuleValue(m, "radius", em.shapeRadius);
        SetModuleValue(m, "innerRadius", em.shapeInnerRadius);
        SetModuleValue(m, "extentX", em.shapeExtents.x);
        SetModuleValue(m, "extentY", em.shapeExtents.y);
        SetModuleValue(m, "extentZ", em.shapeExtents.z);
        SetModuleValue(m, "coneAngle", em.coneAngleDeg);
        SetModuleValue(m, "surface", em.surfaceOnly ? 1.0f : 0.0f);
    }
    {
        auto& m = add("InitialVelocity");
        SetModuleValue(m, "minX", em.velocityMin.x);
        SetModuleValue(m, "minY", em.velocityMin.y);
        SetModuleValue(m, "minZ", em.velocityMin.z);
        SetModuleValue(m, "maxX", em.velocityMax.x);
        SetModuleValue(m, "maxY", em.velocityMax.y);
        SetModuleValue(m, "maxZ", em.velocityMax.z);
    }
    {
        auto& m = add("ColorOverLife");
        Math::Vec4 start = em.colorStart;
        Math::Vec4 end = em.colorEnd;
        if (!em.colorGradient.IsEmpty()) {
            start = em.colorGradient.stops.front().color;
            end = em.colorGradient.stops.back().color;
        }
        SetModuleValue(m, "startR", start.x);
        SetModuleValue(m, "startG", start.y);
        SetModuleValue(m, "startB", start.z);
        SetModuleValue(m, "startA", start.w);
        SetModuleValue(m, "endR", end.x);
        SetModuleValue(m, "endG", end.y);
        SetModuleValue(m, "endB", end.z);
        SetModuleValue(m, "endA", end.w);
    }
    {
        auto& m = add("SizeOverLife");
        SetModuleValue(m, "sizeX", em.spriteSizeMin.x);
        SetModuleValue(m, "sizeY", em.spriteSizeMin.y);
        SetModuleValue(m, "maxX", em.spriteSizeMax.x);
        SetModuleValue(m, "maxY", em.spriteSizeMax.y);
    }
    if (em.gravity.x != 0.0f || em.gravity.y != 0.0f || em.gravity.z != 0.0f) {
        auto& m = add("Gravity");
        SetModuleValue(m, "x", em.gravity.x);
        SetModuleValue(m, "y", em.gravity.y);
        SetModuleValue(m, "z", em.gravity.z);
    }
    if (em.wind.x != 0.0f || em.wind.y != 0.0f || em.wind.z != 0.0f) {
        auto& m = add("Wind");
        SetModuleValue(m, "x", em.wind.x);
        SetModuleValue(m, "y", em.wind.y);
        SetModuleValue(m, "z", em.wind.z);
    }
    if (em.drag != 0.0f) {
        auto& m = add("Drag");
        SetModuleValue(m, "drag", em.drag);
    }
    if (em.curlNoiseAmplitude != 0.0f) {
        auto& m = add("CurlNoise");
        SetModuleValue(m, "amplitude", em.curlNoiseAmplitude);
        SetModuleValue(m, "frequency", em.curlNoiseFrequency);
        SetModuleValue(m, "speed", em.curlNoiseSpeed);
    }
    if (em.vortexStrength != 0.0f) {
        auto& m = add("Vortex");
        SetModuleValue(m, "strength", em.vortexStrength);
    }
    if (em.radialForceStrength != 0.0f) {
        auto& m = add("RadialForce");
        SetModuleValue(m, "strength", em.radialForceStrength);
    }
    if (em.enablePlaneCollision) {
        auto& m = add("PlaneCollision");
        SetModuleValue(m, "planeY", em.collisionPlaneY);
        SetModuleValue(m, "restitution", em.collisionRestitution);
        SetModuleValue(m, "friction", em.collisionFriction);
        SetModuleValue(m, "kill", em.killOnCollision ? 1.0f : 0.0f);
    }
    {
        auto& m = add("Renderer");
        SetModuleValue(m, "kind", static_cast<f32>(em.renderer));
        SetModuleValue(m, "flipbookCols", static_cast<f32>(em.flipbookCols));
        SetModuleValue(m, "flipbookRows", static_cast<f32>(em.flipbookRows));
        SetModuleValue(m, "flipbookFps", em.flipbookFps);
    }
}

void LumeXEditor::EnsureGraph(int emitterIndex) {
    if (emitterIndex < 0) return;
    if (emitterIndex >= static_cast<int>(m_graphs.size()))
        m_graphs.resize(static_cast<usize>(emitterIndex) + 1);
    auto& g = m_graphs[static_cast<usize>(emitterIndex)];
    const usize moduleCount = emitterIndex < static_cast<int>(m_asset.emitters.size())
                                  ? m_asset.emitters[static_cast<usize>(emitterIndex)].modules.size()
                                  : 0;
    if (g.modulePositions.size() != moduleCount) {
        g.modulePositions.resize(moduleCount);
        g.moduleConnected.resize(moduleCount, true);
        for (usize i = 0; i < moduleCount; ++i) {
            if (g.modulePositions[i].x == 0.0f && g.modulePositions[i].y == 0.0f)
                g.modulePositions[i] = {260.0f, static_cast<f32>(i) * 88.0f};
        }
    }
    if (g.moduleConnected.size() != moduleCount) g.moduleConnected.resize(moduleCount, true);
}

void LumeXEditor::ToggleParameterBinding(const std::string& parameter, const std::string& emitterId,
                                         const std::string& property) {
    PushUndo("link parameter");
    auto& bindings = m_asset.parameterBindings;
    const auto it = std::find_if(bindings.begin(), bindings.end(), [&](const LumeX::LumeXParameterBinding& b) {
        return b.parameter == parameter && b.emitterId == emitterId && b.property == property;
    });
    if (it != bindings.end()) {
        bindings.erase(it);
        m_statusMessage = "Unlinked " + parameter + " from " + property;
    } else {
        LumeX::LumeXParameterBinding b;
        b.parameter = parameter;
        b.emitterId = emitterId;
        b.property = property;
        const auto value = m_asset.userParameters.find(parameter);
        const bool vector = value != m_asset.userParameters.end() &&
                            (std::holds_alternative<Math::Vec3>(value->second) ||
                             std::holds_alternative<Math::Vec2>(value->second));
        b.op = vector ? LumeX::LumeXBindingOp::Add : LumeX::LumeXBindingOp::Multiply;
        bindings.push_back(std::move(b));
        m_statusMessage = "Linked " + parameter + " -> " + property;
    }
    m_statusTime = 3.0f;
    MarkDirty();
    Compile();
}

void LumeXEditor::EnsureStandardParameters() {
    auto add = [&](std::string name, LumeX::ParameterValue value) {
        if (!m_asset.userParameters.contains(name))
            m_asset.userParameters.emplace(std::move(name), std::move(value));
    };
    add("SpawnRateScale", 1.0f);
    add("LifetimeScale", 1.0f);
    add("GravityScale", 1.0f);
    add("DragScale", 1.0f);
    add("SizeScale", 1.0f);
    add("Wind", Math::Vec3{0.0f, 0.0f, 0.0f});
    add("ColorTint", Math::Vec4{1.0f, 1.0f, 1.0f, 1.0f});
}

void LumeXEditor::AddModule(int emitterIndex, std::string_view moduleType) {
    if (emitterIndex < 0 || emitterIndex >= static_cast<int>(m_asset.emitters.size())) return;
    PushUndo("add module");
    auto& em = m_asset.emitters[static_cast<usize>(emitterIndex)];
    const ModuleDef* def = FindModuleDef(moduleType);
    LumeX::LumeXModuleBinding m;
    m.type = std::string(moduleType);
    m.enabled = true;
    if (def) {
        for (const auto& p : def->params) m.values[p.key] = p.def;
    }
    em.modules.push_back(std::move(m));
    EnsureGraph(emitterIndex);
    auto& g = m_graphs[static_cast<usize>(emitterIndex)];
    const usize idx = em.modules.size() - 1;
    if (idx < g.modulePositions.size()) {
        g.modulePositions[idx] = {260.0f, static_cast<f32>(idx) * 88.0f};
        g.moduleConnected[idx] = true;
    }
    SelectModule(emitterIndex, static_cast<int>(em.modules.size()) - 1);
    MarkDirty();
    Compile();
}

void LumeXEditor::RemoveModule(int emitterIndex, int moduleIndex) {
    if (emitterIndex < 0 || emitterIndex >= static_cast<int>(m_asset.emitters.size())) return;
    auto& em = m_asset.emitters[static_cast<usize>(emitterIndex)];
    if (moduleIndex < 0 || moduleIndex >= static_cast<int>(em.modules.size())) return;
    PushUndo("remove module");
    em.modules.erase(em.modules.begin() + moduleIndex);
    if (emitterIndex < static_cast<int>(m_graphs.size())) {
        auto& g = m_graphs[static_cast<usize>(emitterIndex)];
        if (moduleIndex < static_cast<int>(g.modulePositions.size()))
            g.modulePositions.erase(g.modulePositions.begin() + moduleIndex);
        if (moduleIndex < static_cast<int>(g.moduleConnected.size()))
            g.moduleConnected.erase(g.moduleConnected.begin() + moduleIndex);
    }
    if (m_selection.module >= static_cast<int>(em.modules.size())) m_selection.module = -1;
    MarkDirty();
    Compile();
}

void LumeXEditor::MoveModule(int emitterIndex, int moduleIndex, int delta) {
    if (emitterIndex < 0 || emitterIndex >= static_cast<int>(m_asset.emitters.size())) return;
    auto& em = m_asset.emitters[static_cast<usize>(emitterIndex)];
    const int target = moduleIndex + delta;
    if (moduleIndex < 0 || moduleIndex >= static_cast<int>(em.modules.size()) || target < 0 ||
        target >= static_cast<int>(em.modules.size()))
        return;
    PushUndo("reorder module");
    std::swap(em.modules[static_cast<usize>(moduleIndex)], em.modules[static_cast<usize>(target)]);
    if (emitterIndex < static_cast<int>(m_graphs.size())) {
        auto& g = m_graphs[static_cast<usize>(emitterIndex)];
        if (moduleIndex < static_cast<int>(g.modulePositions.size()) &&
            target < static_cast<int>(g.modulePositions.size()))
            std::swap(g.modulePositions[static_cast<usize>(moduleIndex)],
                      g.modulePositions[static_cast<usize>(target)]);
        if (moduleIndex < static_cast<int>(g.moduleConnected.size()) &&
            target < static_cast<int>(g.moduleConnected.size())) {
            const bool tmp = g.moduleConnected[static_cast<usize>(moduleIndex)];
            g.moduleConnected[static_cast<usize>(moduleIndex)] =
                g.moduleConnected[static_cast<usize>(target)];
            g.moduleConnected[static_cast<usize>(target)] = tmp;
        }
    }
    if (m_selection.module == moduleIndex) m_selection.module = target;
    if (m_graphSelectedNode == moduleIndex) m_graphSelectedNode = target;
    MarkDirty();
    Compile();
}

void LumeXEditor::NewAsset(std::string_view templateName) {
    PushUndo("new asset");
    m_asset = LumeX::LumeXSystemAsset::MakeTemplate(templateName);
    if (m_asset.name == templateName) m_asset.name = "LumeXSystem";
    m_assetPath.clear();
    m_graphs.clear();
    for (usize i = 0; i < m_asset.emitters.size(); ++i) {
        EnsureModules(static_cast<int>(i));
        EnsureGraph(static_cast<int>(i));
    }
    if (!m_asset.emitters.empty()) SelectEmitter(0);
    else SelectSystem();
    m_dirty = true;
    m_time = 0.0f;
    m_playing = false;
    EnsureStandardParameters();
    Compile();
    m_statusMessage = "New " + std::string(templateName);
    m_statusTime = 3.0f;
}

// ---------------------------------------------------------------------------
// Compile
// ---------------------------------------------------------------------------

void LumeXEditor::ApplyModules(LumeX::LumeXEmitterAsset& em) const {
    bool hasBursts = false;
    for (const auto& m : em.modules) {
        if (m.type == "SpawnBurst") { hasBursts = true; break; }
    }
    if (hasBursts) em.bursts.clear();

    for (const auto& m : em.modules) {
        const bool active = m.enabled;
        if (!active) {
            if (m.type == "PlaneCollision") em.enablePlaneCollision = false;
            continue;
        }
        if (m.type == "SpawnRate") {
            em.spawnRate = std::max(0.0f, ModuleValue(m, "rate", em.spawnRate));
            em.spawnProbability = std::clamp(ModuleValue(m, "probability", em.spawnProbability), 0.0f, 1.0f);
        } else if (m.type == "SpawnBurst") {
            LumeX::BurstDesc b;
            b.timeSeconds = std::max(0.0f, ModuleValue(m, "time", 0.0f));
            b.count = static_cast<u32>(std::max(0.0f, ModuleValue(m, "count", 10.0f)));
            b.repeatCount = static_cast<u32>(std::max(1.0f, ModuleValue(m, "repeatCount", 1.0f)));
            b.repeatInterval = std::max(0.0f, ModuleValue(m, "repeatInterval", 1.0f));
            em.bursts.push_back(b);
        } else if (m.type == "Lifetime") {
            em.lifetimeMin = std::max(0.01f, ModuleValue(m, "min", em.lifetimeMin));
            em.lifetimeMax = std::max(em.lifetimeMin, ModuleValue(m, "max", em.lifetimeMax));
        } else if (m.type == "ShapeLocation") {
            const int shape = static_cast<int>(std::clamp(ModuleValue(m, "shape", 0.0f), 0.0f, 11.0f));
            em.shape = static_cast<LumeX::EmitterShape>(shape);
            em.shapeRadius = std::max(0.0f, ModuleValue(m, "radius", em.shapeRadius));
            em.shapeInnerRadius = std::max(0.0f, ModuleValue(m, "innerRadius", em.shapeInnerRadius));
            em.shapeExtents = {std::max(0.0f, ModuleValue(m, "extentX", 1.0f)),
                               std::max(0.0f, ModuleValue(m, "extentY", 1.0f)),
                               std::max(0.0f, ModuleValue(m, "extentZ", 1.0f))};
            em.coneAngleDeg = std::clamp(ModuleValue(m, "coneAngle", 25.0f), 0.0f, 180.0f);
            em.surfaceOnly = ModuleValue(m, "surface", 0.0f) > 0.5f;
        } else if (m.type == "InitialVelocity") {
            em.velocityMin = {ModuleValue(m, "minX", em.velocityMin.x),
                              ModuleValue(m, "minY", em.velocityMin.y),
                              ModuleValue(m, "minZ", em.velocityMin.z)};
            em.velocityMax = {ModuleValue(m, "maxX", em.velocityMax.x),
                              ModuleValue(m, "maxY", em.velocityMax.y),
                              ModuleValue(m, "maxZ", em.velocityMax.z)};
        } else if (m.type == "ColorOverLife") {
            em.colorStart = {ModuleValue(m, "startR", 1.0f), ModuleValue(m, "startG", 1.0f),
                             ModuleValue(m, "startB", 1.0f), ModuleValue(m, "startA", 1.0f)};
            em.colorEnd = {ModuleValue(m, "endR", 1.0f), ModuleValue(m, "endG", 1.0f),
                           ModuleValue(m, "endB", 1.0f), ModuleValue(m, "endA", 0.0f)};
        } else if (m.type == "SizeOverLife") {
            em.spriteSizeMin = {std::max(0.01f, ModuleValue(m, "sizeX", 0.3f)),
                                std::max(0.01f, ModuleValue(m, "sizeY", 0.3f))};
            // Max falls back to the base size (modules saved before the
            // random size range existed keep min == max).
            em.spriteSizeMax = {std::max(em.spriteSizeMin.x, ModuleValue(m, "maxX", em.spriteSizeMin.x)),
                                std::max(em.spriteSizeMin.y, ModuleValue(m, "maxY", em.spriteSizeMin.y))};
        } else if (m.type == "Gravity") {
            em.gravity = {ModuleValue(m, "x", 0.0f), ModuleValue(m, "y", -9.81f),
                          ModuleValue(m, "z", 0.0f)};
        } else if (m.type == "Wind") {
            em.wind = {ModuleValue(m, "x", 0.0f), ModuleValue(m, "y", 0.0f),
                       ModuleValue(m, "z", 0.0f)};
        } else if (m.type == "Drag") {
            em.drag = std::max(0.0f, ModuleValue(m, "drag", 0.1f));
        } else if (m.type == "CurlNoise") {
            em.curlNoiseAmplitude = ModuleValue(m, "amplitude", 0.0f);
            em.curlNoiseFrequency = std::max(0.0f, ModuleValue(m, "frequency", 1.0f));
            em.curlNoiseSpeed = std::max(0.0f, ModuleValue(m, "speed", 0.0f));
        } else if (m.type == "Vortex") {
            em.vortexStrength = ModuleValue(m, "strength", 0.0f);
        } else if (m.type == "RadialForce") {
            em.radialForceStrength = ModuleValue(m, "strength", 0.0f);
        } else if (m.type == "PlaneCollision") {
            em.enablePlaneCollision = true;
            em.collisionPlaneY = ModuleValue(m, "planeY", 0.0f);
            em.collisionRestitution = std::clamp(ModuleValue(m, "restitution", 0.4f), 0.0f, 1.0f);
            em.collisionFriction = std::clamp(ModuleValue(m, "friction", 0.2f), 0.0f, 1.0f);
            em.killOnCollision = ModuleValue(m, "kill", 0.0f) > 0.5f;
        } else if (m.type == "Renderer") {
            const int kind = static_cast<int>(std::clamp(ModuleValue(m, "kind", 0.0f), 0.0f, 8.0f));
            em.renderer = static_cast<LumeX::RendererKind>(kind);
            em.flipbookCols = static_cast<u32>(std::max(1.0f, ModuleValue(m, "flipbookCols", 1.0f)));
            em.flipbookRows = static_cast<u32>(std::max(1.0f, ModuleValue(m, "flipbookRows", 1.0f)));
            em.flipbookFps = std::max(1.0f, ModuleValue(m, "flipbookFps", 12.0f));
        }
    }
}

void LumeXEditor::SyncModulesFromEmitter(int emitterIndex) {
    if (emitterIndex < 0 || emitterIndex >= static_cast<int>(m_asset.emitters.size())) return;
    auto& em = m_asset.emitters[static_cast<usize>(emitterIndex)];
    auto find = [&](std::string_view type) -> LumeX::LumeXModuleBinding* {
        for (auto& m : em.modules)
            if (m.type == type) return &m;
        return nullptr;
    };
    bool added = false;
    auto ensure = [&](std::string_view type, bool needed) -> LumeX::LumeXModuleBinding* {
        if (auto* m = find(type)) return m;
        if (!needed) return nullptr;
        LumeX::LumeXModuleBinding m;
        m.type = std::string(type);
        m.enabled = true;
        if (const ModuleDef* def = FindModuleDef(type))
            for (const auto& p : def->params) m.values[p.key] = p.def;
        em.modules.push_back(std::move(m));
        added = true;
        return &em.modules.back();
    };
    auto nonZero = [](const Math::Vec3& v) { return v.x != 0.0f || v.y != 0.0f || v.z != 0.0f; };

    if (auto* m = ensure("SpawnRate", true)) {
        SetModuleValue(*m, "rate", em.spawnRate);
        SetModuleValue(*m, "probability", em.spawnProbability);
    }
    if (auto* m = ensure("Lifetime", true)) {
        SetModuleValue(*m, "min", em.lifetimeMin);
        SetModuleValue(*m, "max", em.lifetimeMax);
    }
    if (auto* m = ensure("ShapeLocation", true)) {
        SetModuleValue(*m, "shape", static_cast<f32>(em.shape));
        SetModuleValue(*m, "radius", em.shapeRadius);
        SetModuleValue(*m, "innerRadius", em.shapeInnerRadius);
        SetModuleValue(*m, "extentX", em.shapeExtents.x);
        SetModuleValue(*m, "extentY", em.shapeExtents.y);
        SetModuleValue(*m, "extentZ", em.shapeExtents.z);
        SetModuleValue(*m, "coneAngle", em.coneAngleDeg);
        SetModuleValue(*m, "surface", em.surfaceOnly ? 1.0f : 0.0f);
    }
    if (auto* m = ensure("InitialVelocity", true)) {
        SetModuleValue(*m, "minX", em.velocityMin.x);
        SetModuleValue(*m, "minY", em.velocityMin.y);
        SetModuleValue(*m, "minZ", em.velocityMin.z);
        SetModuleValue(*m, "maxX", em.velocityMax.x);
        SetModuleValue(*m, "maxY", em.velocityMax.y);
        SetModuleValue(*m, "maxZ", em.velocityMax.z);
    }
    if (auto* m = find("ColorOverLife")) {
        SetModuleValue(*m, "startR", em.colorStart.x);
        SetModuleValue(*m, "startG", em.colorStart.y);
        SetModuleValue(*m, "startB", em.colorStart.z);
        SetModuleValue(*m, "startA", em.colorStart.w);
        SetModuleValue(*m, "endR", em.colorEnd.x);
        SetModuleValue(*m, "endG", em.colorEnd.y);
        SetModuleValue(*m, "endB", em.colorEnd.z);
        SetModuleValue(*m, "endA", em.colorEnd.w);
    }
    if (auto* m = find("SizeOverLife")) {
        SetModuleValue(*m, "sizeX", em.spriteSizeMin.x);
        SetModuleValue(*m, "sizeY", em.spriteSizeMin.y);
        SetModuleValue(*m, "maxX", em.spriteSizeMax.x);
        SetModuleValue(*m, "maxY", em.spriteSizeMax.y);
    }
    if (auto* m = ensure("Gravity", nonZero(em.gravity))) {
        SetModuleValue(*m, "x", em.gravity.x);
        SetModuleValue(*m, "y", em.gravity.y);
        SetModuleValue(*m, "z", em.gravity.z);
    }
    if (auto* m = ensure("Wind", nonZero(em.wind))) {
        SetModuleValue(*m, "x", em.wind.x);
        SetModuleValue(*m, "y", em.wind.y);
        SetModuleValue(*m, "z", em.wind.z);
    }
    if (auto* m = ensure("Drag", em.drag != 0.0f)) SetModuleValue(*m, "drag", em.drag);
    if (auto* m = ensure("CurlNoise", em.curlNoiseAmplitude != 0.0f)) {
        SetModuleValue(*m, "amplitude", em.curlNoiseAmplitude);
        SetModuleValue(*m, "frequency", em.curlNoiseFrequency);
        SetModuleValue(*m, "speed", em.curlNoiseSpeed);
    }
    if (auto* m = ensure("Vortex", em.vortexStrength != 0.0f)) SetModuleValue(*m, "strength", em.vortexStrength);
    if (auto* m = ensure("RadialForce", em.radialForceStrength != 0.0f))
        SetModuleValue(*m, "strength", em.radialForceStrength);
    if (auto* m = ensure("PlaneCollision", em.enablePlaneCollision)) {
        m->enabled = em.enablePlaneCollision;
        SetModuleValue(*m, "planeY", em.collisionPlaneY);
        SetModuleValue(*m, "restitution", em.collisionRestitution);
        SetModuleValue(*m, "friction", em.collisionFriction);
        SetModuleValue(*m, "kill", em.killOnCollision ? 1.0f : 0.0f);
    }
    if (auto* m = ensure("Renderer", true)) {
        SetModuleValue(*m, "kind", static_cast<f32>(em.renderer));
        SetModuleValue(*m, "flipbookCols", static_cast<f32>(em.flipbookCols));
        SetModuleValue(*m, "flipbookRows", static_cast<f32>(em.flipbookRows));
        SetModuleValue(*m, "flipbookFps", em.flipbookFps);
    }
    if (added) {
        // New modules join the emitter's graph connected, like AddModule.
        EnsureGraph(emitterIndex);
        auto& g = m_graphs[static_cast<usize>(emitterIndex)];
        for (usize i = 0; i < em.modules.size() && i < g.moduleConnected.size(); ++i) {
            if (g.modulePositions[i].x == 0.0f && g.modulePositions[i].y == 0.0f)
                g.modulePositions[i] = {260.0f, static_cast<f32>(i) * 88.0f};
        }
    }
}

void LumeXEditor::ApplyAllModules(LumeX::LumeXSystemAsset& asset) const {
    for (auto& em : asset.emitters) ApplyModules(em);
}

void LumeXEditor::Compile() {
    m_compileState = CompileState::Compiling;
    m_diagnostics.clear();

    if (m_asset.emitters.empty()) {
        m_diagnostics.push_back({Diagnostic::Severity::Error, "System has no emitters.", -1, -1});
    }
    if (m_asset.name.empty()) {
        m_diagnostics.push_back({Diagnostic::Severity::Warning, "System name is empty.", -1, -1});
    }

    for (usize e = 0; e < m_asset.emitters.size(); ++e) {
        const auto& em = m_asset.emitters[e];
        const int ei = static_cast<int>(e);
        if (em.name.empty())
            m_diagnostics.push_back({Diagnostic::Severity::Warning, "Emitter name is empty.", ei, -1});
        if (em.maxParticles == 0)
            m_diagnostics.push_back({Diagnostic::Severity::Error, "Max particles must be at least 1.", ei, -1});
        if (em.maxParticles > 1048576)
            m_diagnostics.push_back({Diagnostic::Severity::Warning, "Max particles exceeds 1M; expect CPU cost.", ei, -1});
        if (em.lifetimeMax < em.lifetimeMin)
            m_diagnostics.push_back({Diagnostic::Severity::Error, "Lifetime maximum is below minimum.", ei, -1});
        if (em.duration <= 0.0f)
            m_diagnostics.push_back({Diagnostic::Severity::Error, "Duration must be greater than zero.", ei, -1});
        if (em.spawnRate < 0.0f)
            m_diagnostics.push_back({Diagnostic::Severity::Error, "Spawn rate cannot be negative.", ei, -1});
        if (em.modules.empty())
            m_diagnostics.push_back({Diagnostic::Severity::Warning, "Emitter has no modules.", ei, -1});

        bool canSpawn = em.spawnRate > 0.0f && em.spawnProbability > 0.0f && em.enabled;
        for (const auto& b : em.bursts) canSpawn = canSpawn || (b.count > 0 && b.repeatCount > 0);
        if (!canSpawn)
            m_diagnostics.push_back({Diagnostic::Severity::Warning,
                                     "Emitter can never spawn particles (no rate or bursts).", ei, -1});

        if (ei < static_cast<int>(m_graphs.size())) {
            const auto& g = m_graphs[static_cast<usize>(ei)];
            for (usize m = 0; m < em.modules.size(); ++m) {
                if (m < g.moduleConnected.size() && !g.moduleConnected[m]) {
                    m_diagnostics.push_back({Diagnostic::Severity::Warning,
                                             "Module '" + em.modules[m].type +
                                                 "' is disconnected from the graph and will not run.",
                                             ei, static_cast<int>(m)});
                }
            }
        }
        // Connected module list must compile into a runnable config.
        LumeX::LumeXEmitterAsset compiled = em;
        if (ei < static_cast<int>(m_graphs.size())) {
            const auto& g = m_graphs[static_cast<usize>(ei)];
            for (usize m = 0; m < compiled.modules.size(); ++m) {
                if (m < g.moduleConnected.size() && !g.moduleConnected[m])
                    compiled.modules[m].enabled = false;
            }
        }
        ApplyModules(compiled);
        if (compiled.maxParticles == 0)
            m_diagnostics.push_back({Diagnostic::Severity::Error, "Compiled emitter has zero capacity.", ei, -1});
    }

    const bool errors = HasCompileErrors();
    if (errors) {
        m_compileState = CompileState::Failed;
        m_statusMessage = "Compile failed";
        m_statusTime = 3.0f;
        DestroyPreview();
        Log("Error", "LumeX compile failed with " +
                         std::to_string(std::count_if(m_diagnostics.begin(), m_diagnostics.end(),
                                                      [](const Diagnostic& d) {
                                                          return d.severity == Diagnostic::Severity::Error;
                                                      })) +
                         " error(s)");
        return;
    }

    m_compiledAsset = m_asset;
    ApplyAllModules(m_compiledAsset);
    for (usize e = 0; e < m_compiledAsset.emitters.size(); ++e) {
        if (e < m_graphs.size()) {
            const auto& g = m_graphs[e];
            auto& em = m_compiledAsset.emitters[e];
            for (usize m = 0; m < em.modules.size(); ++m) {
                if (m < g.moduleConnected.size() && !g.moduleConnected[m])
                    em.modules[m].enabled = false;
            }
            ApplyModules(em);
        }
    }
    m_compileState = CompileState::Compiled;
    m_statusMessage = "Compiled";
    m_statusTime = 3.0f;
    RebuildPreview(true);
}

}  // namespace Luma
