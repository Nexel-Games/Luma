#include "Luma/Editor/Panels/GraphicsPages.h"

#include <algorithm>
#include <array>
#include <cstdio>

#include "Luma/Editor/Panels/SettingsRow.h"
#include "Luma/LumeX/Settings/LumeXProjectSettings.h"

namespace Luma::Editor::Panels {

namespace {

using Graphics::AntiAliasing;
using Graphics::QualityTier;
using Slate::Rect;

}  // namespace

bool DrawDisplayPage(Slate::Context& ui, const Rect& area, Graphics::DisplaySettings& s,
                     const std::string& activePresentMode) {
    RowLayout rows(ui, area, "ps.display");
    bool changed = false;

    rows.Heading("Presentation");
    changed |= rows.Check("vsync", "VSync",
                          "Present in step with the monitor refresh (FIFO). No tearing, but the frame rate is "
                          "capped at the refresh rate (usually 60 FPS). Overrides Present Mode.",
                          s.vsync);
    {
        const std::vector<std::string> items = {"FIFO (VSync)", "Mailbox (uncapped, no tearing)",
                                                "Immediate (uncapped, may tear)"};
        int index = static_cast<int>(s.presentMode);
        if (rows.Choice("present", "Present Mode",
                        "How finished frames reach the screen when VSync is off. Mailbox: newest frame "
                        "replaces the queued one, no tearing. Immediate: shown at once, lowest latency, may "
                        "tear. Unsupported modes fall back (Mailbox -> Immediate -> FIFO).",
                        items, index)) {
            s.presentMode = static_cast<PresentMode>(index);
            changed = true;
        }
    }
    if (!activePresentMode.empty()) rows.Note("Swapchain is using: " + activePresentMode);

    rows.Heading("Frame Rate");
    Slate::SpinBoxOptions fps;
    fps.min = 0.0;
    fps.max = 1000.0;
    fps.speed = 1.0;
    fps.delta = 1.0;
    fps.maxFractionalDigits = 0;
    fps.minFractionalDigits = 0;
    fps.suffix = " FPS";
    changed |= rows.Number("limit", "Frame Rate Limit",
                           "Maximum frames per second (0 = uncapped). Paced on the CPU with a precise timer, "
                           "independent of VSync.",
                           s.frameRateLimit, fps);
    changed |= rows.Number("bglimit", "Background Frame Rate Limit",
                           "Frame-rate cap while the window is unfocused or minimized (0 = use the limit "
                           "above). Saves power when you work in another application.",
                           s.backgroundFrameRateLimit, fps);
    rows.Note("0 = uncapped. Changes apply immediately.");

    rows.Heading("Editor");
    changed |= rows.Check("realtime", "Realtime Viewport",
                          "Re-render the 3D viewport every frame. When off, the viewport re-renders only when "
                          "the camera, the scene, materials or the viewport size change (plus a short settle "
                          "time for auto exposure), so an idle editor costs almost no GPU time.",
                          s.realtimeViewport);
    if (changed) Graphics::Sanitize(s);
    return changed;
}

bool DrawRenderingPage(Slate::Context& ui, const Rect& area, Graphics::RenderingSettings& s) {
    RowLayout rows(ui, area, "ps.rendering");
    bool changed = false;
    bool tierFieldChanged = false;

    rows.Heading("Quality");
    {
        const std::vector<std::string> items = {"Low", "Medium", "High", "Epic", "Custom"};
        int index = static_cast<int>(s.tier);
        if (rows.Choice("tier", "Quality Tier",
                        "Preset for resolution, anti-aliasing, bloom, shadows and texture filtering. Editing "
                        "any of those settings switches the tier to Custom.",
                        items, index)) {
            Graphics::ApplyTier(s, static_cast<QualityTier>(index));
            changed = true;
        }
    }
    {
        Slate::SpinBoxOptions o;
        o.min = 0.25;
        o.max = 2.0;
        o.sliderMin = 0.25;
        o.sliderMax = 2.0;
        o.delta = 0.05;
        o.maxFractionalDigits = 2;
        o.minFractionalDigits = 2;
        o.suffix = " x";
        tierFieldChanged |= rows.Number(
            "scale", "Render Scale",
            "3D resolution relative to the viewport's pixel size (already DPI-aware). Below 1 renders "
            "fewer pixels (faster, softer); above 1 supersamples (sharper, much slower: 1.5 = 2.25x the pixels).",
            s.renderScale, o);
    }
    {
        const std::vector<std::string> items = {"None", "FXAA", "TAA"};
        int index = static_cast<int>(s.antiAliasing);
        if (rows.Choice("aa", "Anti-Aliasing",
                        "Edge smoothing. FXAA is a cheap full-screen post filter; TAA is temporal "
                        "anti-aliasing (main viewport, stabilizes edges under motion); None skips the pass.",
                        items, index)) {
            s.antiAliasing = static_cast<AntiAliasing>(index);
            tierFieldChanged = true;
        }
    }
    tierFieldChanged |= rows.Check("bloom", "Bloom",
                                   "Allow bloom (glow around bright areas). Off skips the bloom chain even when a "
                                   "post-process volume enables it.",
                                   s.bloom);
    tierFieldChanged |= rows.Check("autoexp", "Auto Exposure",
                                   "Allow eye adaptation (histogram auto exposure). Off uses the fixed exposure "
                                   "of the post-process volume.",
                                   s.autoExposure);

    rows.Heading("Shadows");
    tierFieldChanged |= rows.Check("shadows", "Sun Shadows",
                                   "Cascaded shadow maps for the sun (first directional light). Off removes every "
                                   "shadow draw.",
                                   s.shadows);
    {
        const std::vector<u32> sizes = {512, 1024, 2048, 4096};
        const std::vector<std::string> items = {"512", "1024", "2048", "4096"};
        int index = IndexOf(sizes, s.shadowMapSize);
        if (rows.Choice("shadowsize", "Shadow Map Size",
                        "Resolution of each shadow cascade (texels per side). Higher is sharper but costs GPU "
                        "memory and fill rate (4096 = 256 MiB for four cascades).",
                        items, index)) {
            s.shadowMapSize = sizes[static_cast<usize>(index)];
            tierFieldChanged = true;
        }
    }
    {
        Slate::SpinBoxOptions o;
        o.min = 1;
        o.max = 4;
        o.speed = 0.05;
        i32 cascades = static_cast<i32>(s.maxShadowCascades);
        if (rows.Integer("cascades", "Max Shadow Cascades",
                         "Upper limit on each light's cascade count. Every cascade redraws the shadow casters it "
                         "covers.",
                         cascades, o)) {
            s.maxShadowCascades = static_cast<u32>(std::clamp(cascades, 1, 4));
            tierFieldChanged = true;
        }
    }
    {
        Slate::SpinBoxOptions o;
        o.min = 5.0;
        o.max = 2000.0;
        o.speed = 1.0;
        o.maxFractionalDigits = 0;
        o.minFractionalDigits = 0;
        o.suffix = " m";
        tierFieldChanged |= rows.Number("shadowdist", "Max Shadow Distance",
                                        "Upper limit on each light's shadow distance. Shorter distances "
                                        "concentrate texels near the camera (sharper) and cull more casters.",
                                        s.maxShadowDistance, o);
    }

    rows.Heading("Clustered Lighting");
    tierFieldChanged |= rows.Check("ltcarea", "Area Lights",
                                   "Soft area shading for point/spot (source radius), tube and rect lights. "
                                   "Off makes every light an infinitely small point (cheaper).",
                                   s.ltcAreaLights);
    {
        Slate::SpinBoxOptions grid;
        grid.min = 1;
        grid.max = 64;
        grid.speed = 0.1;
        int cx = static_cast<int>(s.clusterX), cy = static_cast<int>(s.clusterY), cz = static_cast<int>(s.clusterZ);
        bool gridChanged = false;
        gridChanged |= rows.Integer("clusterx", "Froxel Grid X",
                                    "Horizontal froxel count. The light-culling grid; more cells cull tighter "
                                    "at a small compute cost.", cx, grid);
        gridChanged |= rows.Integer("clustery", "Froxel Grid Y", "Vertical froxel count.", cy, grid);
        gridChanged |= rows.Integer("clusterz", "Froxel Depth Slices",
                                    "Depth slices along the view (exponential). More slices separate lights "
                                    "better front-to-back.", cz, grid);
        if (gridChanged) {
            s.clusterX = static_cast<u32>(cx);
            s.clusterY = static_cast<u32>(cy);
            s.clusterZ = static_cast<u32>(cz);
            tierFieldChanged = true;
        }
    }
    {
        Slate::SpinBoxOptions o;
        o.min = 1;
        o.max = 65536;
        o.speed = 4.0;
        int ml = static_cast<int>(s.maxLights);
        if (rows.Integer("maxlights", "Max Scene Lights",
                         "Upper bound on simultaneously active punctual lights.", ml, o)) {
            s.maxLights = static_cast<u32>(ml);
            tierFieldChanged = true;
        }
        Slate::SpinBoxOptions p;
        p.min = 1;
        p.max = 1024;
        p.speed = 1.0;
        int mpc = static_cast<int>(s.maxLightsPerCluster);
        if (rows.Integer("maxpercluster", "Max Lights / Froxel",
                         "Most lights evaluated in any one froxel; extras in a crowded cell are skipped.", mpc, p)) {
            s.maxLightsPerCluster = static_cast<u32>(mpc);
            tierFieldChanged = true;
        }
    }

    rows.Heading("Culling");
    changed |= rows.Check("frustum", "Frustum Culling",
                          "Skip objects outside the camera's view. Only turn off to debug bounds.",
                          s.frustumCulling);
    changed |= rows.Check("castercull", "Shadow Caster Culling",
                          "Skip shadow casters outside each cascade's volume (casters between the sun and the "
                          "cascade are kept).",
                          s.shadowCasterCulling);

    rows.Heading("Level of Detail");
    changed |= rows.Check("meshlods", "Mesh LODs",
                          "Draw simpler versions of meshes as they get smaller on screen. LODs are built in the "
                          "background the first time a mesh loads and cached in Intermediate/MeshLods.",
                          s.meshLods);
    {
        Slate::SpinBoxOptions o;
        o.min = -2;
        o.max = 3;
        o.speed = 0.05;
        changed |= rows.Integer("lodbias", "LOD Bias",
                                "Shifts every mesh's LOD choice: positive values switch to simpler LODs sooner "
                                "(faster), negative values keep detailed LODs longer.",
                                s.lodBias, o);
    }

    rows.Heading("Textures (applied on restart)");
    {
        const std::vector<u32> values = {1, 2, 4, 8, 16};
        const std::vector<std::string> items = {"1x (off)", "2x", "4x", "8x", "16x"};
        int index = IndexOf(values, s.maxAnisotropy);
        if (rows.Choice("aniso", "Max Anisotropy",
                        "Anisotropic filtering for material textures that request it (sharper at grazing "
                        "angles). Takes effect the next time the editor starts.",
                        items, index)) {
            s.maxAnisotropy = values[static_cast<usize>(index)];
            tierFieldChanged = true;
        }
    }
    {
        Slate::SpinBoxOptions o;
        o.min = -2.0;
        o.max = 4.0;
        o.speed = 0.05;
        o.delta = 0.25;
        o.maxFractionalDigits = 2;
        changed |= rows.Number("mipbias", "Texture Mip Bias",
                               "Added to the texture LOD (the engine's LOD bias). Positive values sample smaller "
                               "mips: blurrier but less bandwidth. Takes effect the next time the editor starts.",
                               s.textureMipBias, o);
    }

    if (tierFieldChanged) {
        changed = true;
        Graphics::Sanitize(s);
        s.tier = Graphics::MatchingTier(s);
    } else if (changed) {
        Graphics::Sanitize(s);
    }
    return changed;
}

RegistrationToken RegisterDisplayPage(SettingsPageRegistry& pages, Graphics::DisplaySettings& settings,
                                      std::function<std::string()> activePresentMode) {
    SettingsPageDesc page;
    page.id = std::string(Graphics::kDisplayPageId);
    page.category = "Engine";
    page.contentHeight = 440;  // 3 headers + 5 rows + 2 notes
    page.title = "Display & Frame Rate";
    page.tooltip = "VSync, present mode and frame-rate limits (Config/Graphics.json).";
    page.owner = "Engine";
    page.configFile = std::string(Graphics::kConfigFile);
    Graphics::DisplaySettings* s = &settings;
    page.load = [s](const SerialValue& section) { *s = Graphics::LoadDisplay(section); };
    page.save = [s] { return Graphics::SaveDisplay(*s); };
    page.draw = [s, active = std::move(activePresentMode)](Slate::Context& ui, const Rect& r) {
        return DrawDisplayPage(ui, r, *s, active ? active() : std::string{});
    };
    return pages.Register(std::move(page));
}

RegistrationToken RegisterRenderingPage(SettingsPageRegistry& pages, Graphics::RenderingSettings& settings) {
    SettingsPageDesc page;
    page.id = std::string(Graphics::kRenderingPageId);
    page.category = "Engine";
    page.contentHeight = 740;  // 6 headers + 15 rows
    page.title = "Rendering Quality";
    page.tooltip = "Quality tier, render scale, anti-aliasing, post effects, shadows, culling and texture "
                   "filtering (Config/Graphics.json).";
    page.owner = "Engine";
    page.configFile = std::string(Graphics::kConfigFile);
    Graphics::RenderingSettings* s = &settings;
    page.load = [s](const SerialValue& section) { *s = Graphics::LoadRendering(section); };
    page.save = [s] { return Graphics::SaveRendering(*s); };
    page.draw = [s](Slate::Context& ui, const Rect& r) { return DrawRenderingPage(ui, r, *s); };
    return pages.Register(std::move(page));
}

static bool DrawLumeXPage(Slate::Context& ui, const Rect& area) {
    auto& s = LumeX::LumeXProjectSettings::Global();
    RowLayout rows(ui, area, "lumex");
    bool changed = false;

    rows.Heading("LumeX Particles");
    changed |= rows.Check("enable", "Enable LumeX", "Master toggle for LumeX particle simulation and rendering.", s.enableLumeX);
    changed |= rows.Check("indirect", "Indirect Rendering", "Use GPU indirect draw commands for 3D mesh particles.", s.enableIndirectRendering);
    {
        int maxGpu = static_cast<int>(s.maxGpuParticles);
        if (rows.Integer("maxgpu", "Max GPU Particles", "Maximum GPU particle capacity.", maxGpu,
                         {.min = 4096, .max = 8000000, .speed = 1024})) {
            s.maxGpuParticles = static_cast<u32>(maxGpu);
            changed = true;
        }
        int memMb = static_cast<int>(s.gpuParticleMemoryBudgetMB);
        if (rows.Integer("gpumem", "GPU Memory Budget (MB)", "GPU particle buffer memory budget.", memMb,
                         {.min = 16, .max = 4096, .speed = 8})) {
            s.gpuParticleMemoryBudgetMB = static_cast<u32>(memMb);
            changed = true;
        }
        changed |= rows.Number("gpubudget", "GPU Frame Budget (ms)", "Target frame time budget for LumeX.", s.gpuFrameBudgetMs,
                               {.min = 0.5, .max = 33.3, .speed = 0.05});
    }

    rows.Heading("Volumetric Particle Budgets");
    changed |= rows.Check("vol.enable", "Enable Volumetric Effects", "Enable GPU 3D volumetric particle ray marching.", s.enableVolumetricEffects);
    changed |= rows.Check("vol.temp", "Temporal Accumulation", "Use temporal reprojection for volumetric ray marching.", s.enableVolumetricTemporal);
    {
        int vMem = static_cast<int>(s.volumetricMemoryBudgetMB);
        if (rows.Integer("vol.mem", "Volume Memory Budget (MB)", "Maximum 3D voxel grid memory budget.", vMem,
                         {.min = 8, .max = 512, .speed = 4})) {
            s.volumetricMemoryBudgetMB = static_cast<u32>(vMem);
            changed = true;
        }
        int vRes = static_cast<int>(s.volumetricMaxResolution);
        if (rows.Integer("vol.maxres", "Max Volume Resolution", "Maximum 3D grid resolution per axis.", vRes,
                         {.min = 16, .max = 160, .speed = 4})) {
            s.volumetricMaxResolution = static_cast<u32>(vRes);
            changed = true;
        }
    }
    changed |= rows.Number("vol.gpubudget", "Volumetric GPU Budget (ms)", "Target GPU frame time budget for volumetric rendering.", s.volumetricGpuBudgetMs,
                           {.min = 0.25, .max = 16.0, .speed = 0.05});
    changed |= rows.Number("vol.resscale", "Raymarch Resolution Scale", "Reduced-resolution factor for volumetric ray marching.", s.volumetricResolutionScale,
                           {.min = 0.25, .max = 1.0, .speed = 0.02});
    changed |= rows.Number("vol.lod", "Volumetric LOD Distance", "Distance beyond which volumetric raymarch steps are reduced.", s.volumetricLodDistance,
                           {.min = 5.0, .max = 500.0, .speed = 0.5});

    if (changed) s.Sanitize();
    return changed;
}

RegistrationToken RegisterLumeXPage(SettingsPageRegistry& pages) {
    SettingsPageDesc page;
    page.id = "Engine.LumeX";
    page.category = "Engine";
    page.contentHeight = 520;
    page.title = "LumeX & Volumetrics";
    page.tooltip = "Global LumeX particle simulation, GPU memory, and volumetric rendering budgets.";
    page.owner = "Engine";
    page.configFile = "LumeX.json";
    page.load = [](const SerialValue& section) {
        LumeX::LumeXProjectSettings::Global() = LumeX::LumeXProjectSettings::Deserialize(section);
    };
    page.save = [] { return LumeX::LumeXProjectSettings::Global().Serialize(); };
    page.draw = [](Slate::Context& ui, const Rect& r) { return DrawLumeXPage(ui, r); };
    return pages.Register(std::move(page));
}

}  // namespace Luma::Editor::Panels
