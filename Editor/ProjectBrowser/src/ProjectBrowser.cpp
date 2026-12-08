#include "Luma/Editor/ProjectBrowser.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>

#include "Luma/Core/Log.h"
#include "Luma/Slate/Icons.h"

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#undef LoadImage  // winuser.h macro collides with Slate::LoadImage
#endif

namespace Luma {
namespace fs = std::filesystem;
using Slate::Align;
using Slate::Color;
using Slate::Icon;
using Slate::Rect;

namespace {

fs::path DefaultProjectsRoot() {
    const char* profile = std::getenv("USERPROFILE");
    fs::path base = profile ? fs::path(profile) : fs::current_path();
    return base / "LumaProjects";
}

i64 NowEpochSeconds() {
    using namespace std::chrono;
    return duration_cast<seconds>(system_clock::now().time_since_epoch()).count();
}

const char* const kSortNames[] = {"Recently Opened", "Oldest First", "Name A-Z",
                                  "Name Z-A", "Engine Version"};

void RevealPath(const fs::path& path) {
#ifdef _WIN32
    const std::wstring w = path.wstring();
    ShellExecuteW(nullptr, L"open", L"explorer.exe",
                  (L"/select,\"" + w + L"\"").c_str(), nullptr, SW_SHOWNORMAL);
#else
    (void)path;
#endif
}

struct TemplateInfo {
    GameTemplate value;
    const char* title;
    const char* desc;
};

const std::array<TemplateInfo, 4>& Templates() {
    static const std::array<TemplateInfo, 4> kTemplates = {{
        {GameTemplate::Empty, "Empty", "Bare minimum setup."},
        {GameTemplate::FirstPerson, "First Person", "FPS controller + camera."},
        {GameTemplate::ThirdPerson, "Third Person", "Character, IK + camera."},
        {GameTemplate::TopDown, "Top Down", "Top-down character + camera."},
    }};
    return kTemplates;
}

}  // namespace

fs::path ProjectBrowser::RecentStorePath() {
    const char* local = std::getenv("LOCALAPPDATA");
    fs::path base = local ? fs::path(local) : DefaultProjectsRoot().parent_path();
    return base / "LumaEngine" / "RecentProjects.json";
}

ProjectBrowser::ProjectBrowser() {
    m_directory = DefaultProjectsRoot().string();
    m_recent.Load();
}

void ProjectBrowser::RegisterOpened(const fs::path& lumaFile) {
    std::string err;
    RecentProject rp;
    rp.file = fs::absolute(lumaFile);
    rp.lastOpened = NowEpochSeconds();
    if (auto project = Project::Load(lumaFile, &err)) {
        rp.name = project->Name();
        rp.id = project->Id();
        rp.engineVersion = project->EngineVersion();
    } else {
        rp.name = lumaFile.stem().string();
    }
    m_recent.Register(rp);
    m_recent.Save();
}

void ProjectBrowser::Rescan() {
    // Seed the recent list from the default projects folder the first time, so a
    // fresh install still shows existing projects. Thereafter the persisted
    // recent list is the source of truth.
    if (m_recent.Count() == 0) {
        for (const fs::path& file : DiscoverProjects(DefaultProjectsRoot())) {
            std::string err;
            if (auto project = Project::Load(file, &err)) {
                RecentProject rp;
                rp.file = fs::absolute(file);
                rp.name = project->Name();
                rp.id = project->Id();
                rp.engineVersion = project->EngineVersion();
                rp.lastOpened = 0;
                m_recent.Register(rp);
            }
        }
        if (m_recent.Count() > 0) m_recent.Save();
    }
    m_scanned = true;
}

void ProjectBrowser::CreateFromInputs(BrowserResult& result) {
    ProjectDesc desc;
    desc.name = m_name;
    desc.parentDirectory = m_directory;
    desc.gameTemplate = m_template;
    desc.generateContent = m_starterContent;
    // Seed from the selected template's shipped content (folder name == the
    // template's ToString value, e.g. "ThirdPerson"). Empty root -> bare project.
    if (!m_templateContentRoot.empty()) {
        desc.templateContentDir = m_templateContentRoot / ToString(m_template);
    }
    std::string err;
    if (auto project = Project::Create(desc, &err)) {
        RegisterOpened(project->ProjectFile());
        result.launch = true;
        result.projectFile = project->ProjectFile();
        m_status = "Created '" + project->Name() + "'";
    } else {
        m_status = err;
    }
}

const Slate::Image* ProjectBrowser::ProjectPreview(const fs::path& projectFile) {
    if (!m_renderer) return nullptr;
    // <projectDir>/Intermediate/Thumbnails/ProjectPreview.png (written by the
    // editor when it saves a scene).
    const fs::path preview =
        projectFile.parent_path() / "Intermediate" / "Thumbnails" / "ProjectPreview.png";
    const std::string key = preview.string();
    auto it = m_previewCache.find(key);
    if (it == m_previewCache.end()) {
        Slate::Image img;
        std::error_code ec;
        if (fs::exists(preview, ec)) img = Slate::LoadImage(*m_renderer, preview.string());
        it = m_previewCache.emplace(key, img).first;  // cache even an invalid result
    }
    return it->second.Valid() ? &it->second : nullptr;
}

std::vector<Slate::MenuEntry> ProjectBrowser::BuildProjectMenu(const RecentProject& entry,
                                                              BrowserResult& result) {
    Slate::MenuBuilder b;
    const fs::path file = entry.file;
    const bool exists = entry.Exists();
    b.BeginSection(entry.name);
    {
        Slate::MenuEntryOptions o;
        o.enabled = exists;
        b.AddEntry("Open Project", Icon::None,
                   [this, file, &result] {
                       RegisterOpened(file);
                       result.launch = true;
                       result.projectFile = file;
                   },
                   o);
    }
    {
        Slate::MenuEntryOptions o;
        o.enabled = exists;
        b.AddEntry("Show in File Explorer", Icon::None, [file] { RevealPath(file); }, o);
    }
    b.AddEntry("Copy Project Path", Icon::None,
               [this, file] { m_pendingClipboard = file.string(); });
    b.BeginSection();
    b.AddEntry(entry.pinned ? "Unpin" : "Pin", Icon::None, [this, file, entry] {
        m_recent.SetPinned(file, !entry.pinned);
        m_recent.Save();
    });
    b.AddEntry("Remove from Recent", Icon::None, [this, file] {
        m_recent.Remove(file);
        m_recent.Save();
    });
    return b.Build();
}

BrowserResult ProjectBrowser::Draw(Slate::Context& ui, f32 width, f32 height) {
    if (!m_scanned) Rescan();
    BrowserResult result;
    Slate::Theme& t = ui.theme();

    // A context-menu "Copy Project Path" runs its lambda without the ui context;
    // apply the deferred copy here.
    if (!m_pendingClipboard.empty()) {
        ui.SetClipboardText(m_pendingClipboard);
        m_status = "Copied path to clipboard";
        m_pendingClipboard.clear();
    }

    ui.Panel({0, 0, width, height}, t.windowBg);

    // Banner: subtle gradient with the Luma logo (image if available).
    // Token ramp: surface2 -> surface0 (top-to-bottom) for a clean fade.
    Rect banner{0, 0, width, 84};
    ui.GradientRect(banner, t.surface2, t.surface0);
    if (m_logo.Valid()) {
        f32 h = 56.0f;
        f32 w = h * m_logo.ContentAspect();
        ui.ImageUV(m_logo.texture, {24, (84 - h) * 0.5f, w, h},
                   m_logo.contentUV);
    } else {
        ui.LogoMark({40, 42}, 20.0f);
        ui.LabelIn({70, 12, 320, 42}, "LUMA", t.accentText, Align::Left, true);
        ui.LabelIn({72, 52, 320, 20}, "ENGINE", t.textDim, Align::Left);
    }
    ui.LabelIn({0, 0, width - 24, 84}, "Project Browser", t.textDim,
               Align::Right);

    // Tabs.
    const char* tabNames[] = {"Your Projects", "New Project", "About"};
    const f32 tabW = 150.0f;
    const f32 tabY = 84.0f;
    for (int i = 0; i < 3; ++i) {
        Rect r{24 + i * tabW, tabY, tabW, 40};
        if (ui.Tab(Slate::Context::ID(tabNames[i]), r, tabNames[i],
                   m_tab == i)) {
            m_tab = i;
        }
    }
    // Thin divider under the tab row instead of a heavy content box.
    ui.Panel({0, tabY + 40, width, 1}, t.panelBorder);

    const f32 footerH = 60.0f;
    const f32 setupH = 34.0f;
    const f32 setupY = height - footerH - setupH;
    const f32 contentTop = tabY + 40.0f + 20.0f;
    // Content sits directly on the window background (no bordered box).
    Rect content{40, contentTop, width - 80, setupY - contentTop - 12.0f};

    if (m_tab == 0) DrawYourProjects(ui, content, result);
    else if (m_tab == 1) DrawNewProject(ui, content, result);
    else DrawAbout(ui, content);

    // Setup Options (collapsible) + expanded panel drawn as an overlay.
    if (m_setupOpen) {
        Rect panel{0, setupY - 122, width, 122};
        ui.Panel(panel, t.header);
        ui.PanelBordered(panel, Color::RGBA(0, 0, 0, 0), t.panelBorder);
        f32 ox = 32.0f;
        f32 oy = panel.y + 18.0f;
        ui.Checkbox(Slate::Context::ID("vsync"), {ox, oy, 18, 18},
                    "Enable VSync", m_vsync);
        oy += 30.0f;
        ui.Checkbox(Slate::Context::ID("git"), {ox, oy, 18, 18},
                    "Initialize Git repository", m_gitInit);
        oy += 30.0f;
        ui.Checkbox(Slate::Context::ID("starter"), {ox, oy, 18, 18},
                    "Generate starter content", m_starterContent);
    }
    ui.CollapsingHeader(Slate::Context::ID("setup"),
                        {0, setupY, width, setupH}, "Setup Options",
                        m_setupOpen);

    // Footer: Options (left), status (center), Create Project (right).
    Rect footer{0, height - footerH, width, footerH};
    ui.Panel(footer, t.header);
    ui.Button(Slate::Context::ID("options"),
              {24, height - footerH + 11, 130, 38}, "Options...");
    if (!m_status.empty()) {
        // Errors stay in a non-accent red so they read as failure without
        // competing with the Luma blue accent.
        Color statusColor = m_status.rfind("Created", 0) == 0
                                ? t.textDim
                                : t.error;
        ui.LabelIn({170, height - footerH, width - 380, footerH}, m_status,
                   statusColor, Align::Left);
    }
    if (ui.Button(Slate::Context::ID("create"),
                  {width - 190, height - footerH + 11, 166, 38},
                  "Create Project")) {
        CreateFromInputs(result);
    }
    return result;
}

void ProjectBrowser::DrawNewProject(Slate::Context& ui, const Rect& content,
                                    BrowserResult& result) {
    Slate::Theme& t = ui.theme();
    f32 x = content.x + 24.0f;
    f32 y = content.y + 24.0f;
    f32 fieldW = content.w - 48.0f;

    ui.LabelIn({x, y, 120, 28}, "Name", t.textDim);
    ui.TextField(Slate::Context::ID("name"), {x + 130, y, fieldW - 130, 32},
                 m_name, "Project name");
    y += 48.0f;

    ui.LabelIn({x, y, 120, 28}, "Directory", t.textDim);
    ui.TextField(Slate::Context::ID("dir"), {x + 130, y, fieldW - 130, 32},
                 m_directory, "Parent directory");
    y += 64.0f;

    ui.LabelIn({x, y, 400, 24}, "Choose a template", t.text);
    y += 34.0f;

    const auto& templates = Templates();
    f32 gap = 16.0f;
    f32 cardW = (fieldW - gap * 3) / 4.0f;
    f32 cardH = cardW / 1.5f;  // template thumbnails are ~3:2
    for (usize i = 0; i < templates.size(); ++i) {
        Rect card{x + static_cast<f32>(i) * (cardW + gap), y, cardW, cardH};
        bool selected = m_template == templates[i].value;
        const Slate::Image& thumb =
            m_thumbnails[static_cast<usize>(templates[i].value)];
        bool clicked =
            thumb.Valid()
                ? ui.ImageCard(Slate::Context::ID(templates[i].title), card,
                               thumb.texture, selected)
                : ui.Card(Slate::Context::ID(templates[i].title), card,
                          templates[i].title, templates[i].desc, selected);
        if (clicked) m_template = templates[i].value;
    }
    y += cardH + 28.0f;

    ui.LabelIn({x, y, fieldW, 24},
               "Selecting a template initializes the project with default "
               "behaviors.",
               t.textDim);
    LUMA_UNUSED(result);
}

void ProjectBrowser::DrawYourProjects(Slate::Context& ui, const Rect& content,
                                      BrowserResult& result) {
    Slate::Theme& t = ui.theme();

    // Toolbar: search field (left) + sort combo (right).
    const f32 barH = 32.0f;
    const f32 sortW = 180.0f;
    Rect searchRect{content.x, content.y, content.w - sortW - 12.0f, barH};
    ui.TextField(Slate::Context::ID("proj-search"), searchRect, m_search, "Search projects");
    Rect sortRect{content.Right() - sortW, content.y, sortW, barH};
    const std::vector<std::string> sortItems(std::begin(kSortNames), std::end(kSortNames));
    m_sort = ui.Combo(Slate::Context::ID("proj-sort"), sortRect, sortItems, m_sort);

    const Rect grid{content.x, content.y + barH + 12.0f, content.w,
                    content.h - barH - 12.0f};

    const std::vector<RecentProject> view =
        m_recent.View(static_cast<RecentSort>(std::clamp(m_sort, 0, 4)), m_search);
    if (view.empty()) {
        ui.LabelIn(grid, m_search.empty()
                             ? "No projects yet - create one in the New Project tab."
                             : "No projects match your search.",
                   t.textDim, Align::Center);
        return;
    }

    const f32 gap = 16.0f;
    const f32 minCardW = 205.0f;
    const int columns = std::max(1, static_cast<int>((grid.w - 12.0f + gap) / (minCardW + gap)));
    const f32 cardW = (grid.w - 12.0f - gap * static_cast<f32>(columns - 1)) /
                      static_cast<f32>(columns);
    const f32 cardH = 188.0f;
    const f32 imageH = 116.0f;
    const usize rowCount = (view.size() + static_cast<usize>(columns) - 1) /
                           static_cast<usize>(columns);
    const f32 contentHeight = static_cast<f32>(rowCount) * (cardH + gap) - gap;
    ui.PushClip(grid);

    for (usize i = 0; i < view.size(); ++i) {
        const RecentProject& entry = view[i];
        const bool missing = !entry.Exists();
        const int column = static_cast<int>(i % static_cast<usize>(columns));
        const int row = static_cast<int>(i / static_cast<usize>(columns));
        Rect card{grid.x + column * (cardW + gap),
                  grid.y + row * (cardH + gap) - m_projectScroll, cardW, cardH};
        const bool hovered = card.Contains(ui.mouse());
        ui.PanelRoundedBordered(card, hovered ? t.cardHover : t.cardBg,
                                hovered ? t.accentMuted : t.panelBorder, t.rounding);

        Rect imageRect{card.x + 1.0f, card.y + 1.0f, card.w - 2.0f, imageH};
        ui.Panel(imageRect, t.surface2);
        if (const Slate::Image* preview = ProjectPreview(entry.file)) {
            ui.ImageUV(preview->texture, imageRect, preview->contentUV);
        } else {
            ui.LogoMark({imageRect.x + imageRect.w * 0.5f, imageRect.y + imageRect.h * 0.5f}, 24.0f);
        }
        if (entry.pinned) {
            ui.LabelIn({imageRect.x + 8.0f, imageRect.y + 6.0f, 60.0f, 18.0f}, "PINNED",
                       t.accentText, Align::Left);
        }
        if (missing) {
            ui.Panel(imageRect, Color::RGBA(120, 30, 30, 90));
            ui.LabelIn({imageRect.x, imageRect.Bottom() - 28.0f, imageRect.w, 24.0f},
                       "Project not found", t.error, Align::Center);
        }

        ui.LabelIn({card.x + 14.0f, card.y + imageH + 10.0f, card.w - 28.0f, 24.0f}, entry.name,
                   missing ? t.textDim : t.text, Align::Left, true);
        ui.LabelIn({card.x + 14.0f, card.y + imageH + 34.0f, card.w - 28.0f, 20.0f},
                   entry.file.parent_path().filename().string(), t.textDim);

        // Right-click (anywhere on the card) opens the context menu.
        const u64 menuId = Slate::Context::ID("proj-menu-" + entry.file.string());
        if (hovered && ui.mousePressed(1)) {
            ui.OpenMenuBelow(menuId, {ui.mouse().x, ui.mouse().y, 1.0f, 1.0f},
                             BuildProjectMenu(entry, result));
        }

        Rect openBtn{card.Right() - 86.0f, card.Bottom() - 38.0f, 72.0f, 28.0f};
        if (ui.Button(Slate::Context::ID("open-" + entry.file.string()), openBtn,
                      missing ? "Remove" : "Open")) {
            if (missing) {
                m_recent.Remove(entry.file);
                m_recent.Save();
            } else {
                RegisterOpened(entry.file);
                result.launch = true;
                result.projectFile = entry.file;
            }
        }
    }
    ui.PopClip();
    m_projectScroll = ui.VerticalScroll(Slate::Context::ID("project-grid"), grid, contentHeight,
                                        m_projectScroll);
}

void ProjectBrowser::DrawAbout(Slate::Context& ui, const Rect& content) {
    Slate::Theme& t = ui.theme();
    f32 x = content.x + 24.0f;
    f32 y = content.y + 24.0f;
    ui.LabelIn({x, y, content.w, 36}, "Luma Engine", t.text, Align::Left, true);
    y += 48.0f;
    ui.LabelIn({x, y, content.w, 24},
               "A production-grade Vulkan game engine.", t.textDim);
    y += 30.0f;
    ui.LabelIn({x, y, content.w, 24},
               "Project browser and editor built with Luma Slate, our own UI "
               "framework.",
               t.textDim);
}

}  // namespace Luma
