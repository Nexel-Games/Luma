#include "Luma/Editor/Panels/SettingsPages.h"

#include <algorithm>

#include "Luma/Editor/Panels/SettingsRow.h"
#include "Luma/Math/Math.h"

namespace Luma::Editor::Panels {

namespace {

Slate::SpinBoxOptions Num(f64 lo, f64 hi, f64 speed, int digits, std::string_view suffix = {}) {
    Slate::SpinBoxOptions o;
    o.min = lo;
    o.max = hi;
    o.speed = speed;
    o.maxFractionalDigits = digits;
    o.minFractionalDigits = digits;
    o.suffix = suffix;
    return o;
}

// Label | X Y Z triple-spinbox row for a Math::Vec3. Returns true on change.
bool Vec3Row(RowLayout& rows, std::string_view key, std::string_view label, std::string_view tooltip,
             Math::Vec3& v, const Slate::SpinBoxOptions& opts) {
    const Slate::Rect field = rows.Row(key, label, tooltip, 320.0f);
    Slate::Context& ui = rows.ui();
    const f32 gap = 6.0f;
    const f32 w = (field.w - 2.0f * gap) / 3.0f;
    bool changed = false;
    f32* comp[3] = {&v.x, &v.y, &v.z};
    const char* sub[3] = {"x", "y", "z"};
    for (int i = 0; i < 3; ++i) {
        const Slate::Rect r{field.x + static_cast<f32>(i) * (w + gap), field.y, w, field.h};
        changed |= ui.SpinBox(rows.Id(std::string(key) + sub[i]), r, *comp[i], opts).changed;
    }
    return changed;
}

}  // namespace

// --- General ------------------------------------------------------------------

bool DrawGeneralPage(Slate::Context& ui, const Rect& area, Settings::GeneralSettings& s,
                     const std::string& projectName, const std::string& engineVersion) {
    RowLayout rows(ui, area, "ps.general");
    bool changed = false;
    rows.Heading("Project");
    if (!projectName.empty() || !engineVersion.empty()) {
        rows.Note("Project: " + (projectName.empty() ? std::string("(unnamed)") : projectName) +
                  (engineVersion.empty() ? std::string{} : "   Engine " + engineVersion));
    }
    changed |= rows.Text("name", "Display Name",
                         "Shown as the application window title. Leave empty to use the project name.",
                         s.displayName, projectName.empty() ? std::string_view{} : projectName);
    changed |= rows.Text("company", "Company Name", "Publisher/company stamped into the build.", s.companyName);
    changed |= rows.Text("version", "Product Version", "Human-readable product version (e.g. 1.2.3).",
                         s.productVersion);

    rows.Heading("Metadata");
    changed |= rows.Text("desc", "Description", "Short description of the project.", s.description);
    changed |= rows.Text("copyright", "Copyright", "Copyright notice stamped into the build.", s.copyright);
    changed |= rows.Text("icon", "Icon", "Project-relative path to the application/window icon image.",
                         s.iconPath, "Assets/Icon.png");
    if (changed) Settings::Sanitize(s);
    return changed;
}

// --- Physics ------------------------------------------------------------------

bool DrawPhysicsPage(Slate::Context& ui, const Rect& area, Settings::PhysicsSettings& s) {
    RowLayout rows(ui, area, "ps.physics");
    bool changed = false;
    rows.Heading("World");
    changed |= Vec3Row(rows, "gravity", "Gravity (m/s\xC2\xB2)",
                       "Constant acceleration applied to every dynamic body, in metres per second squared. "
                       "Default is Earth gravity along -Y.",
                       s.gravity, Num(-10000.0, 10000.0, 0.05, 2));

    rows.Heading("Solver");
    {
        Slate::SpinBoxOptions o = Num(1, 255, 0.2, 0);
        changed |= rows.Integer("veliter", "Velocity Iterations",
                                "Constraint solver velocity iterations. Higher is stiffer and more stable, but "
                                "costlier.",
                                s.velocityIterations, o);
    }
    changed |= rows.Number("baumgarte", "Baumgarte Factor",
                           "Position-correction stiffness [0,1]: how aggressively overlapping bodies are pushed "
                           "apart each step. Higher corrects faster but can add energy/jitter.",
                           s.baumgarte, Num(0.0, 1.0, 0.01, 2));
    changed |= rows.Number("slop", "Penetration Slop",
                           "Allowed penetration (metres) before position correction acts, to avoid jitter at "
                           "resting contacts.",
                           s.penetrationSlop, Num(0.0, 1.0, 0.001, 4, " m"));

    rows.Heading("Sleeping");
    changed |= rows.Check("sleep", "Enable Sleeping",
                          "Let bodies that stay nearly still be put to sleep (skipped by the solver) until "
                          "disturbed.",
                          s.enableSleeping);
    rows.Note("Fixed time step and substeps are set in Project > Simulation.");
    if (changed) Settings::Sanitize(s);
    return changed;
}

// --- Time ---------------------------------------------------------------------

bool DrawTimePage(Slate::Context& ui, const Rect& area, Settings::TimeSettings& s) {
    RowLayout rows(ui, area, "ps.time");
    bool changed = false;
    rows.Heading("Time");
    changed |= rows.Number("scale", "Time Scale",
                           "Multiplier from real time to game time: 1 is normal, 0 freezes, 2 runs at double "
                           "speed. Affects animation, physics and gameplay but not the editor UI.",
                           s.timeScale, Num(0.0, 100.0, 0.01, 2, " x"));
    changed |= rows.Number("maxdt", "Maximum Delta Time",
                           "Upper bound (seconds) on a single frame's time step. A hitch or a breakpoint is "
                           "clamped to this so objects never tunnel through each other.",
                           s.maximumDeltaTime, Num(0.01, 10.0, 0.005, 3, " s"));
    changed |= rows.Check("pause", "Pause When Unfocused",
                          "Freeze game time while the window is not focused.", s.pauseWhenUnfocused);
    rows.Note("The fixed update step is set in Project > Simulation.");
    if (changed) Settings::Sanitize(s);
    return changed;
}

// --- Navigation ---------------------------------------------------------------

bool DrawNavigationPage(Slate::Context& ui, const Rect& area, Settings::NavigationSettings& s) {
    RowLayout rows(ui, area, "ps.nav");
    bool changed = false;
    rows.Heading("Agent");
    changed |= rows.Number("radius", "Agent Radius", "Radius of the agent the navmesh is built for.",
                           s.agentRadius, Num(0.0, 100.0, 0.01, 2, " m"));
    changed |= rows.Number("height", "Agent Height", "Height clearance the agent needs.", s.agentHeight,
                           Num(0.01, 100.0, 0.01, 2, " m"));
    changed |= rows.Number("slope", "Max Slope", "Steepest slope (degrees) the agent can walk up.",
                           s.agentMaxSlope, Num(0.0, 90.0, 0.5, 1, " deg"));
    changed |= rows.Number("climb", "Step Height", "Tallest ledge (metres) the agent can step over.",
                           s.agentMaxClimb, Num(0.0, 100.0, 0.01, 2, " m"));

    rows.Heading("Voxelization");
    changed |= rows.Number("cellsize", "Cell Size", "Horizontal (XZ) rasterization resolution. Smaller is "
                           "more accurate but much slower to bake.",
                           s.cellSize, Num(0.01, 10.0, 0.01, 2, " m"));
    changed |= rows.Number("cellheight", "Cell Height", "Vertical (Y) rasterization resolution.", s.cellHeight,
                           Num(0.01, 10.0, 0.01, 2, " m"));

    rows.Heading("Regions & Detail");
    changed |= rows.Number("minregion", "Min Region Area",
                           "Islands of walkable area smaller than this (m^2) are discarded.", s.minRegionArea,
                           Num(0.0, 1.0e6, 1.0, 1));
    changed |= rows.Number("mergeregion", "Merge Region Area",
                           "Regions smaller than this (m^2) are merged into neighbours.", s.mergeRegionArea,
                           Num(0.0, 1.0e6, 1.0, 1));
    changed |= rows.Number("maxedge", "Max Edge Length",
                           "Contour edges longer than this (m) are subdivided.", s.maxEdgeLength,
                           Num(0.0, 10000.0, 0.5, 1, " m"));
    changed |= rows.Number("edgeerr", "Max Edge Error",
                           "Contour simplification error in voxels. Higher gives simpler, blockier edges.",
                           s.maxEdgeError, Num(0.1, 3.0, 0.05, 2));
    changed |= rows.Number("detaildist", "Detail Sample Distance",
                           "Detail-mesh sample spacing in voxels (0 disables the detail mesh).",
                           s.detailSampleDistance, Num(0.0, 100.0, 0.5, 1));
    changed |= rows.Number("detailerr", "Detail Sample Max Error",
                           "Detail-mesh maximum sampling error in voxels.", s.detailSampleMaxError,
                           Num(0.0, 100.0, 0.1, 2));
    if (changed) Settings::Sanitize(s);
    return changed;
}

// --- Registration -------------------------------------------------------------

namespace {
SettingsPageDesc MakePage(std::string id, std::string category, std::string title, std::string tooltip,
                          std::string_view configFile, f32 height) {
    SettingsPageDesc page;
    page.id = std::move(id);
    page.category = std::move(category);
    page.title = std::move(title);
    page.tooltip = std::move(tooltip);
    page.owner = "Engine";
    page.configFile = std::string(configFile);
    page.contentHeight = height;
    return page;
}
}  // namespace

RegistrationToken RegisterGeneralPage(SettingsPageRegistry& pages, Settings::GeneralSettings& settings,
                                      std::function<std::string()> projectName,
                                      std::function<std::string()> engineVersion) {
    SettingsPageDesc page = MakePage(std::string(Settings::kGeneralPageId), "Project", "General",
                                     "Application identity and metadata (Config/Project.json).",
                                     Settings::kGeneralConfigFile, 320);
    Settings::GeneralSettings* s = &settings;
    page.load = [s](const SerialValue& section) { *s = Settings::LoadGeneral(section); };
    page.save = [s] { return Settings::SaveGeneral(*s); };
    page.draw = [s, projectName = std::move(projectName), engineVersion = std::move(engineVersion)](
                    Slate::Context& ui, const Rect& r) {
        return DrawGeneralPage(ui, r, *s, projectName ? projectName() : std::string{},
                               engineVersion ? engineVersion() : std::string{});
    };
    return pages.Register(std::move(page));
}

RegistrationToken RegisterPhysicsPage(SettingsPageRegistry& pages, Settings::PhysicsSettings& settings) {
    SettingsPageDesc page = MakePage(std::string(Settings::kPhysicsPageId), "Engine", "Physics",
                                     "Gravity, solver and sleeping (Config/Physics.json).",
                                     Settings::kPhysicsConfigFile, 340);
    Settings::PhysicsSettings* s = &settings;
    page.load = [s](const SerialValue& section) { *s = Settings::LoadPhysics(section); };
    page.save = [s] { return Settings::SavePhysics(*s); };
    page.draw = [s](Slate::Context& ui, const Rect& r) { return DrawPhysicsPage(ui, r, *s); };
    return pages.Register(std::move(page));
}

RegistrationToken RegisterTimePage(SettingsPageRegistry& pages, Settings::TimeSettings& settings) {
    SettingsPageDesc page = MakePage(std::string(Settings::kTimePageId), "Engine", "Time",
                                     "Time scaling and delta-time clamping (Config/Time.json).",
                                     Settings::kTimeConfigFile, 180);
    Settings::TimeSettings* s = &settings;
    page.load = [s](const SerialValue& section) { *s = Settings::LoadTime(section); };
    page.save = [s] { return Settings::SaveTime(*s); };
    page.draw = [s](Slate::Context& ui, const Rect& r) { return DrawTimePage(ui, r, *s); };
    return pages.Register(std::move(page));
}

RegistrationToken RegisterNavigationPage(SettingsPageRegistry& pages, Settings::NavigationSettings& settings) {
    SettingsPageDesc page = MakePage(std::string(Settings::kNavigationPageId), "Engine", "Navigation",
                                     "Default navmesh agent and bake parameters (Config/Navigation.json).",
                                     Settings::kNavigationConfigFile, 470);
    Settings::NavigationSettings* s = &settings;
    page.load = [s](const SerialValue& section) { *s = Settings::LoadNavigation(section); };
    page.save = [s] { return Settings::SaveNavigation(*s); };
    page.draw = [s](Slate::Context& ui, const Rect& r) { return DrawNavigationPage(ui, r, *s); };
    return pages.Register(std::move(page));
}

}  // namespace Luma::Editor::Panels
