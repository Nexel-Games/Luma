#pragma once

#include <array>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

#include "Luma/Project/Project.h"
#include "Luma/Project/RecentProjects.h"
#include "Luma/RHI/Renderer.h"
#include "Luma/Slate/Context.h"
#include "Luma/Slate/Image.h"
#include "Luma/Slate/Menu.h"

namespace Luma {

// Result of a browser frame: when `launch` is set, the app should open the
// editor for `projectFile` (Godot-style: relaunch the exe with --project).
struct BrowserResult {
    bool launch = false;
    std::filesystem::path projectFile;
};

// The project browser screen (Cave-style): tabs for Your Projects / New Project
// / About, project creation with template selection, and opening existing
// projects. Drawn entirely with Luma Slate.
class ProjectBrowser {
public:
    ProjectBrowser();

    // Optional banner logo (loaded by the app).
    void SetLogo(const Slate::Image& logo) { m_logo = logo; }

    // Renderer used to load the cached last-view scene previews.
    void SetRenderer(Renderer* renderer) { m_renderer = renderer; }

    // Template thumbnails, indexed by GameTemplate.
    void SetTemplateThumbnail(GameTemplate tmpl, const Slate::Image& image) {
        m_thumbnails[static_cast<usize>(tmpl)] = image;
    }

    // Root of the shipped template content folders (e.g.
    // <editorContent>/Editor/Templates). Resolved engine-relative by the app so
    // it works from a packaged install. Each template's content is at
    // <root>/<TemplateName>/ (TemplateName == ToString(GameTemplate)). When set,
    // a new project is seeded from the selected template's content.
    void SetTemplateContentRoot(std::filesystem::path root) {
        m_templateContentRoot = std::move(root);
    }

    BrowserResult Draw(Slate::Context& ui, f32 width, f32 height);

private:
    void DrawNewProject(Slate::Context& ui, const Slate::Rect& content,
                        BrowserResult& result);
    void DrawYourProjects(Slate::Context& ui, const Slate::Rect& content,
                          BrowserResult& result);
    void DrawAbout(Slate::Context& ui, const Slate::Rect& content);
    void Rescan();

    struct ProjectEntry {
        std::string name;
        std::string templateName;
        std::filesystem::path file;
        Slate::Image preview;
    };

    void CreateFromInputs(BrowserResult& result);
    // Records a just-opened/created project in the recent list and persists it.
    void RegisterOpened(const std::filesystem::path& lumaFile);
    // The .luma store path for the recent list (%LOCALAPPDATA%/LumaEngine).
    static std::filesystem::path RecentStorePath();
    std::vector<Slate::MenuEntry> BuildProjectMenu(const RecentProject& entry,
                                                   BrowserResult& result);
    // The project's latest saved scene preview (from its Intermediate cache),
    // loaded once per browser session. Null when there is none yet.
    const Slate::Image* ProjectPreview(const std::filesystem::path& projectFile);

    int m_tab = 1;  // 0 = Your Projects, 1 = New Project, 2 = About
    std::string m_name = "Ancient Simulation";
    std::string m_directory;
    GameTemplate m_template = GameTemplate::ThirdPerson;
    std::string m_status;
    std::filesystem::path m_templateContentRoot;  // <editorContent>/Editor/Templates

    // Setup Options (collapsible footer section).
    bool m_setupOpen = false;
    bool m_vsync = true;
    bool m_gitInit = false;
    bool m_starterContent = true;

    std::vector<ProjectEntry> m_projects;
    bool m_scanned = false;
    f32 m_projectScroll = 0.0f;

    // Recent projects (persisted): the Your Projects tab, search and sorting.
    RecentProjects m_recent{RecentStorePath()};
    std::string m_search;
    int m_sort = 0;                   // index into the sort modes
    std::string m_pendingClipboard;   // path to copy to the clipboard next frame
    std::unordered_map<std::string, Slate::Image> m_previewCache;  // by preview path

    Slate::Image m_logo;
    Renderer* m_renderer = nullptr;
    std::array<Slate::Image, 4> m_thumbnails;
};

}  // namespace Luma
