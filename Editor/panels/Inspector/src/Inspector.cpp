#include "Luma/Editor/Panels/Inspector.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <variant>
#include <vector>

#include "Luma/Asset/AssetRegistry.h"
#include "Luma/Core/Log.h"
#include "Luma/Editor/EditorIcons.h"
#include "Luma/Editor/Panels/MaterialSlots.h"
#include "Luma/Editor/Panels/SlotParameters.h"
#include "Luma/Scene/Prefab.h"
#include "Luma/Editor/Panels/StaticMeshSlot.h"
#include "Luma/Material/MaterialLibrary.h"
#include "Luma/Serialization/Json.h"
#include "Luma/Input/Engine/InputComponent.h"
#include "Luma/Audio/AudioBus.h"
#include "Luma/Audio/AudioPreview.h"
#include "Luma/Slate/AssetPicker.h"
#include "Luma/Slate/Icons.h"
#include "Luma/Scene/Components.h"
#include "Luma/LumeX/Assets/LumeXAssets.h"
#include "Luma/LumeX/Assets/LumeXAssetLoader.h"
#include "Luma/LumeX/Assets/LumeXParameterBindings.h"
#include "Luma/LumeX/Components/LumeXComponents.h"
#include "Luma/Slate/Menu.h"

namespace Luma::Editor::Panels {

using Slate::Align;
using Slate::Rect;

namespace {

// A color-row setter that looks the component up again when the floating picker
// reports a change (later in the frame), so it never holds a dangling reference.
template <typename C>
std::function<void(const Math::Vec3&)> SetVec3(Scene& scene, Entity e, Math::Vec3 C::*field) {
    Scene* s = &scene;
    return [s, e, field](const Math::Vec3& v) {
        if (!s->IsValid(e)) return;
        if (C* c = s->Registry().try_get<C>(e)) c->*field = v;
    };
}

// Spin box option presets: limits, drag speed, unit suffix.
Slate::SpinBoxOptions Opts(f64 speed, std::optional<f64> lo, std::optional<f64> hi,
                           std::string_view suffix = {}, int maxDigits = 3) {
    Slate::SpinBoxOptions o;
    o.speed = speed;
    o.min = lo;
    o.max = hi;
    o.suffix = suffix;
    o.maxFractionalDigits = maxDigits;
    return o;
}

// 0..1 values get a slider fill bar.
Slate::SpinBoxOptions Unit01(f64 speed = 0.005) {
    Slate::SpinBoxOptions o;
    o.speed = speed;
    o.min = 0.0;
    o.max = 1.0;
    o.sliderMin = 0.0;
    o.sliderMax = 1.0;
    return o;
}

// Combo over an enum field.
template <typename E>
void EnumCombo(InspectorRows& rows, std::string_view label, std::string_view key,
               const std::vector<std::string>& items, E& value) {
    int current = static_cast<int>(value);
    if (rows.Combo(label, key, items, current)) value = static_cast<E>(current);
}

// --- Built-in component drawers -------------------------------------------------

void DrawCanvas(InspectorRows& rows) {
    const auto& canvas = rows.scene.Registry().get<CanvasComponent>(rows.entity);
    auto& ui = rows.ui;
    const auto& theme = ui.theme();
    const auto id = rows.Id("canvas.asset.picker");
    const Rect slot{rows.x, rows.y + 3, rows.w, 45};
    const bool open = ui.IsMenuOpen(id);
    if (ui.Button(id, slot, "")) {
        Slate::MenuBuilder menu;
        const auto set = [scene = &rows.scene, entity = rows.entity](std::string value) {
            if (scene->IsValid(entity))
                if (auto* component = scene->Registry().try_get<CanvasComponent>(entity))
                    component->asset = std::move(value);
        };
        menu.BeginSection("Canvas Assets");
        Slate::MenuEntryOptions none;
        none.checked = canvas.asset.empty();
        menu.AddEntry("None", Slate::Icon::None, [set] { set({}); }, none);
        if (rows.panel.assetRegistry && rows.panel.virtualPathOf) {
            for (const auto* asset : rows.panel.assetRegistry->FilterByType(AssetType::Canvas)) {
                const auto path = rows.panel.virtualPathOf(asset->packagePath);
                if (path.empty()) continue;
                const auto reference = path + ".lcanvas";
                Slate::MenuEntryOptions option;
                option.checked = canvas.asset == reference || canvas.asset == path;
                menu.AddEntry(asset->assetName, Slate::Icon::Image, [set, reference] { set(reference); }, option);
            }
        }
        Slate::MenuOptions options;
        options.searchable = true;
        options.searchHint = "Search Canvas Assets";
        options.iconSize = 36;
        ui.OpenMenuBelow(id, slot, menu.Build(), options);
    }
    ui.PanelRoundedBordered(slot, theme.fieldBg, open ? theme.accent : theme.outline, theme.radius.sm);
    Slate::DrawIcon(ui, {slot.x + 8, slot.y + 10, 25, 25}, Slate::Icon::Image, theme.textDim);
    const Rect label{slot.x + 42, slot.y, std::max(0.0f, slot.w - 69), slot.h};
    ui.PushClip(label);
    ui.LabelIn(label, canvas.asset.empty() ? "Select Canvas Asset" :
               std::filesystem::path(canvas.asset).stem().string(), theme.text);
    ui.PopClip();
    Slate::DrawIcon(ui, {slot.Right() - 22, slot.y + 16, 14, 14},
                    open ? Slate::Icon::ChevronUp : Slate::Icon::ChevronDown, theme.textDim);
    rows.Space(54);
    const auto cameraId = rows.Id("canvas.camera.picker");
    const Rect cameraSlot{rows.x, rows.y + 2, rows.w, 42};
    const bool cameraOpen = ui.IsMenuOpen(cameraId);
    if (ui.Button(cameraId, cameraSlot, "")) {
        auto set = [scene = &rows.scene, entity = rows.entity](std::string name) {
            if (scene->IsValid(entity))
                if (auto* component = scene->Registry().try_get<CanvasComponent>(entity))
                    component->targetCamera = std::move(name);
        };
        Slate::MenuBuilder menu;
        menu.BeginSection("Target Camera");
        menu.AddEntry("Automatic", Slate::Icon::Camera, [set] { set({}); }, {.checked = canvas.targetCamera.empty()});
        std::map<std::string, usize> names;
        const auto cameras = rows.scene.Registry().view<const CameraComponent, const TransformComponent, const NameComponent>();
        for (const auto entity : cameras) {
            const auto& name = cameras.get<const NameComponent>(entity).name;
            if (!name.empty()) ++names[name];
        }
        for (const auto& [name, count] : names) {
            Slate::MenuEntryOptions option;
            option.checked = canvas.targetCamera == name;
            option.enabled = count == 1;
            if (!option.enabled) option.tooltip = "Give this camera a unique actor name before assigning it.";
            menu.AddEntry(name, Slate::Icon::Camera, [set, name] { set(name); }, option);
        }
        Slate::MenuOptions options;
        options.searchable = true;
        options.searchHint = "Search scene cameras";
        options.iconSize = 28;
        options.minWidth = cameraSlot.w;
        ui.OpenMenuBelow(cameraId, cameraSlot, menu.Build(), options);
    }
    ui.PanelRoundedBordered(cameraSlot, theme.fieldBg, cameraOpen ? theme.accent : theme.outline, theme.radius.sm);
    Slate::DrawIcon(ui, {cameraSlot.x + 8, cameraSlot.y + 9, 24, 24}, Slate::Icon::Camera, theme.textDim);
    const Rect cameraLabel{cameraSlot.x + 42, cameraSlot.y, std::max(0.0f, cameraSlot.w - 69), cameraSlot.h};
    ui.PushClip(cameraLabel);
    ui.LabelIn({cameraLabel.x, cameraLabel.y + 2, cameraLabel.w, 17}, "Target Camera", theme.textDim);
    ui.LabelIn({cameraLabel.x, cameraLabel.y + 17, cameraLabel.w, 22},
               canvas.targetCamera.empty() ? "Automatic" : canvas.targetCamera, theme.text);
    ui.PopClip();
    Slate::DrawIcon(ui, {cameraSlot.Right() - 22, cameraSlot.y + 14, 14, 14},
                    cameraOpen ? Slate::Icon::ChevronUp : Slate::Icon::ChevronDown, theme.textDim);
    rows.Space(52);
    if (const auto* descriptor = Components().Find("Canvas"))
        DrawReflectedComponent(rows, *descriptor, "asset", "targetCamera");
}

// The system asset a LumeX component spawns (same resolution as the LumeX
// scene system: an existing .lumex file, else the template preset), cached so
// the Details panel can read its user parameters every frame without I/O.
const LumeX::LumeXSystemAsset* ResolveLumeXSystemForDetails(const LumeX::LumeXComponent& comp) {
    struct Entry {
        std::filesystem::file_time_type stamp{};
        LumeX::LumeXSystemAsset asset;
    };
    static std::unordered_map<std::string, Entry> cache;
    std::error_code ec;
    if (const auto file = LumeX::ResolveLumeXAssetFile(comp.systemAsset)) {
        const std::string cacheKey = "file:" + file->string();
        const auto stamp = std::filesystem::last_write_time(*file, ec);
        auto it = cache.find(cacheKey);
        if (it != cache.end() && it->second.stamp == stamp) return &it->second.asset;
        Entry entry;
        entry.stamp = stamp;
        if (LumeX::LoadLumeXSystemAssetFile(*file, entry.asset)) {
            auto& slot = cache[cacheKey];
            slot = std::move(entry);
            return &slot.asset;
        }
    }
    const std::string preset = comp.templatePreset.empty() ? std::string("FX_Fire") : comp.templatePreset;
    auto it = cache.find("preset:" + preset);
    if (it == cache.end())
        it = cache.emplace("preset:" + preset, Entry{{}, LumeX::LumeXSystemAsset::MakeTemplate(preset)}).first;
    return &it->second.asset;
}

// Details "User Parameters" (Niagara component Override Parameters): the
// system's exposed controls as ranged sliders. Editing one stores a
// per-instance override that the LumeX scene system pushes live into the
// running effect; Reset drops the overrides back to the asset defaults.
void DrawLumeXUserParameters(InspectorRows& rows, LumeX::LumeXComponent& comp) {
    const LumeX::LumeXSystemAsset* sys = ResolveLumeXSystemForDetails(comp);
    if (!sys || sys->userParameterInfo.empty()) return;
    Slate::Context& ui = rows.ui;
    rows.SubHeading("User Parameters");
    for (const auto& info : sys->userParameterInfo) {
        const auto def = sys->userParameters.find(info.name);
        if (def == sys->userParameters.end()) continue;
        const std::string label = info.displayName.empty() ? info.name : info.displayName;
        const std::string key = "lumex.user." + info.name;
        const auto ov = comp.userParameters.values.find(info.name);
        const bool overridden = ov != comp.userParameters.values.end() && ov->second.index() == def->second.index();
        const LumeX::ParameterValue& current = overridden ? ov->second : def->second;
        const Slate::Rect labelRect{rows.x, rows.y, rows.NameColumn(), InspectorRows::kRowHeight};
        if (const auto* f = std::get_if<f32>(&current)) {
            f32 v = *f;
            Slate::SpinBoxOptions opt;
            opt.sliderMin = info.uiMin;
            opt.sliderMax = info.uiMax;
            opt.speed = std::max(0.001, static_cast<f64>(info.uiMax - info.uiMin) / 300.0);
            opt.maxFractionalDigits = 2;
            if (rows.Float(label, key, v, opt)) comp.userParameters.values[info.name] = v;
        } else if (const auto* i = std::get_if<i32>(&current)) {
            i32 v = *i;
            Slate::SpinBoxOptions opt;
            opt.sliderMin = info.uiMin;
            opt.sliderMax = info.uiMax;
            if (rows.Int(label, key, v, opt)) comp.userParameters.values[info.name] = v;
        } else if (const auto* b = std::get_if<bool>(&current)) {
            bool v = *b;
            if (rows.Check(label, key, v)) comp.userParameters.values[info.name] = v;
        } else if (const auto* v3 = std::get_if<Math::Vec3>(&current)) {
            Math::Vec3 v = *v3;
            if (info.isColor) {
                Scene* scene = &rows.scene;
                const Entity e = rows.entity;
                const std::string name = info.name;
                rows.Color(label, key, v, [scene, e, name](const Math::Vec3& c) {
                    if (auto* lc = scene->Registry().try_get<LumeX::LumeXComponent>(e))
                        lc->userParameters.values[name] = c;
                });
            } else if (rows.Vec3(label, key, v)) {
                comp.userParameters.values[info.name] = v;
            }
        } else {
            rows.ReadOnly(label, "(edit in the LumeX editor)");
        }
        if (!info.tooltip.empty()) ui.Tooltip(Slate::Context::ID(key + ".tip"), labelRect, info.tooltip);
    }
    if (!comp.userParameters.values.empty()) {
        const Slate::Rect btn{rows.x + rows.NameColumn(), rows.y + 2.0f, 132.0f, 20.0f};
        if (ui.Button(rows.Id("lumex.user.reset"), btn, "Reset to Defaults")) comp.userParameters.values.clear();
        rows.Space(28.0f);
    }
}

void DrawLumeX(InspectorRows& rows) {
    auto& comp = rows.scene.Registry().get<LumeX::LumeXComponent>(rows.entity);
    Slate::Context& ui = rows.ui;
    PanelContext& ctx = rows.panel;
    Slate::Theme& t = ui.theme();
    const f32 x = rows.x;
    const f32 w = rows.w;
    f32& y = rows.y;
    const Entity e = rows.entity;
    const std::string key = "insp.lumex." + std::to_string(entt::to_integral(e));

    const f32 kLabelW = rows.NameColumn();
    constexpr f32 kThumb = 48.0f;
    constexpr f32 kButton = 22.0f;
    const Rect row{x, y, w, kThumb + 6.0f};
    const bool hasAsset = !comp.systemAsset.empty();
    const std::string displayName = hasAsset
                                        ? std::filesystem::path(comp.systemAsset).stem().string()
                                        : std::string("None (Use Preset)");

    ui.LabelIn({x, row.y + (kThumb - 18.0f) * 0.5f + 3.0f, kLabelW - 4.0f, 18.0f}, "System Asset",
               t.textDim);

    const Rect thumb{x + kLabelW, row.y + 3.0f, kThumb, kThumb};
    const bool thumbHover = thumb.Contains(ui.mouse());
    ui.PanelRoundedBordered(thumb, t.surface2, thumbHover ? t.focusRing : t.outline, t.radius.sm,
                            thumbHover ? t.border.thick : t.border.hairline);
    const TextureHandle thumbTex =
        hasAsset && ctx.assetThumbnail ? ctx.assetThumbnail(comp.systemAsset) : 0;
    if (thumbTex) {
        ui.Image(thumbTex, thumb.Inset(2.0f, 2.0f));
    } else {
        Slate::DrawIcon(ui, thumb.Inset(12.0f, 12.0f), Slate::Icon::Shader,
                        hasAsset ? t.textDim : t.textDisabled);
    }
    if (thumbHover && hasAsset && ui.mouseDoubleClicked(0) && ctx.onBrowseToAsset) {
        ctx.onBrowseToAsset(comp.systemAsset);
    }
    ui.Tooltip(Slate::Context::ID(key + ".thumb"), thumb,
               hasAsset ? comp.systemAsset : std::string("No .lumex asset selected; using Template Preset."));

    const f32 cx = thumb.Right() + 6.0f;
    const Rect pick{cx, row.y + 3.0f, std::max(row.Right() - cx - 2.0f, 60.0f), kButton};
    const u64 pickId = Slate::Context::ID(key + ".pick");
    const bool pickHover = pick.Contains(ui.mouse());
    const bool pickOpen = ui.IsMenuOpen(pickId);
    ui.PanelRoundedBordered(pick, pickHover || pickOpen ? t.surface4 : t.surface3,
                            pickOpen ? t.focusRing : t.outline, t.radius.sm, t.border.hairline);
    if (hasAsset) {
        Slate::DrawIcon(ui, {pick.x + 6.0f, pick.y + 3.0f, 16.0f, 16.0f}, Slate::Icon::Shader, t.textDim);
    }
    ui.LabelIn({pick.x + (hasAsset ? 28.0f : 8.0f), pick.y,
                pick.w - (hasAsset ? 48.0f : 28.0f), pick.h},
               displayName, hasAsset ? t.text : t.textDim);
    Slate::DrawIcon(ui, {pick.Right() - 20.0f, pick.y + 4.0f, 14.0f, 14.0f}, Slate::Icon::ChevronDown,
                    t.textDim);

    Scene* scene = ctx.scene;
    auto assign = [scene, e](const std::string& path) {
        if (!scene || !scene->IsValid(e)) return;
        if (auto* c = scene->Registry().try_get<LumeX::LumeXComponent>(e)) {
            c->systemAsset = path;
            c->userParameters.values.clear();  // new asset: overrides no longer apply
            c->runtimeHandle = {};
        }
    };
    if (pickHover && ui.mousePressed(0) && !pickOpen) {
        Slate::MenuBuilder b;
        b.BeginSection("LumeX Effects (.lumex)");
        b.AddEntry("None (Use Preset)", Slate::Icon::Close, [assign] { assign({}); });
        if (ctx.assetRegistry && ctx.virtualPathOf) {
            for (const auto* asset : ctx.assetRegistry->FilterByType(AssetType::LumeX)) {
                const auto vpath = ctx.virtualPathOf(asset->packagePath);
                const std::string ref = vpath.empty() ? asset->packagePath.string() : (vpath + ".lumex");
                Slate::MenuEntryOptions opt;
                opt.checked = comp.systemAsset == ref || comp.systemAsset == vpath ||
                              comp.systemAsset == asset->packagePath.string();
                b.AddEntry(asset->assetName, Slate::Icon::Shader, [assign, ref] { assign(ref); }, opt);
            }
        }
        Slate::MenuOptions opt;
        opt.searchable = true;
        opt.searchHint = "Search LumeX Effects";
        ui.OpenMenuBelow(pickId, pick, b.Build(), opt);
    }

    const f32 btnY = pick.Bottom() + 4.0f;
    const Rect browseBtn{cx, btnY, 56.0f, 18.0f};
    const Rect clearBtn{browseBtn.Right() + 4.0f, btnY, 48.0f, 18.0f};
    if (ui.Button(Slate::Context::ID(key + ".browse"), browseBtn, "Browse") && hasAsset && ctx.onBrowseToAsset) {
        ctx.onBrowseToAsset(comp.systemAsset);
    }
    if (ui.Button(Slate::Context::ID(key + ".clear"), clearBtn, "Reset")) assign({});

    // Drop target: a LumeX Effect dragged from the Content Browser (Niagara:
    // dropping a system on the component's Asset slot).
    if (const Slate::DragPayload* drop = ui.AcceptDrop(row, "asset/lumex")) {
        assign(drop->data);
        LUMA_USER_INFO("LumeX", "Assigned '{}'", drop->data);
    }
    rows.Space(kThumb + 10.0f);

    static const std::vector<std::string> kPresets{
        "FX_FireVolumetric", "FX_FireComposite", "FX_Fire", "FX_ExplosionComposite", "FX_Explosion",
        "FX_Smoke", "FX_Sparks", "FX_Rain",
        "FX_Snow", "FX_MagicOrb", "FX_SwordTrail", "FX_Debris", "FX_Lightning", "FX_Fireflies"
    };
    int presetIdx = 0;
    for (int i = 0; i < static_cast<int>(kPresets.size()); ++i) {
        if (comp.templatePreset == kPresets[i]) { presetIdx = i; break; }
    }
    // An assigned System Asset overrides the preset, so the preset is only
    // offered while no asset is set.
    if (comp.systemAsset.empty() &&
        rows.Combo("Template Preset", "lumex.preset", kPresets, presetIdx)) {
        comp.templatePreset = kPresets[presetIdx];
        comp.userParameters.values.clear();  // new template: overrides no longer apply
        comp.runtimeHandle = {};
    }

    DrawLumeXUserParameters(rows, comp);
    rows.SubHeading("Playback");

    rows.Check("Enabled", "lumex.enabled", comp.enabled);
    rows.Check("Auto Activate", "lumex.autoActivate", comp.autoActivate);
    rows.Check("Looping", "lumex.looping", comp.looping);
    rows.Check("Visible", "lumex.visible", comp.visible);
    Slate::SpinBoxOptions speedOpt;
    speedOpt.delta = 0.05;
    speedOpt.min = 0.0;
    speedOpt.max = 10.0;
    rows.Float("Playback Speed", "lumex.speed", comp.playbackSpeed, speedOpt);
    i32 maxP = static_cast<i32>(comp.maxParticles);
    Slate::SpinBoxOptions maxOpt;
    maxOpt.delta = 64.0;
    maxOpt.min = 1.0;
    maxOpt.max = 100000.0;
    if (rows.Int("Max Particles", "lumex.maxParticles", maxP, maxOpt)) {
        comp.maxParticles = static_cast<u32>(maxP);
    }
    rows.ReadOnly("Active Particles", std::to_string(comp.activeParticles));
    rows.ReadOnly("Active Emitters", std::to_string(comp.activeEmitters));
}

void DrawTransform(InspectorRows& rows) {
    auto& tf = rows.scene.Registry().get<TransformComponent>(rows.entity);
    rows.Vec3("Position", "insp.pos", tf.position);
    rows.Vec3("Rotation", "insp.rot", tf.rotationEuler);
    rows.Vec3("Scale", "insp.scl", tf.scale);
}

// Mesh Renderer "Static Mesh" row (Unreal Details): thumbnail, searchable mesh
// picker, Use Selected / Browse / Reset; accepts dropped meshes.
void DrawStaticMeshRow(InspectorRows& rows, MeshRendererComponent& mr) {
    Slate::Context& ui = rows.ui;
    PanelContext& ctx = rows.panel;
    const f32 x = rows.x;
    const f32 w = rows.w;
    f32& y = rows.y;
    Slate::Theme& t = ui.theme();
    const Entity e = rows.entity;
    const std::string key = "insp.mesh." + std::to_string(entt::to_integral(e));
    // Same row as a material slot:
    //   Static Mesh [thumb]  [ SM_Rock                     v ]
    //                        (<-) (browse) (reset)   Static Mesh
    const f32 kLabelW = rows.NameColumn();
    constexpr f32 kThumb = 48.0f;
    constexpr f32 kButton = 22.0f;
    constexpr f32 kGap = 2.0f;
    const Rect row{x, y, w, kThumb + 6.0f};
    if (rows.staticMeshRowRect) *rows.staticMeshRowRect = row;
    const bool hasMesh = mr.UsesMeshAsset();
    const bool skeletalMesh = hasMesh && ctx.isSkeletalMesh && ctx.isSkeletalMesh(mr.mesh);
    const Slate::Icon meshIcon =
        skeletalMesh ? Slate::Icon::SkeletalMesh : Slate::Icon::StaticMesh;
    const std::string name = hasMesh ? AssetNameOf(mr.mesh) : std::string("None");

    ui.LabelIn({x, row.y + (kThumb - 18.0f) * 0.5f + 3.0f, kLabelW - 4.0f, 18.0f}, "Static Mesh",
               t.textDim);

    const Rect thumb{x + kLabelW, row.y + 3.0f, kThumb, kThumb};
    const bool thumbHover = thumb.Contains(ui.mouse());
    ui.PanelRoundedBordered(thumb, t.surface2, thumbHover ? t.focusRing : t.outline, t.radius.sm,
                            thumbHover ? t.border.thick : t.border.hairline);
    const TextureHandle meshThumbnail =
        hasMesh && ctx.assetThumbnail ? ctx.assetThumbnail(mr.mesh) : 0;
    if (meshThumbnail) ui.Image(meshThumbnail, thumb.Inset(2.0f, 2.0f));
    else Slate::DrawIcon(ui, thumb.Inset(12.0f, 12.0f), meshIcon,
                         hasMesh ? t.textDim : t.textDisabled);
    if (thumbHover && hasMesh && ui.mouseDoubleClicked(0) && ctx.onBrowseToAsset) {
        ctx.onBrowseToAsset(mr.mesh);
    }
    ui.Tooltip(Slate::Context::ID(key + ".thumb"), thumb,
               hasMesh ? mr.mesh : std::string("No static mesh: the Shape primitive is drawn."));

    // Picker: searchable list of every static mesh asset, plus None.
    const f32 cx = thumb.Right() + 6.0f;
    const Rect pick{cx, row.y + 3.0f, std::max(row.Right() - cx - 2.0f, 60.0f), kButton};
    const u64 pickId = Slate::Context::ID(key + ".pick");
    const bool pickHover = pick.Contains(ui.mouse());
    const bool pickOpen = ui.IsMenuOpen(pickId);
    ui.PanelRoundedBordered(pick, pickHover || pickOpen ? t.surface4 : t.surface3,
                            pickOpen ? t.focusRing : t.outline, t.radius.sm, t.border.hairline);
    if (hasMesh) {
        Slate::DrawIcon(ui, {pick.x + 6.0f, pick.y + 3.0f, 16.0f, 16.0f}, meshIcon, t.textDim);
    }
    ui.LabelIn({pick.x + (hasMesh ? 28.0f : 8.0f), pick.y,
                pick.w - (hasMesh ? 48.0f : 28.0f), pick.h},
               name, hasMesh ? t.text : t.textDim);
    Slate::DrawIcon(ui, {pick.Right() - 20.0f, pick.y + 4.0f, 14.0f, 14.0f}, Slate::Icon::ChevronDown,
                    t.textDim);
    // Menu actions run later: capture the scene + entity, never the component.
    Scene* scene = ctx.scene;
    const auto isSkeletalMesh = ctx.isSkeletalMesh;
    auto assign = [scene, e, isSkeletalMesh](const std::string& path) {
        if (!scene || !scene->IsValid(e)) return;
        if (auto* m = scene->Registry().try_get<MeshRendererComponent>(e)) {
            AssignStaticMesh(*m, path, isSkeletalMesh && isSkeletalMesh(path));
        }
    };
    if (pickHover && ui.mousePressed(0) && !pickOpen) {
        Slate::MenuBuilder b;
        b.BeginSection("Static Meshes");
        b.AddEntry("None", Slate::Icon::Close, [assign] { assign({}); },
                   {.tooltip = "Draw the Shape primitive instead."});
        if (ctx.listMeshes) {
            std::vector<std::string> meshes = ctx.listMeshes();
            std::sort(meshes.begin(), meshes.end(), [](const std::string& a, const std::string& b2) {
                const std::string na = AssetNameOf(a), nb = AssetNameOf(b2);
                return std::lexicographical_compare(
                    na.begin(), na.end(), nb.begin(), nb.end(),
                    [](char l, char r) { return std::tolower(static_cast<unsigned char>(l)) <
                                                std::tolower(static_cast<unsigned char>(r)); });
            });
            auto thumbnail = ctx.assetThumbnail;
            for (const std::string& candidate : meshes) {
                const bool skeletal = isSkeletalMesh && isSkeletalMesh(candidate);
                const Slate::MenuIcon icon =
                    skeletal
                        ? Slate::MenuIcon(Slate::Icon::SkeletalMesh)
                        : Slate::MenuIcon::Thumbnail(
                              [thumbnail, candidate] {
                                  return thumbnail ? thumbnail(candidate) : TextureHandle{0};
                              },
                              Slate::Icon::StaticMesh);
                b.AddEntry(AssetNameOf(candidate), icon, [assign, candidate] { assign(candidate); },
                           {.tooltip = candidate});
            }
        }
        b.EndSection();
        Slate::MenuOptions options;
        options.searchable = true;
        options.searchHint = "Search static meshes";
        options.iconSize = 32.0f;
        options.maxHeight = ui.displayHeight() * 0.45f;
        ui.OpenMenuBelow(pickId, pick, b.Build(), options);
    }
    ui.Tooltip(pickId ^ 0x7177ull, pick, hasMesh ? mr.mesh + "\nStatic Mesh" : "None");

    // Use Selected | Browse to Asset | Reset to Default.
    Rect btn{cx, pick.Bottom() + 4.0f, kButton, kButton};
    const f32 kindX = cx + 3.0f * (kButton + kGap) + 6.0f;
    if (ui.font().Measure("Static Mesh").x <= pick.Right() - kindX) {
        ui.LabelIn({kindX, btn.y, pick.Right() - kindX, kButton}, hasMesh ? "Static Mesh" : "Primitive",
                   t.textDisabled);
    }
    if (ui.IconTextButton(Slate::Context::ID(key + ".use"), btn, Slate::Icon::UseSelected, {}, Slate::Color::RGB(255, 255, 255)) &&
        ctx.selectedAsset) {
        const std::string selected = ctx.selectedAsset();
        auto isMesh = [&ctx](const std::string& path) {
            if (!ctx.listMeshes) return false;
            const std::vector<std::string> meshes = ctx.listMeshes();
            return std::find(meshes.begin(), meshes.end(), path) != meshes.end();
        };
        if (UseSelectedAssetForMesh(mr, selected, isMesh)) {
            mr.skeletal = ctx.isSkeletalMesh && ctx.isSkeletalMesh(selected);
            LUMA_USER_INFO("Meshes", "Assigned '{}'", selected);
        } else {
            LUMA_USER_WARN("Meshes", "Select a Static Mesh in the Content Browser first");
        }
    }
    ui.Tooltip(Slate::Context::ID(key + ".use.tip"), btn,
               "Use Selected Asset\nAssign the static mesh selected in the Content Browser.");
    btn.x += kButton + kGap;
    if (ui.IconTextButton(Slate::Context::ID(key + ".browse"), btn, Slate::Icon::Browse, {},
                          hasMesh ? Slate::Color::RGB(255, 255, 255) : t.textDisabled) &&
        hasMesh && ctx.onBrowseToAsset) {
        ctx.onBrowseToAsset(mr.mesh);
    }
    ui.Tooltip(Slate::Context::ID(key + ".browse.tip"), btn,
               "Browse to Asset\nShow the static mesh in the Content Browser.");
    btn.x += kButton + kGap;
    if (ui.IconTextButton(Slate::Context::ID(key + ".reset"), btn, Slate::Icon::Reset, {},
                          hasMesh ? Slate::Color::RGB(255, 255, 255) : t.textDisabled) &&
        hasMesh) {
        AssignStaticMesh(mr, {});
    }
    ui.Tooltip(Slate::Context::ID(key + ".reset.tip"), btn,
               "Reset to Default\nRemove the static mesh and draw the Shape primitive.");

    // Drop target: a static mesh dragged from the Content Browser.
    if (const Slate::DragPayload* drop = ui.AcceptDrop(row, "asset/mesh")) {
        AssignStaticMesh(mr, drop->data,
                         ctx.isSkeletalMesh && ctx.isSkeletalMesh(drop->data));
        LUMA_USER_INFO("Meshes", "Assigned '{}'", drop->data);
    }
    rows.Grid(row.y - 3.0f, row.h + 6.0f, x + kLabelW - 6.0f);
    y += row.h + 6.0f;
}

// Mesh Renderer "Materials" list: one row per section (thumbnail, picker,
// browse, clear, create instance; drop target), extra slots as Unused.
void DrawMaterialSlots(InspectorRows& rows, MeshRendererComponent& mr) {
    Slate::Context& ui = rows.ui;
    PanelContext& ctx = rows.panel;
    const f32 x = rows.x;
    const f32 w = rows.w;
    f32& y = rows.y;
    Slate::Theme& t = ui.theme();
    const Entity e = rows.entity;
    // A static mesh names its slots and supplies each slot's default material.
    const std::vector<MeshSlotInfo> meshSlots =
        mr.UsesMeshAsset() && ctx.meshSections ? ctx.meshSections(e) : std::vector<MeshSlotInfo>{};
    const u32 sections = meshSlots.empty()
                             ? std::max(ctx.sectionCount ? ctx.sectionCount(e) : 1u, 1u)
                             : static_cast<u32>(meshSlots.size());
    const u32 slotCount = std::max<u32>(sections, static_cast<u32>(mr.materials.size()));
    ui.LabelIn({x, y, w, 20}, "Materials", t.text);
    rows.Grid(y - 2.0f, 26.0f, 0.0f);
    ui.Tooltip(rows.Id("insp.mat.tip"), {x, y, w, 20},
               mr.UsesMeshAsset()
                   ? "Materials\nOne material per mesh section. Empty slots use the mesh's own "
                     "material. Drag a material from the Content Browser onto a slot."
                   : "Materials\nOne material per mesh section. Empty slots use the Default "
                     "Material. Drag a material from the Content Browser onto a slot.");
    y += 28.0f;
    // Unreal-style slot: label column | thumbnail | asset combo + actions.
    //   Element 0   [thumb]  [ M_Bricks                  v ]
    //                        (<-) (search) (reset)   Material Instance
    const f32 kLabelW = rows.NameColumn();
    constexpr f32 kThumb = 48.0f;
    constexpr f32 kButton = 22.0f;
    constexpr f32 kGap = 2.0f;
    for (u32 slot = 0; slot < slotCount; ++slot) {
        const bool unused = slot >= sections;
        const std::string path = slot < mr.materials.size() ? mr.materials[slot] : std::string{};
        const bool isDefault = path.empty();  // not overridden
        const std::string meshDefault =
            slot < meshSlots.size() ? meshSlots[slot].defaultMaterial : std::string{};
        const bool fromMesh = isDefault && !meshDefault.empty();
        const std::string shown = !isDefault  ? path
                                  : fromMesh ? meshDefault
                                             : std::string(Material::kDefaultMaterialPath);
        const usize slash = shown.find_last_of('/');
        const std::string name = shown.substr(slash + 1);
        const Rect row{x, y, w, kThumb + 6.0f};
        if (!unused && rows.materialSlotRects) rows.materialSlotRects->push_back(row);
        const std::string key = "insp.mat." + std::to_string(entt::to_integral(e)) + "." +
                                std::to_string(slot);

        // Label column, centred on the thumbnail.
        const Rect label{x, row.y + (kThumb - 18.0f) * 0.5f + 3.0f, kLabelW - 4.0f, 18.0f};
        const std::string slotLabel =
            unused                     ? "Unused " + std::to_string(slot)
            : slot < meshSlots.size() ? meshSlots[slot].name
                                      : "Element " + std::to_string(slot);
        ui.LabelIn(label, slotLabel, unused ? t.textDisabled : t.textDim);
        if (!unused && slot < meshSlots.size()) {
            ui.Tooltip(Slate::Context::ID(key + ".label"), label,
                       meshSlots[slot].name + "\nElement " + std::to_string(slot));
        }
        if (unused) {
            ui.Tooltip(Slate::Context::ID(key + ".unused"), label,
                       "Unused slot\nThe mesh has fewer sections; the slot is kept for meshes "
                       "with more.");
        }

        // Thumbnail: hover border; double-click opens the Material Editor.
        const Rect thumb{x + kLabelW, row.y + 3.0f, kThumb, kThumb};
        const bool thumbHover = thumb.Contains(ui.mouse());
        ui.PanelRoundedBordered(thumb, t.surface2, thumbHover ? t.focusRing : t.outline,
                                t.radius.sm, thumbHover ? t.border.thick : t.border.hairline);
        if (ctx.assetThumbnail) {
            if (TextureHandle tex = ctx.assetThumbnail(shown)) {
                ui.Image(tex, thumb.Inset(2.0f, 2.0f),
                         isDefault ? Slate::Color::RGBA(255, 255, 255, 150)
                                   : Slate::Color::RGB(255, 255, 255));
            }
        }
        if (thumbHover && ui.mouseDoubleClicked(0) && ctx.onOpenAsset) ctx.onOpenAsset(shown);
        ui.Tooltip(Slate::Context::ID(key + ".thumb"), thumb,
                   name + "\nDouble-click to open it in the Material Editor.");

        // Asset combo: name + chevron; opens a searchable material list.
        const f32 cx = thumb.Right() + 6.0f;
        const Rect pick{cx, row.y + 3.0f, std::max(row.Right() - cx - 2.0f, 60.0f), kButton};
        const u64 pickId = Slate::Context::ID(key + ".pick");
        const bool pickHover = pick.Contains(ui.mouse());
        const bool pickOpen = ui.IsMenuOpen(pickId);
        ui.PanelRoundedBordered(pick, pickHover || pickOpen ? t.surface4 : t.surface3,
                                pickOpen ? t.focusRing : t.outline, t.radius.sm,
                                t.border.hairline);
        ui.LabelIn({pick.x + 8.0f, pick.y, pick.w - 28.0f, pick.h},
                   fromMesh ? name : isDefault ? std::string("DefaultMaterial") : name,
                   isDefault ? t.textDim : t.text);
        Slate::DrawIcon(ui, {pick.Right() - 20.0f, pick.y + 4.0f, 14.0f, 14.0f},
                        Slate::Icon::ChevronDown, t.textDim);
        if (pickHover && ui.mousePressed(0) && !pickOpen) {
            Slate::MenuBuilder b;
            b.BeginSection("Actions");
            b.AddEntry("Create Material Instance", Slate::Icon::Plus,
                       [&mr, slot, lib = ctx.materials] {
                           if (!lib) return;
                           std::string error;
                           if (CreateInstanceForSlot(mr, slot, *lib, &error).empty()) {
                               LUMA_USER_ERROR("Materials",
                                               "Could not create a Material Instance: {}", error);
                           }
                       },
                       {.tooltip = "Create a Material Instance of this material next to it "
                                   "and assign it here."});
            b.EndSection();
            b.BeginSection("Materials");
            b.AddEntry(fromMesh || !meshDefault.empty() ? "Mesh Material" : "DefaultMaterial", {},
                       [&mr, slot] { AssignMaterialSlot(mr, slot, {}); },
                       {.tooltip = meshDefault.empty() ? std::string(Material::kDefaultMaterialPath)
                                                       : "The mesh's own material: " + meshDefault});
            if (ctx.listMaterials) {
                auto thumbnail = ctx.assetThumbnail;
                for (const std::string& candidate : ctx.listMaterials()) {
                    if (candidate == Material::kDefaultMaterialPath) continue;
                    const usize s2 = candidate.find_last_of('/');
                    b.AddEntry(candidate.substr(s2 + 1),
                               Slate::MenuIcon::Thumbnail(
                                   [thumbnail, candidate] {
                                       return thumbnail ? thumbnail(candidate) : TextureHandle{0};
                                   },
                                   Slate::Icon::Sphere),
                               [&mr, slot, candidate] { AssignMaterialSlot(mr, slot, candidate); },
                               {.tooltip = candidate});
                }
            }
            b.EndSection();
            Slate::MenuOptions options;
            options.searchable = true;
            options.searchHint = "Search materials";
            options.iconSize = 32.0f;
            options.maxHeight = ui.displayHeight() * 0.45f;
            ui.OpenMenuBelow(pickId, pick, b.Build(), options);
        }
        ui.Tooltip(pickId ^ 0x7177ull, pick,
                   shown + "\n" + (isDefault ? "Default Material" : ctx.materials &&
                                        ctx.materials->IsInstance(shown) ? "Material Instance"
                                                                         : "Material"));

        // Second line: Use Selected | Browse to Asset | Reset to Default, then
        // what kind of asset the slot holds.
        Rect btn{cx, pick.Bottom() + 4.0f, kButton, kButton};
        const bool instance = !isDefault && ctx.materials && ctx.materials->IsInstance(shown);
        const char* kind = fromMesh    ? "Mesh Material"
                           : isDefault ? "Default Material"
                           : instance  ? "Material Instance"
                                       : "Material";
        const f32 kindX = cx + 3.0f * (kButton + kGap) + 6.0f;
        if (ui.font().Measure(kind).x <= pick.Right() - kindX) {  // only when it fits
            ui.LabelIn({kindX, btn.y, pick.Right() - kindX, kButton}, kind, t.textDisabled);
        }
        if (ui.IconTextButton(Slate::Context::ID(key + ".use"), btn, Slate::Icon::UseSelected, {},
                              Slate::Color::RGB(255, 255, 255)) &&
            ctx.selectedAsset && ctx.materials) {
            const std::string selected = ctx.selectedAsset();
            if (UseSelectedAssetForSlot(mr, slot, selected, *ctx.materials)) {
                LUMA_USER_INFO("Materials", "Assigned '{}' to element {}", selected, slot);
            } else {
                LUMA_USER_WARN("Materials",
                               "Select a Material or Material Instance in the Content Browser "
                               "first");
            }
        }
        ui.Tooltip(Slate::Context::ID(key + ".use.tip"), btn,
                   "Use Selected Asset\nAssign the material selected in the Content Browser.");
        btn.x += kButton + kGap;
        if (ui.IconTextButton(Slate::Context::ID(key + ".browse"), btn, Slate::Icon::Browse, {},
                              Slate::Color::RGB(255, 255, 255)) &&
            ctx.onBrowseToAsset) {
            ctx.onBrowseToAsset(shown);
        }
        ui.Tooltip(Slate::Context::ID(key + ".browse.tip"), btn,
                   "Browse to Asset\nShow the material in the Content Browser.");
        btn.x += kButton + kGap;
        if (ui.IconTextButton(Slate::Context::ID(key + ".reset"), btn, Slate::Icon::Reset, {},
                              isDefault ? t.textDisabled : Slate::Color::RGB(255, 255, 255)) &&
            !isDefault) {
            AssignMaterialSlot(mr, slot, {});
        }
        ui.Tooltip(Slate::Context::ID(key + ".reset.tip"), btn,
                   meshDefault.empty() ? "Reset to Default\nUse the Default Material for this slot."
                                       : "Reset to Default\nUse the mesh's own material for this slot.");

        // Drop target: a material dragged from the Content Browser.
        if (!unused) {
            if (const Slate::DragPayload* drop = ui.AcceptDrop(row, "asset/material")) {
                AssignMaterialSlot(mr, slot, drop->data);
                LUMA_USER_INFO("Materials", "Assigned '{}' to element {}", drop->data, slot);
            }
        }
        rows.Grid(row.y - 3.0f, row.h + 6.0f, x + kLabelW - 6.0f);
        y += row.h + 6.0f;
        // The slot material's parameters, editable here (no Material Editor trip).
        if (!unused) DrawSlotParameters(rows, shown, slot);
    }
}

}  // namespace

void DrawMaterialAssetSlot(InspectorRows& rows, std::string_view label, std::string_view keyPrefix,
                           const std::string& currentPath,
                           std::function<void(const std::string&)> onAssign, u32 slotIndex) {
    Slate::Context& ui = rows.ui;
    PanelContext& ctx = rows.panel;
    const f32 x = rows.x;
    const f32 w = rows.w;
    f32& y = rows.y;
    Slate::Theme& t = ui.theme();
    constexpr f32 kThumb = 48.0f;
    constexpr f32 kButton = 22.0f;
    constexpr f32 kGap = 2.0f;
    const f32 kLabelW = rows.NameColumn();

    const bool isDefault = currentPath.empty();
    const std::string shown = isDefault ? std::string(Material::kDefaultMaterialPath) : currentPath;
    const usize slash = shown.find_last_of('/');
    const std::string name = slash == std::string::npos ? shown : shown.substr(slash + 1);
    const Rect row{x, y, w, kThumb + 6.0f};
    if (rows.materialSlotRects) rows.materialSlotRects->push_back(row);
    const std::string key = std::string(keyPrefix) + "." + std::to_string(entt::to_integral(rows.entity));

    // Label column
    const Rect labelRect{x, row.y + (kThumb - 18.0f) * 0.5f + 3.0f, kLabelW - 4.0f, 18.0f};
    ui.LabelIn(labelRect, label, t.textDim);

    // Thumbnail: hover border; double-click opens Material Editor.
    const Rect thumb{x + kLabelW, row.y + 3.0f, kThumb, kThumb};
    const bool thumbHover = thumb.Contains(ui.mouse());
    ui.PanelRoundedBordered(thumb, t.surface2, thumbHover ? t.focusRing : t.outline,
                            t.radius.sm, thumbHover ? t.border.thick : t.border.hairline);
    if (ctx.assetThumbnail) {
        if (TextureHandle tex = ctx.assetThumbnail(shown)) {
            ui.Image(tex, thumb.Inset(2.0f, 2.0f),
                     isDefault ? Slate::Color::RGBA(255, 255, 255, 150)
                               : Slate::Color::RGB(255, 255, 255));
        }
    }
    if (thumbHover && ui.mouseDoubleClicked(0) && ctx.onOpenAsset) ctx.onOpenAsset(shown);
    ui.Tooltip(Slate::Context::ID(key + ".thumb"), thumb,
               name + "\nDouble-click to open it in the Material Editor.");

    // Asset combo: name + chevron; opens searchable material list.
    const f32 cx = thumb.Right() + 6.0f;
    const Rect pick{cx, row.y + 3.0f, std::max(row.Right() - cx - 2.0f, 60.0f), kButton};
    const u64 pickId = Slate::Context::ID(key + ".pick");
    const bool pickHover = pick.Contains(ui.mouse());
    const bool pickOpen = ui.IsMenuOpen(pickId);
    ui.PanelRoundedBordered(pick, pickHover || pickOpen ? t.surface4 : t.surface3,
                            pickOpen ? t.focusRing : t.outline, t.radius.sm,
                            t.border.hairline);
    ui.LabelIn({pick.x + 8.0f, pick.y, pick.w - 28.0f, pick.h},
               isDefault ? std::string("DefaultMaterial") : name,
               isDefault ? t.textDim : t.text);
    Slate::DrawIcon(ui, {pick.Right() - 20.0f, pick.y + 4.0f, 14.0f, 14.0f},
                    Slate::Icon::ChevronDown, t.textDim);
    if (pickHover && ui.mousePressed(0) && !pickOpen) {
        Slate::MenuBuilder b;
        b.BeginSection("Actions");
        b.AddEntry("Create Material Instance", Slate::Icon::Plus,
                   [shown, onAssign, lib = ctx.materials] {
                       if (!lib || !onAssign) return;
                       MeshRendererComponent tmp;
                       tmp.materials.push_back(shown);
                       std::string error;
                       std::string created = CreateInstanceForSlot(tmp, 0, *lib, &error);
                       if (created.empty()) {
                           LUMA_USER_ERROR("Materials", "Could not create a Material Instance: {}", error);
                       } else {
                           onAssign(created);
                       }
                   },
                   {.tooltip = "Create a Material Instance of this material next to it and assign it here."});
        b.EndSection();
        b.BeginSection("Materials");
        b.AddEntry("DefaultMaterial", {},
                   [onAssign] { if (onAssign) onAssign({}); },
                   {.tooltip = std::string(Material::kDefaultMaterialPath)});
        if (ctx.listMaterials) {
            auto thumbnail = ctx.assetThumbnail;
            for (const std::string& candidate : ctx.listMaterials()) {
                if (candidate == Material::kDefaultMaterialPath) continue;
                const usize s2 = candidate.find_last_of('/');
                b.AddEntry(s2 == std::string::npos ? candidate : candidate.substr(s2 + 1),
                           Slate::MenuIcon::Thumbnail(
                               [thumbnail, candidate] {
                                   return thumbnail ? thumbnail(candidate) : TextureHandle{0};
                               },
                               Slate::Icon::Sphere),
                           [onAssign, candidate] { if (onAssign) onAssign(candidate); },
                           {.tooltip = candidate});
            }
        }
        b.EndSection();
        Slate::MenuOptions options;
        options.searchable = true;
        options.searchHint = "Search materials";
        options.iconSize = 32.0f;
        options.maxHeight = ui.displayHeight() * 0.45f;
        ui.OpenMenuBelow(pickId, pick, b.Build(), options);
    }
    ui.Tooltip(pickId ^ 0x7177ull, pick,
               shown + "\n" + (isDefault ? "Default Material"
                                         : (ctx.materials && ctx.materials->IsInstance(shown)
                                                ? "Material Instance"
                                                : "Material")));

    // Second line: Use Selected | Browse to Asset | Reset to Default, then kind label.
    Rect btn{cx, pick.Bottom() + 4.0f, kButton, kButton};
    const bool instance = !isDefault && ctx.materials && ctx.materials->IsInstance(shown);
    const char* kind = isDefault ? "Default Material" : (instance ? "Material Instance" : "Material");
    const f32 kindX = cx + 3.0f * (kButton + kGap) + 6.0f;
    if (ui.font().Measure(kind).x <= pick.Right() - kindX) {
        ui.LabelIn({kindX, btn.y, pick.Right() - kindX, kButton}, kind, t.textDisabled);
    }
    if (ui.IconTextButton(Slate::Context::ID(key + ".use"), btn, Slate::Icon::UseSelected, {},
                          Slate::Color::RGB(255, 255, 255)) &&
        ctx.selectedAsset && ctx.materials && onAssign) {
        const std::string selected = ctx.selectedAsset();
        MeshRendererComponent tmp;
        if (UseSelectedAssetForSlot(tmp, 0, selected, *ctx.materials)) {
            onAssign(tmp.materials[0]);
            LUMA_USER_INFO("Materials", "Assigned '{}' to {}", selected, label);
        } else {
            LUMA_USER_WARN("Materials", "Select a Material or Material Instance in the Content Browser first");
        }
    }
    ui.Tooltip(Slate::Context::ID(key + ".use.tip"), btn,
               "Use Selected Asset\nAssign the material selected in the Content Browser.");
    btn.x += kButton + kGap;
    if (ui.IconTextButton(Slate::Context::ID(key + ".browse"), btn, Slate::Icon::Browse, {},
                          Slate::Color::RGB(255, 255, 255)) &&
        ctx.onBrowseToAsset) {
        ctx.onBrowseToAsset(shown);
    }
    ui.Tooltip(Slate::Context::ID(key + ".browse.tip"), btn,
               "Browse to Asset\nShow the material in the Content Browser.");
    btn.x += kButton + kGap;
    if (ui.IconTextButton(Slate::Context::ID(key + ".reset"), btn, Slate::Icon::Reset, {},
                          isDefault ? t.textDisabled : Slate::Color::RGB(255, 255, 255)) &&
        !isDefault && onAssign) {
        onAssign({});
    }
    ui.Tooltip(Slate::Context::ID(key + ".reset.tip"), btn,
               "Reset to Default\nUse the Default Material for this slot.");

    if (const Slate::DragPayload* drop = ui.AcceptDrop(row, "asset/material")) {
        if (onAssign) onAssign(drop->data);
        LUMA_USER_INFO("Materials", "Assigned '{}' to {}", drop->data, label);
    }
    rows.Grid(row.y - 3.0f, row.h + 6.0f, x + kLabelW - 6.0f);
    y += row.h + 6.0f;
    DrawSlotParameters(rows, shown, slotIndex);
}

namespace {

void DrawMeshRenderer(InspectorRows& rows) {
    auto& mr = rows.scene.Registry().get<MeshRendererComponent>(rows.entity);
    DrawStaticMeshRow(rows, mr);
    // The primitive is only drawn while no static mesh is assigned.
    if (!mr.UsesMeshAsset()) {
        EnumCombo(rows, "Shape", "insp.shape", {"Cube", "Plane", "Sphere", "Cylinder"},
                  mr.primitive);
    }
    if (!mr.additionalSkeletalMeshes.empty()) {
        rows.SubHeading("Skeletal Assembly");
        rows.ReadOnly("Total Parts", std::to_string(mr.additionalSkeletalMeshes.size() + 1));
        for (usize i = 0; i < mr.additionalSkeletalMeshes.size(); ++i) {
            rows.ReadOnly("Part " + std::to_string(i + 2),
                          AssetNameOf(mr.additionalSkeletalMeshes[i]));
        }
    }
    DrawMaterialSlots(rows, mr);
}

void DrawAnimationPlayer(InspectorRows& rows) {
    auto& player = rows.scene.Registry().get<AnimationPlayerComponent>(rows.entity);
    std::vector<std::string> clips = rows.panel.listAnimations ? rows.panel.listAnimations()
                                                               : std::vector<std::string>{};
    clips.insert(clips.begin(), "None");
    auto selected = std::find(clips.begin() + 1, clips.end(), player.clip);
    if (!player.clip.empty() && selected == clips.end()) {
        clips.push_back(player.clip);
        selected = clips.end() - 1;
    }
    int current = player.clip.empty() ? 0 : static_cast<int>(selected - clips.begin());
    if (rows.Combo("Animation Clip", "insp.anim.clip", clips, current)) {
        player.clip = current == 0 ? std::string{} : clips[static_cast<usize>(current)];
        player.timeSeconds = 0.0;
    }
    rows.Check("Playing", "insp.anim.playing", player.playing);
    rows.Check("Looping", "insp.anim.looping", player.looping);
    rows.Float("Speed", "insp.anim.speed", player.speed, Opts(0.01, -4.0, 4.0, "x", 2));
    int rootMotion = static_cast<int>(player.rootMotion);
    if (rows.Combo("Root Motion", "insp.anim.rootmotion",
                   {"None", "In Place", "Drive Actor"}, rootMotion)) {
        player.rootMotion = static_cast<RootMotionMode>(rootMotion);
    }
}

// Reusable asset-reference row for a component field: the engine AssetPicker
// (thumbnail + searchable name dropdown + Browse/Clear + drag-drop), wired to the
// panel's asset services. `candidates` returns virtual paths; `assign` writes the
// field ("" clears). Use this for every asset slot so they look identical.
void DrawAssetField(InspectorRows& rows, std::string_view label, std::string_view key,
                    const std::string& current, Slate::Icon typeIcon, std::string dropType,
                    std::function<std::vector<std::string>()> candidates,
                    std::function<void(const std::string&)> assign,
                    std::function<void(const std::string&)> open = {}) {
    Slate::AssetPickerDesc d;
    d.label = std::string(label);
    d.key = std::string(key) + "." + std::to_string(entt::to_integral(rows.entity));
    d.current = current;
    d.typeIcon = typeIcon;
    d.searchHint = "Search";
    d.acceptDropType = std::move(dropType);
    auto thumb = rows.panel.assetThumbnail;
    if (thumb) d.thumbnail = thumb;
    d.items = [candidates, thumb, typeIcon]() {
        std::vector<Slate::AssetPickerItem> out;
        if (candidates) {
            for (const std::string& p : candidates()) {
                Slate::AssetPickerItem it;
                it.path = p;
                const usize s = p.find_last_of('/');
                it.name = s == std::string::npos ? p : p.substr(s + 1);
                it.icon = typeIcon;
                if (thumb) {
                    std::string pp = p;
                    it.thumbnail = [thumb, pp] { return thumb(pp); };
                }
                out.push_back(std::move(it));
            }
        }
        return out;
    };
    d.onAssign = std::move(assign);
    if (rows.panel.onBrowseToAsset) d.onBrowse = rows.panel.onBrowseToAsset;
    if (rows.panel.selectedAsset) d.selectedAsset = rows.panel.selectedAsset;
    if (open) d.onOpen = std::move(open);
    rows.y += Slate::AssetPicker(rows.ui, rows.x, rows.y, rows.w, rows.NameColumn(), d);
}

void DrawAnimationBlueprint(InspectorRows& rows) {
    auto& blueprint = rows.scene.Registry().get<AnimationBlueprintComponent>(rows.entity);
    Scene* scene = &rows.scene;
    const Entity e = rows.entity;
    DrawAssetField(
        rows, "Animation Blueprint", "insp.anim_bp.asset", blueprint.blueprint,
        Slate::Icon::AnimationClip, "asset/animation-blueprint", rows.panel.listAnimationBlueprints,
        [scene, e](const std::string& p) {
            if (scene->Registry().valid(e))
                scene->Registry().get<AnimationBlueprintComponent>(e).blueprint = p;
        });

    const bool skeletal = rows.scene.Registry().all_of<MeshRendererComponent>(rows.entity) &&
                          rows.scene.Registry().get<MeshRendererComponent>(rows.entity).skeletal;
    if (!skeletal) rows.ReadOnly("Preview", "Requires a skeletal mesh");
    rows.Check("Playing", "insp.anim_bp.playing", blueprint.playing);
    rows.Float("Speed", "insp.anim_bp.speed", blueprint.speed, Opts(0.01, -4.0, 4.0, "x", 2));
}

void DrawXGraph(InspectorRows& rows) {
    auto& xgraph = rows.scene.Registry().get<XGraphComponent>(rows.entity);
    Scene* scene = &rows.scene;
    const Entity e = rows.entity;
    DrawAssetField(
        rows, "XGraph Blueprint", "insp.xgraph.asset", xgraph.graph, Slate::Icon::Script,
        "asset/xgraph", rows.panel.listXGraphs,
        [scene, e](const std::string& p) {
            if (scene->Registry().valid(e)) scene->Registry().get<XGraphComponent>(e).graph = p;
        });

    if (rows.panel.onOpenXGraph && rows.panel.resolveAssetFile && !xgraph.graph.empty()) {
        if (rows.ui.Button(rows.Id("insp.xgraph.open"),
                           {rows.x, rows.y + 2.0f, rows.w, 24.0f}, "Open in XGraph Editor")) {
            if (auto file = rows.panel.resolveAssetFile(xgraph.graph))
                rows.panel.onOpenXGraph(*file);
        }
        rows.y += 28.0f;
    }

    rows.Check("Enabled", "insp.xgraph.enabled", xgraph.enabled);
    rows.Check("Run On Begin Play", "insp.xgraph.beginplay", xgraph.runOnBeginPlay);
    rows.Check("Run On Tick", "insp.xgraph.tick", xgraph.runOnTick);
}

// Combo bound to a string field, populated from `options`. Keeps the current
// value selectable even when it is not (or no longer) in the list.
void StringCombo(InspectorRows& rows, std::string_view label, std::string_view key,
                 std::vector<std::string> options, std::string& value, bool allowNone) {
    if (allowNone) options.insert(options.begin(), "None");
    auto it = std::find(options.begin() + (allowNone ? 1 : 0), options.end(), value);
    if (!value.empty() && it == options.end()) {
        options.push_back(value);
        it = options.end() - 1;
    }
    int current = value.empty() && allowNone ? 0 : static_cast<int>(it - options.begin());
    if (current < 0 || current >= static_cast<int>(options.size())) current = 0;
    if (rows.Combo(label, key, options, current)) {
        value = (allowNone && current == 0) ? std::string{} : options[static_cast<usize>(current)];
    }
}

void DrawAudioSource(InspectorRows& rows) {
    auto& src = rows.scene.Registry().get<AudioSourceComponent>(rows.entity);
    Scene* scene = &rows.scene;
    const Entity e = rows.entity;

    // Sound asset picker: drag a Sound from the Content Browser, or pick one.
    // Clicking "open" auditions it through the shared one-shot preview.
    auto openPreview = [&rows](const std::string& virtualPath) {
        if (!rows.panel.audioPreview || !rows.panel.resolveAssetFile) return;
        if (auto file = rows.panel.resolveAssetFile(virtualPath)) rows.panel.audioPreview->Play(*file);
    };
    DrawAssetField(
        rows, "Sound", "insp.audio.sound", src.sound, Slate::Icon::Sound, "asset/file",
        rows.panel.listSounds,
        [scene, e](const std::string& p) {
            if (scene->Registry().valid(e))
                scene->Registry().get<AudioSourceComponent>(e).sound = p;
        },
        openPreview);

    // Bus routing: a dropdown of the buses found across the project's mixers,
    // plus the implicit Master. The current value stays selectable even if no
    // mixer lists it (StringCombo appends it).
    {
        std::vector<std::string> buses;
        if (rows.panel.listAudioMixers && rows.panel.listMixerBuses) {
            for (const std::string& mix : rows.panel.listAudioMixers()) {
                for (const std::string& b : rows.panel.listMixerBuses(mix)) {
                    if (std::find(buses.begin(), buses.end(), b) == buses.end()) buses.push_back(b);
                }
            }
        }
        if (buses.empty()) buses.emplace_back(Audio::kMasterBusName);
        StringCombo(rows, "Bus", "insp.audio.bus", std::move(buses), src.bus, false);
    }

    // The remaining authoring properties come from reflection (volume, pitch,
    // loop, play-on-wake, spatialization, attenuation…), skipping the two drawn
    // above by hand.
    if (const auto* desc = Components().Find("AudioSource"))
        DrawReflectedComponent(rows, *desc, "sound", "bus");
}

void DrawAudioListener(InspectorRows& rows) {
    auto& listener = rows.scene.Registry().get<AudioListenerComponent>(rows.entity);
    rows.Check("Active", "insp.audio.listener.active", listener.active);
    rows.ReadOnly("Ears", "This actor's transform is where 3D audio is heard");
    if (!listener.active)
        rows.ReadOnly("Fallback", "Inactive — the primary camera is used as the listener");
}

void DrawInput(InspectorRows& rows) {
    auto& input = rows.scene.Registry().get<Input::InputComponent>(rows.entity);
    Scene* scene = &rows.scene;
    const Entity e = rows.entity;

    // Input Actions asset: the engine asset picker (thumbnail + dropdown).
    DrawAssetField(
        rows, "Input Actions", "insp.input.asset", input.inputAsset, Slate::Icon::Script,
        "asset/linput", rows.panel.listInputAssets,
        [scene, e](const std::string& p) {
            if (scene->Registry().valid(e)) scene->Registry().get<Input::InputComponent>(e).inputAsset = p;
        });

    // Default Action Map: a dropdown of the maps inside the selected asset.
    std::vector<std::string> maps =
        rows.panel.listActionMaps ? rows.panel.listActionMaps(input.inputAsset) : std::vector<std::string>{};
    StringCombo(rows, "Default Action Map", "insp.input.map", std::move(maps), input.defaultActionMap, true);

    rows.Text("Default Control Scheme", "insp.input.scheme", input.defaultControlScheme);
    rows.Check("Auto Enable Input", "insp.input.auto", input.autoEnableInput);
    rows.Check("Input Enabled", "insp.input.enabled", input.inputEnabled);
    rows.Int("Player Index", "insp.input.player", input.playerIndex, Opts(1.0, 0.0, 7.0, "", 0));

    // Device Assignment: a fixed-choice dropdown instead of free text.
    StringCombo(rows, "Device Assignment", "insp.input.device", {"Auto", "Manual"},
                input.deviceAssignmentMode, false);
}

void DrawCharacterController(InspectorRows& rows) {
    auto& controller = rows.scene.Registry().get<CharacterControllerComponent>(rows.entity);
    rows.Check("Player Controlled", "insp.character.player", controller.playerControlled);
    rows.Float("Move Speed", "insp.character.speed", controller.moveSpeed,
               Opts(0.1, 0.0, 30.0, " m/s", 1));
    rows.Text("Speed Parameter", "insp.character.speed_param", controller.speedParameter);
    rows.Text("Moving Parameter", "insp.character.moving_param", controller.movingParameter);
    rows.ReadOnly("Controls", "WASD / Arrow Keys while playing");

    rows.SubHeading("Physics");
    rows.Check("Use Physics", "insp.character.usephys", controller.usePhysics);
    if (controller.usePhysics) {
        rows.Float("Capsule Height", "insp.character.capsule_h", controller.capsuleHeight,
                   Opts(0.05, 0.1, 5.0, " m", 2));
        rows.Float("Capsule Radius", "insp.character.capsule_r", controller.capsuleRadius,
                   Opts(0.01, 0.05, 2.0, " m", 2));
        rows.Vec3("Capsule Offset", "insp.character.capsule_off", controller.capsuleOffset);
        rows.Float("Step Offset", "insp.character.step", controller.stepOffset,
                   Opts(0.01, 0.0, 2.0, " m", 2));
        rows.Float("Slope Limit", "insp.character.slope", controller.slopeLimitDeg,
                   Opts(1.0, 0.0, 89.0, " deg", 0));
        rows.Float("Jump Speed", "insp.character.jump", controller.jumpSpeed,
                   Opts(0.1, 0.0, 20.0, " m/s", 1));
        rows.Float("Air Control", "insp.character.air", controller.airControl,
                   Opts(0.01, 0.0, 1.0, "", 2));
        rows.Note("Capsule collider + gravity. Needs a collider on the ground to stand on.",
                  Slate::Color{170, 196, 222, 255});
    }
}

void DrawStartPosition(InspectorRows& rows) {
    auto& sp = rows.scene.Registry().get<StartPositionComponent>(rows.entity);
    Scene* scene = &rows.scene;
    const Entity e = rows.entity;
    auto assign = [scene, e](std::string StartPositionComponent::*field) {
        return [scene, e, field](const std::string& p) {
            if (scene->Registry().valid(e)) scene->Registry().get<StartPositionComponent>(e).*field = p;
        };
    };
    DrawAssetField(rows, "Character Mesh", "insp.start.mesh", sp.characterMesh,
                   Slate::Icon::Skeleton, "asset/mesh", rows.panel.listMeshes,
                   assign(&StartPositionComponent::characterMesh));
    DrawAssetField(rows, "Animation Blueprint", "insp.start.abp", sp.animationBlueprint,
                   Slate::Icon::AnimationClip, "asset/animation-blueprint",
                   rows.panel.listAnimationBlueprints,
                   assign(&StartPositionComponent::animationBlueprint));
    DrawAssetField(rows, "Controller Graph", "insp.start.graph", sp.controllerGraph,
                   Slate::Icon::Script, "asset/xgraph", rows.panel.listXGraphs,
                   assign(&StartPositionComponent::controllerGraph));
    DrawAssetField(rows, "Input Actions", "insp.start.input", sp.inputAsset, Slate::Icon::Script,
                   "asset/linput", rows.panel.listInputAssets,
                   assign(&StartPositionComponent::inputAsset));
    std::vector<std::string> maps =
        rows.panel.listActionMaps ? rows.panel.listActionMaps(sp.inputAsset) : std::vector<std::string>{};
    StringCombo(rows, "Default Action Map", "insp.start.map", std::move(maps), sp.defaultActionMap, true);
    rows.Float("Move Speed", "insp.start.speed", sp.moveSpeed, Opts(0.1, 0.0, 30.0, " m/s", 1));
    rows.Check("Spawn On Play", "insp.start.spawn", sp.spawnOnPlay);
    rows.Note("Spawns the character here on Play; the authored scene stays empty of a placed actor.",
              Slate::Color{170, 196, 222, 255});
}

void DrawCamera(InspectorRows& rows) {
    auto& cam = rows.scene.Registry().get<CameraComponent>(rows.entity);
    EnumCombo(rows, "Projection", "insp.camproj", {"Perspective", "Orthographic"},
              cam.projection);
    if (cam.projection == ProjectionType::Perspective) {
        rows.Float("Field of View", "insp.camfov", cam.fovYDegrees,
                   Opts(0.2, 5.0, 170.0, "°", 1));
    } else {
        rows.Float("Ortho Height", "insp.camortho", cam.orthoHeight,
                   Opts(0.05, 0.01, std::nullopt, " m"));
    }
    rows.Float("Near Clip", "insp.camnear", cam.nearZ, Opts(0.005, 0.001, std::nullopt, " m"));
    rows.Float("Far Clip", "insp.camfar", cam.farZ, Opts(1.0, 0.01, std::nullopt, " m", 1));
    // Sanitise values that may come from a hand-edited scene file (the
    // spin-box limits only apply to edits made here).
    cam.fovYDegrees = std::clamp(cam.fovYDegrees, 5.0f, 170.0f);
    cam.orthoHeight = std::max(cam.orthoHeight, 0.01f);
    cam.nearZ = std::max(cam.nearZ, 0.001f);
    cam.farZ = std::max(cam.farZ, cam.nearZ + 0.01f);
    rows.Check("Primary Camera", "insp.camprimary", cam.primary);
}

void DrawEnvironment(InspectorRows& rows) {
    auto& env = rows.scene.Registry().get<EnvironmentComponent>(rows.entity);
    rows.Color("Sky Tint", "insp.skytint", env.skyTint,
               SetVec3(rows.scene, rows.entity, &EnvironmentComponent::skyTint));

    rows.SubHeading("Atmosphere");
    rows.Check("Sky Enabled", "insp.skyon", env.skyEnabled);
    rows.Vec3("Rayleigh Scatter", "insp.rayscat", env.rayleighScattering);
    rows.Float("Rayleigh Height", "insp.rayh", env.rayleighScaleHeight,
               Opts(10.0, 0.0, std::nullopt, " m", 0));
    rows.Float("Mie Scatter", "insp.miescat", env.mieScattering,
               Opts(0.0001, 0.0, std::nullopt, {}, 6));
    rows.Float("Mie Absorption", "insp.mieabs", env.mieAbsorption,
               Opts(0.0001, 0.0, std::nullopt, {}, 6));
    rows.Float("Mie Height", "insp.mieh", env.mieScaleHeight,
               Opts(10.0, 0.0, std::nullopt, " m", 0));
    {
        Slate::SpinBoxOptions g = Unit01();
        g.min = g.sliderMin = -0.99;
        g.max = g.sliderMax = 0.99;
        rows.Float("Mie Anisotropy", "insp.mieg", env.mieAnisotropy, g);
    }
    rows.Float("Ozone Scale", "insp.ozone", env.ozoneScale, Opts(0.01, 0.0, std::nullopt));

    rows.SubHeading("Sky Post");
    rows.Float("Sky Intensity", "insp.skyi", env.skyIntensity, Opts(0.01, 0.0, std::nullopt));
    rows.Float("Saturation", "insp.sats", env.saturation, Opts(0.01, 0.0, 2.0));
    rows.Float("Exposure", "insp.exp", env.exposure,
               Opts(0.01, std::nullopt, std::nullopt, " EV"));

    rows.SubHeading("Ground & Ambient");
    rows.Color("Ground Color", "insp.groundcolor", env.groundColor,
               SetVec3(rows.scene, rows.entity, &EnvironmentComponent::groundColor));
    rows.Float("IBL Intensity", "insp.ibl", env.iblIntensity, Opts(0.01, 0.0, std::nullopt));
}

// A light's emission axis is the entity's local +Z — the direction the cone,
// arrow and rect-normal gizmos point and the tube's length runs along. We let
// the user set it as a vector by converting to/from the Transform's Euler
// rotation (degrees), preserving roll (Z) so the gizmo/undo/serialization all
// stay consistent. Matches TransformComponent::Matrix() (Y * X * Z order).
Math::Vec3 LightAimFromEuler(const Math::Vec3& eulerDeg) {
    using namespace Math;
    const f32 x = Radians(eulerDeg.x);
    const f32 y = Radians(eulerDeg.y);
    const f32 cx = std::cos(x);
    return Normalize(Vec3{std::sin(y) * cx, -std::sin(x), std::cos(y) * cx});
}

void SetEulerFromAim(Math::Vec3& eulerDeg, const Math::Vec3& dir) {
    using namespace Math;
    constexpr f32 kToDeg = 180.0f / kPi;
    const Vec3 a = Normalize(dir);
    const f32 pitch = std::asin(std::clamp(-a.y, -1.0f, 1.0f));
    // Near-vertical aim is a yaw singularity; keep the existing yaw there.
    if (std::cos(pitch) > 1e-4f) eulerDeg.y = std::atan2(a.x, a.z) * kToDeg;
    eulerDeg.x = pitch * kToDeg;
    // eulerDeg.z (roll) is left untouched.
}

void DrawLight(InspectorRows& rows) {
    auto& lc = rows.scene.Registry().get<LightComponent>(rows.entity);
    EnumCombo(rows, "Type", "insp.ltype", {"Directional", "Point", "Spot", "Tube", "Rect"}, lc.type);
    rows.Color("Color", "insp.lcolor", lc.color,
               SetVec3(rows.scene, rows.entity, &LightComponent::color));
    rows.Float("Intensity", "insp.lint", lc.intensity, Opts(0.05, 0.0, std::nullopt));
    // Emission direction (local +Z). Omnidirectional point lights have no aim,
    // so the field only shows when the light is directional (spot/tube/rect) or
    // a point light set to one-sided. Editing it rotates the entity to aim.
    if (lc.type != LightType::Point || lc.oneSided) {
        auto& tf = rows.scene.Registry().get<TransformComponent>(rows.entity);
        Math::Vec3 aim = LightAimFromEuler(tf.rotationEuler);
        if (rows.Vec3("Direction", "insp.ldir", aim) && Math::Dot(aim, aim) > 1e-8f)
            SetEulerFromAim(tf.rotationEuler, aim);
    }
    if (lc.type == LightType::Directional) {
        rows.SubHeading("Sun Disk");
        rows.Float("Disk Size", "insp.ldisks", lc.sunDiskSizeDeg,
                   Opts(0.01, 0.0, 30.0, "°", 2));
        rows.Float("Disk Intensity", "insp.ldiski", lc.sunDiskIntensity,
                   Opts(0.01, 0.0, std::nullopt));
    } else {
        // The tube is a box light: its X/Y/Z size defines the lit region, so it
        // has no spherical radius/falloff (those let light bleed through walls).
        if (lc.type != LightType::Tube) {
            rows.SubHeading("Attenuation");
            rows.Float("Radius", "insp.lrad", lc.attenuationRadius,
                       Opts(0.05, 0.0, std::nullopt, " m"));
            rows.Float("Falloff Power", "insp.lpow", lc.attenuationPower, Opts(0.01, 0.0, 16.0));
        }

        // Area / shape: physical emitter size (soft speculars, tube streak,
        // rect softbox). Source Radius is the emitter thickness, not the reach.
        rows.SubHeading("Shape");
        if (lc.type == LightType::Point || lc.type == LightType::Spot) {
            rows.Float("Source Radius", "insp.lsrc", lc.sourceRadius,
                       Opts(0.005, 0.0, std::nullopt, " m", 3));
        }
        if (lc.type == LightType::Tube) {
            // Box emitter: independent dimensions on the light's local X/Y/Z.
            rows.Float("Length (X)", "insp.llen", lc.length, Opts(0.02, 0.0, std::nullopt, " m"));
            rows.Float("Width (Y)", "insp.ltw", lc.rectWidth, Opts(0.02, 0.0, std::nullopt, " m"));
            rows.Float("Height (Z)", "insp.lth", lc.rectHeight, Opts(0.02, 0.0, std::nullopt, " m"));
        }
        if (lc.type == LightType::Rect) {
            rows.Float("Width", "insp.lrw", lc.rectWidth, Opts(0.02, 0.0, std::nullopt, " m"));
            rows.Float("Height", "insp.lrh", lc.rectHeight, Opts(0.02, 0.0, std::nullopt, " m"));
        }
        // One-sided focuses a radial light into the hemisphere it faces (the
        // Direction above), so a tube/point light can throw light one way.
        if (lc.type == LightType::Point || lc.type == LightType::Tube) {
            rows.Check("One-Sided", "insp.l1sided", lc.oneSided);
        }

        if (lc.type == LightType::Spot) {
            rows.Float("Inner Angle", "insp.lin", lc.innerAngleDeg,
                       Opts(0.2, 0.0, 89.0, "°", 1));
            rows.Float("Outer Angle", "insp.lout", lc.outerAngleDeg,
                       Opts(0.2, 0.0, 89.0, "°", 1));
        }
    }

    rows.SubHeading("Shadows");
    rows.Check("Cast Shadows", "insp.lshadows", lc.castShadows);
    rows.Int("Map Size", "insp.lmapsize", lc.shadowMapSize, Opts(4.0, 256.0, 8192.0, " px"));
    rows.Float("Bias", "insp.lbias", lc.shadowBias, Opts(0.0001, 0.0, 0.1, {}, 4));
    rows.Float("Normal Bias", "insp.lnbias", lc.normalBias, Opts(0.001, 0.0, 1.0, {}, 4));
    rows.Float("Softness", "insp.lsoft", lc.shadowSoftness, Opts(0.01, 0.0, std::nullopt));
    if (lc.type == LightType::Directional) {
        rows.Int("Cascades", "insp.lcascades", lc.cascadeCount, Opts(0.05, 1.0, 4.0));
        rows.Float("Shadow Distance", "insp.ldist", lc.shadowDistance,
                   Opts(0.5, 1.0, std::nullopt, " m", 1));
        rows.Float("Split Lambda", "insp.llambda", lc.cascadeSplitLambda, Unit01());
    }
}

void DrawPostProcess(InspectorRows& rows) {
    auto& pp = rows.scene.Registry().get<PostProcessComponent>(rows.entity);
    rows.Check("Enabled", "insp.ppenabled", pp.enabled);

    rows.SubHeading("Bloom");
    rows.Check("Enabled", "insp.pp.bloom", pp.bloomEnabled);
    rows.Float("Intensity", "insp.pp.bint", pp.bloomIntensity);
    rows.Float("Threshold", "insp.pp.bthr", pp.bloomThreshold);

    rows.SubHeading("Tone Mapping");
    EnumCombo(rows, "Tone Mapper", "insp.pp.tone", {"ACES", "Reinhard", "AgX", "Linear"},
              pp.toneMapper);
    rows.Float("Exposure", "insp.pp.exp", pp.exposure);
    rows.Check("Auto Exposure", "insp.pp.autoexp", pp.autoExposure);
    if (pp.autoExposure) {
        rows.Float("Speed", "insp.pp.aespd", pp.autoExposureSpeed);
        rows.Float("Min Brightness", "insp.pp.aemin", pp.autoExposureMin);
        rows.Float("Max Brightness", "insp.pp.aemax", pp.autoExposureMax);
    }

    rows.SubHeading("Ambient Occlusion");
    rows.Check("SSAO", "insp.pp.ssao", pp.ssaoEnabled);
    if (pp.ssaoEnabled) {
        rows.Float("Radius", "insp.pp.srad", pp.ssaoRadius);
        rows.Float("Intensity", "insp.pp.sint", pp.ssaoIntensity);
    }

    rows.SubHeading("Reflections");
    rows.Check("SSR", "insp.pp.ssr", pp.ssrEnabled);
    if (pp.ssrEnabled) rows.Float("Intensity", "insp.pp.sint2", pp.ssrIntensity);

    rows.SubHeading("Motion Blur");
    rows.Check("Enabled", "insp.pp.mb", pp.motionBlurEnabled);
    if (pp.motionBlurEnabled) rows.Float("Amount", "insp.pp.mbamt", pp.motionBlurAmount);

    rows.SubHeading("Depth of Field");
    EnumCombo(rows, "Method", "insp.pp.dof", {"Off", "Gaussian", "Circle Bokeh"}, pp.dofMethod);
    if (pp.dofMethod != PostProcessComponent::DOFMethod::None) {
        rows.Float("Focal Distance", "insp.pp.doffoc", pp.dofFocalDistance);
        rows.Float("Scale", "insp.pp.dofscale", pp.dofScale);
    }

    rows.SubHeading("Color Grading");
    rows.Check("Enabled", "insp.pp.cg", pp.colorGradingEnabled);
    if (pp.colorGradingEnabled) {
        rows.Float("Saturation", "insp.pp.cgsat", pp.colorGradingSaturation);
        rows.Float("Contrast", "insp.pp.cgcon", pp.colorGradingContrast);
        rows.Float("Gamma", "insp.pp.cggam", pp.colorGradingGamma);
    }

    rows.SubHeading("Vignette");
    rows.Check("Enabled", "insp.pp.vig", pp.vignetteEnabled);
    if (pp.vignetteEnabled) {
        rows.Float("Intensity", "insp.pp.vigint", pp.vignetteIntensity);
        rows.Float("Radius", "insp.pp.vigrad", pp.vignetteRadius);
    }

    rows.SubHeading("Film Grain");
    rows.Check("Enabled", "insp.pp.fg", pp.filmGrainEnabled);
    if (pp.filmGrainEnabled) rows.Float("Intensity", "insp.pp.fgint", pp.filmGrainIntensity);
}

InspectorDrawer EngineDrawer(std::string id, std::function<void(InspectorRows&)> draw) {
    InspectorDrawer d;
    d.componentId = std::move(id);
    d.owner = "Engine";
    d.draw = std::move(draw);
    return d;
}

void EnsureBuiltinInspectorDrawers() {
    static RegistrationSet builtins = RegisterBuiltinInspectorDrawers(InspectorDrawers());
}

// --- Multi-object editing helpers -----------------------------------------------
// Two component payloads are "equal" if their deterministic JSON matches. Cheap
// and exact for the fixed-shape structs the registry serializes.
bool PayloadEqual(const SerialValue& a, const SerialValue& b) {
    return WriteJson(a, false) == WriteJson(b, false);
}

const SerialValue* FindMember(const SerialValue& object, const std::string& key) {
    if (!object.IsObject()) return nullptr;
    for (const auto& [name, value] : object.Members())
        if (name == key) return &value;
    return nullptr;
}

// Copies into `target` only the members of `after` that changed from `before`,
// leaving every other field of `target` untouched. This is what keeps a
// multi-edit to one property from overwriting unrelated data on the other
// selected entities.
void ApplyChangedMembers(const SerialValue& before, const SerialValue& after, SerialValue& target) {
    if (!after.IsObject() || !target.IsObject()) return;
    for (const auto& [name, value] : after.Members()) {
        const SerialValue* old = FindMember(before, name);
        if (old && PayloadEqual(*old, value)) continue;  // unchanged this edit
        target[name] = value;
    }
}

}  // namespace

void InspectorPanel::PropagateMultiEdit(Scene& scene, Entity primary,
                                        const std::vector<Entity>& targets,
                                        bool suppressPropagation) {
    // Rebuild the baseline (and skip propagation) whenever the primary or the
    // set of co-selected entities changes, so a selection change never mirrors
    // stale edits. While a viewport gizmo drag is manipulating the selection,
    // propagation is also suppressed: the viewport already moves every selected
    // actor (and its subtree), so copying the primary's changed members here too
    // would fight it and flicker the actors and these rows. The baseline still
    // tracks the moving primary, so no delta is pending when the drag ends.
    const bool resync = primary != m_multiSnapshotEntity || targets != m_multiSnapshotTargets;
    m_mixedSections.clear();

    std::unordered_map<std::string, SerialValue> current;
    for (const ComponentDesc* desc : Components().All()) {
        if (!desc->has || !desc->write || !desc->has(scene, primary)) continue;
        SerialValue cur;
        desc->write(scene, primary, cur);

        if (!resync && !suppressPropagation) {
            auto prev = m_multiSnapshot.find(desc->id);
            if (prev != m_multiSnapshot.end() && !PayloadEqual(prev->second, cur)) {
                for (Entity target : targets) {
                    if (!scene.IsValid(target) || !desc->has(scene, target) || !desc->read) continue;
                    SerialValue tp;
                    desc->write(scene, target, tp);
                    ApplyChangedMembers(prev->second, cur, tp);
                    desc->read(scene, target, tp);
                }
            }
        }

        // Mixed-value note: does any co-selected entity hold a different value?
        for (Entity target : targets) {
            if (!scene.IsValid(target) || !desc->has(scene, target)) continue;
            SerialValue tp;
            desc->write(scene, target, tp);
            if (!PayloadEqual(cur, tp)) {
                m_mixedSections[desc->id] = true;
                break;
            }
        }

        current[desc->id] = std::move(cur);
    }

    m_multiSnapshot = std::move(current);
    m_multiSnapshotEntity = primary;
    m_multiSnapshotTargets = targets;
}

RegistrationSet RegisterBuiltinInspectorDrawers(InspectorDrawerRegistry& registry) {
    RegistrationSet set;
    InspectorDrawer name;
    name.componentId = "Name";
    name.owner = "Engine";
    name.hidden = true;  // the Inspector header shows (and the Outliner edits) the name
    set.Add(registry.Register(std::move(name)));
    InspectorDrawer prefabLink;
    prefabLink.componentId = kPrefabLinkComponentId;
    prefabLink.owner = "Engine";
    prefabLink.hidden = true;  // the prefab bar under the header shows the link
    set.Add(registry.Register(std::move(prefabLink)));
    set.Add(registry.Register(EngineDrawer("Transform", DrawTransform)));
    set.Add(registry.Register(EngineDrawer("MeshRenderer", DrawMeshRenderer)));
    set.Add(registry.Register(EngineDrawer("AnimationPlayer", DrawAnimationPlayer)));
    set.Add(registry.Register(EngineDrawer("AnimationBlueprint", DrawAnimationBlueprint)));
    set.Add(registry.Register(EngineDrawer("XGraph", DrawXGraph)));
    set.Add(registry.Register(EngineDrawer("Input", DrawInput)));
    set.Add(registry.Register(EngineDrawer("CharacterController", DrawCharacterController)));
    set.Add(registry.Register(EngineDrawer("StartPosition", DrawStartPosition)));
    set.Add(registry.Register(EngineDrawer("Camera", DrawCamera)));
    set.Add(registry.Register(EngineDrawer("AudioSource", DrawAudioSource)));
    set.Add(registry.Register(EngineDrawer("AudioListener", DrawAudioListener)));
    set.Add(registry.Register(EngineDrawer("Canvas", DrawCanvas)));
    set.Add(registry.Register(EngineDrawer("LumeX", DrawLumeX)));
    set.Add(registry.Register(EngineDrawer("Light", DrawLight)));
    set.Add(registry.Register(EngineDrawer("Environment", DrawEnvironment)));
    set.Add(registry.Register(EngineDrawer("PostProcess", DrawPostProcess)));
    return set;
}

InspectorPanel::InspectorPanel() { EnsureBuiltinInspectorDrawers(); }

std::vector<Slate::MenuEntry> InspectorPanel::BuildAddComponentMenu(
    Scene* scene, Entity e, std::function<void(Entity, const std::string&, int)> onAdd) {
    const UnresolvedComponents* kept =
        scene->IsValid(e) ? scene->Registry().try_get<UnresolvedComponents>(e) : nullptr;

    // Group by category, categories in first-registration order.
    std::vector<std::string> categories;
    std::map<std::string, std::vector<const ComponentDesc*>> byCategory;
    for (const ComponentDesc* d : Components().All()) {
        if (!d->userAddable) continue;
        const std::string cat = d->category.empty() ? std::string("Other") : d->category;
        if (!byCategory.contains(cat)) categories.push_back(cat);
        byCategory[cat].push_back(d);
    }

    Slate::MenuBuilder b;
    for (const std::string& cat : categories) {
        b.BeginSection(cat);
        for (const ComponentDesc* d : byCategory[cat]) {
            // Why the component can't be added (empty = it can).
            std::string blocked;
            if (d->has(*scene, e)) {
                blocked = "This entity already has a " + d->displayName + " (one per entity).";
            } else if (kept && kept->Find(d->id)) {
                blocked = "This entity keeps data for " + d->displayName +
                          " from a missing plugin; remove that first.";
            } else if (d->onePerScene) {
                for (Entity other : scene->Registry().view<entt::entity>()) {
                    if (other != e && d->has(*scene, other)) {
                        blocked = "The scene already has a " + d->displayName +
                                  " (one per scene).";
                        break;
                    }
                }
            }
            const std::string id = d->id;
            auto addEntry = [&](const std::string& label, const std::string& icon,
                                const std::string& tooltip, std::size_t variant) {
                Slate::MenuEntryOptions o;
                o.enabled = blocked.empty();
                o.tooltip = blocked.empty() ? tooltip : blocked;
                b.AddEntry(label, MenuIconByName(icon),
                           [scene, e, id, variant, onAdd] {
                               const ComponentDesc* desc = Components().Find(id);
                               if (!desc || !scene->IsValid(e) || desc->has(*scene, e)) return;
                               if (onAdd) {
                                   onAdd(e, id, variant == SIZE_MAX ? -1 : static_cast<int>(variant));
                               } else if (variant == SIZE_MAX) {
                                   desc->add(*scene, e);
                               } else if (variant < desc->variants.size()) {
                                   desc->variants[variant].apply(*scene, e);
                               }
                           },
                           o);
            };
            if (d->variants.empty()) {
                addEntry(d->displayName, d->icon, d->tooltip, SIZE_MAX);
            } else {
                for (std::size_t i = 0; i < d->variants.size(); ++i) {
                    const ComponentVariant& v = d->variants[i];
                    addEntry(v.displayName, v.icon.empty() ? d->icon : v.icon,
                             v.tooltip.empty() ? d->tooltip : v.tooltip, i);
                }
            }
        }
        b.EndSection();
    }
    return b.Build();
}

std::vector<Slate::MenuEntry> InspectorPanel::BuildComponentMenu(
    Scene* scene, Entity e, const ComponentDesc& desc,
    std::function<void(Entity, const std::string&)> onRemove,
    std::function<void(Entity, const std::string&)> onReset) {
    using Slate::Icon;
    const std::string id = desc.id;
    auto apply = [scene, e, id, onRemove, onReset](bool remove) {
        const ComponentDesc* d = Components().Find(id);
        if (!d || !scene->IsValid(e) || !d->has(*scene, e)) return;
        if (remove) {
            if (onRemove) onRemove(e, id); else d->remove(*scene, e);
        } else {
            if (onReset) onReset(e, id); else d->reset(*scene, e);
        }
    };

    Slate::MenuBuilder b;
    b.BeginSection("Component");
    Slate::MenuEntryOptions reset;
    reset.tooltip = "Restore every property of this component to its default.";
    b.AddEntry("Reset to Defaults", Icon::Reset,
               [this, apply] {
                   ClosePopups();
                   apply(false);
               },
               reset);
    Slate::MenuEntryOptions removeOpts;
    removeOpts.enabled = desc.userAddable;
    removeOpts.tooltip = removeOpts.enabled
                             ? "Remove this component from the entity."
                             : "Every entity needs a " + desc.displayName + ".";
    b.AddEntry("Remove Component", Icon::Trash,
               [this, apply] {
                   ClosePopups();
                   apply(true);
               },
               removeOpts);
    return b.Build();
}

void InspectorPanel::RequestRemoveUnresolved(Entity e, std::string componentId) {
    m_pendingRemoveEntity = e;
    m_pendingRemoveId = std::move(componentId);
}

void InspectorPanel::ConfirmRemoveUnresolved(Scene& scene) {
    const Entity e = m_pendingRemoveEntity;
    const std::string id = m_pendingRemoveId;
    CancelRemoveUnresolved();
    if (!scene.IsValid(e)) return;
    auto* kept = scene.Registry().try_get<UnresolvedComponents>(e);
    if (!kept || !kept->Remove(id)) return;
    if (kept->payloads.empty()) scene.Registry().remove<UnresolvedComponents>(e);
    LUMA_USER_INFO("Inspector", "Removed the kept data of '{}'", id);
}

void InspectorPanel::CancelRemoveUnresolved() {
    m_pendingRemoveEntity = kNullEntity;
    m_pendingRemoveId.clear();
}

void InspectorPanel::DrawSectionHeader(Slate::Context& ui, PanelContext& /*ctx*/,
                                       const Rect& body, f32& y, f32 x, f32 w,
                                       std::string_view title, u64 menuKey,
                                       std::vector<Slate::MenuEntry> menu, Slate::Color tick) {
    Slate::Theme& t = ui.theme();
    const Rect band{body.x, y, body.w, 26};
    ui.Panel(band, t.surface2);
    ui.Panel({band.x, band.Bottom() - 1.0f, band.w, 1.0f}, t.separator);
    ui.Panel({body.x, y, 2, 26}, tick);
    ui.Heading({x, y, w, 26}, title, t.text);
    if (ui.mousePressed(1) && band.Contains(ui.mouse())) {
        ui.OpenMenu(menuKey, ui.mouse(), std::move(menu));
    }
    y += 32.0f;
}

void InspectorPanel::Draw(Slate::Context& ui, const Slate::Rect& body, PanelContext& ctx) {
    Slate::Theme& t = ui.theme();
    m_slotRects.clear();
    m_meshRowRect = {};
    m_drawnSections.clear();
    m_pickers.BeginFrame();

    if (ctx.inspectedAsset && ctx.assetRegistry) {
        if (const AssetData* asset = ctx.assetRegistry->Lookup(ctx.inspectedAsset()); asset && !asset->IsFolder()) {
            DrawAsset(ui, body, ctx, *asset);
            return;
        }
    }
    if (!ctx.scene->IsValid(*ctx.selected)) {
        ui.LabelIn({body.x, body.y + 8, body.w, 22}, "  No selection", t.textDim);
        return;
    }
    const Entity selected = *ctx.selected;
    // Selection changed — close popups so they don't target the previous
    // entity's components, and jump the content scroll back to the top.
    if (selected != m_lastSelected) {
        ClosePopups();
        m_lastSelected = selected;
        m_scroll = 0.0f;
    }
    Scene& scene = *ctx.scene;
    auto& reg = scene.Registry();

    // Multi-object editing: the entities selected alongside the primary one.
    // Edits to a shared component on the primary mirror to these (per changed
    // property). Empty for a single selection, so the single-select path below
    // is unchanged.
    std::vector<Entity> multiTargets;
    if (ctx.selection) {
        for (Entity e : *ctx.selection)
            if (e != selected && scene.IsValid(e)) multiTargets.push_back(e);
    }
    PropagateMultiEdit(scene, selected, multiTargets, ctx.gizmoDragging);

    const f32 x = body.x + 12.0f;
    f32 y = body.y + 12.0f;
    const f32 w = body.w - 24.0f;

    // Header: entity name + "Add" component picker (Unreal Details panel).
    const u64 addId = RowId("insp.addcomp", selected);
    const Rect addBtn{body.Right() - 84.0f, y, 72.0f, 24.0f};
    const NameComponent* name = reg.try_get<NameComponent>(selected);
    std::string headTitle = name ? name->name : std::string("(unnamed)");
    if (!multiTargets.empty())
        headTitle += "   (+" + std::to_string(multiTargets.size()) + " more)";
    ui.Heading({x, y, addBtn.x - x - 8.0f, 24}, headTitle, t.text);
    if (ui.IconTextButton(addId, addBtn, Slate::Icon::Plus, "Add", t.success,
                          ui.IsMenuOpen(addId), 19.0f)) {
        Slate::MenuOptions opts;
        opts.searchable = true;
        opts.searchHint = "Search components";
        opts.minWidth = 240.0f;
        opts.maxHeight = 460.0f;  // keep the picker compact; longer lists scroll
        // High-contrast dark-black picker (Unreal's "Add Component" look).
        // Full-colour pack icons keep their colours; labels/headings are near-white.
        using Slate::Color;
        opts.palette.background = Color::RGB(8, 8, 9);
        opts.palette.outline = Color::RGB(70, 70, 74);
        opts.palette.separator = Color::RGBA(255, 255, 255, 30);
        opts.palette.headingText = Color::RGBA(255, 255, 255, 160);
        opts.palette.text = Color::RGB(244, 244, 246);
        opts.palette.textDisabled = Color::RGBA(255, 255, 255, 85);
        opts.palette.iconTint = Color::RGB(232, 232, 236);
        opts.palette.hoverFill = Color::RGB(34, 34, 38);
        ui.OpenMenuBelow(addId, addBtn,
                         BuildAddComponentMenu(ctx.scene, selected, ctx.onAddComponent), opts);
    }
    ui.Tooltip(addId ^ 0x71Full, addBtn,
               "Add Component\nAttach a new component to the selected actor. "
               "Right-click a component header to reset or remove it.");
    // Prefab instance bar: which prefab, modified state, Select / Apply /
    // Revert / Unpack.
    f32 headerH = 46.0f;
    std::vector<std::string> overriddenComponents;
    if (const auto* link = reg.try_get<PrefabLinkComponent>(selected)) {
        const Entity root = PrefabInstanceRoot(scene, selected);
        const std::string prefabName = link->prefabPath.substr(link->prefabPath.find_last_of('/') + 1);
        const bool missing = ctx.prefabExists && !ctx.prefabExists(link->prefabPath);
        const bool modified = root != kNullEntity && PrefabInstanceModified(scene, root);
        for (const PrefabOverride& o : PrefabOverrides(scene, selected)) {
            if (std::find(overriddenComponents.begin(), overriddenComponents.end(), o.component) ==
                overriddenComponents.end()) {
                overriddenComponents.push_back(o.component);
            }
        }
        const Rect bar{body.x, body.y + 40.0f, body.w, 30.0f};
        ui.Panel(bar, t.surface2);
        ui.Panel({bar.x, bar.y, 2.0f, bar.h}, missing ? t.warning : Slate::Color::RGB(98, 168, 255));
        const std::string label = missing   ? "Prefab: " + prefabName + " (missing)"
                                  : modified ? "Prefab: " + prefabName + "  - modified"
                                             : "Prefab: " + prefabName;
        ui.LabelIn({x, bar.y, w * 0.45f, bar.h}, label,
                   missing ? t.warning : Slate::Color::RGB(98, 168, 255));
        f32 bx = body.Right() - 12.0f;
        auto action = [&](const char* text, const char* tip, f32 bw, bool enabled) {
            bx -= bw;
            const Rect r{bx, bar.y + 4.0f, bw, 22.0f};
            bx -= 4.0f;
            const bool clicked = ui.Button(RowId(std::string("insp.prefab.") + text, selected), r, text);
            ui.Tooltip(RowId(std::string("insp.prefab.tip.") + text, selected), r, tip);
            return clicked && enabled;
        };
        if (action("Unpack", "Unpack\nBreak the link: this instance becomes regular objects with its current values.",
                   62.0f, true) &&
            ctx.onPrefabAction) {
            ctx.onPrefabAction(selected, PanelContext::PrefabAction::Unpack);
        }
        if (action("Revert", "Revert\nDiscard this instance's changes: it matches the prefab again.", 58.0f,
                   !missing && modified) &&
            ctx.onPrefabAction) {
            ctx.onPrefabAction(selected, PanelContext::PrefabAction::Revert);
        }
        if (action("Apply", "Apply\nWrite this instance's changes into the prefab: every instance updates.", 54.0f,
                   !missing && modified) &&
            ctx.onPrefabAction) {
            ctx.onPrefabAction(selected, PanelContext::PrefabAction::Apply);
        }
        if (action("Select", "Select Asset\nShow the prefab in the Content Browser.", 54.0f, !missing) &&
            ctx.onBrowseToAsset) {
            ctx.onBrowseToAsset(link->prefabPath);
        }
        headerH += 34.0f;
    }
    // The header row stays pinned; the component content below it scrolls.
    // The content region is clipped so scrolled rows can't overlap the pinned
    // header, and the scrollbar is added once the content height is known.
    const f32 contentTop = body.y + headerH;
    Rect contentRegion{body.x, contentTop, body.w, body.h - headerH};
    ui.PushClip(contentRegion);
    y = contentTop - m_scroll;

    for (const ComponentDesc* desc : Components().All()) {
        if (!desc->has(scene, selected)) continue;
        const InspectorDrawer* drawer = InspectorDrawers().Find(desc->id);
        if (drawer && drawer->hidden) continue;
        m_drawnSections.push_back(desc->id);
        // A component that differs from the prefab: marked like Unity's bold rows.
        const bool overridden = std::find(overriddenComponents.begin(), overriddenComponents.end(), desc->id) !=
                                overriddenComponents.end();
        DrawSectionHeader(ui, ctx, body, y, x, w,
                          overridden ? desc->displayName + "   (overrides prefab)" : desc->displayName,
                          Slate::Context::ID("insp.section." + desc->id) ^ 0x5EC7ull,
                          BuildComponentMenu(ctx.scene, selected, *desc, ctx.onRemoveComponent,
                                             ctx.onResetComponent),
                          overridden ? Slate::Color::RGB(98, 168, 255) : t.accent);
        InspectorRows rows(ui, ctx, scene, selected, x, y, w, m_pickers);
        rows.panelLeft = body.x;
        rows.panelRight = body.Right();
        rows.materialSlotRects = &m_slotRects;
        rows.staticMeshRowRect = &m_meshRowRect;
        // Multi-select: flag components whose values differ across the selection.
        if (!multiTargets.empty() && m_mixedSections.count(desc->id))
            rows.Note("Multiple values — editing updates all selected", t.textDim);
        if (drawer) {
            drawer->draw(rows);
        } else {
            DrawReflectedComponent(rows, *desc);
        }
        y = rows.y + 8.0f;
        // A drawer may have removed the component or the entity; stop drawing
        // this entity if it is gone.
        if (!scene.IsValid(selected)) break;
    }

    // Components kept for plugins that are not loaded: read-only, removable
    // only after a confirmation.
    if (scene.IsValid(selected)) {
        if (const auto* kept = reg.try_get<UnresolvedComponents>(selected)) {
            for (const UnresolvedComponent& c : kept->payloads) {
                m_drawnSections.push_back(c.id);
                const std::string id = c.id;
                Slate::MenuBuilder b;
                b.BeginSection("Missing Plugin");
                Slate::MenuEntryOptions o;
                o.tooltip = "Delete the kept data of this component (asks for confirmation).";
                b.AddEntry("Remove Component...", Slate::Icon::Trash,
                           [this, selected, id] { RequestRemoveUnresolved(selected, id); }, o);
                DrawSectionHeader(ui, ctx, body, y, x, w, c.id + " (missing plugin)",
                                  Slate::Context::ID("insp.missing." + c.id) ^ 0x5EC7ull,
                                  b.Build(), t.warning);
                InspectorRows rows(ui, ctx, scene, selected, x, y, w, m_pickers);
                rows.Note(MissingComponentLabel(c), t.warning);
                if (c.payload.IsObject()) {
                    for (const auto& [field, value] : c.payload.Members()) {
                        rows.ReadOnly(PrettyPropertyName(field),
                                      value.IsString() ? value.AsString() : WriteJson(value, false));
                    }
                } else {
                    rows.ReadOnly("Value", WriteJson(c.payload, false));
                }
                y = rows.y + 8.0f;
            }
        }
    }

    ui.PopClip();
    // Scroll region spans the content area below the pinned header; the bar
    // starts right under it and the range matches the visible region (so the
    // thumb reaches the end exactly when the last row is visible).
    const f32 contentH = (y - contentTop) + m_scroll;
    m_scroll = ui.VerticalScroll(RowId("insp.scroll", selected), contentRegion, contentH, m_scroll);
}

void InspectorPanel::ClosePopups() { m_pickers.CloseAll(); }

void InspectorPanel::DrawFloatingPickers(Slate::Context& ui, PanelContext& ctx) {
    // Called after the dock (clip stack unwound) so the floating picker panels
    // can overflow this column. Only pickers whose rows were drawn by the last
    // Draw are shown.
    m_pickers.DrawPanels(ui);

    const u64 id = Slate::Context::ID("insp.removemissing");
    const UnresolvedComponents* kept =
        (!m_pendingRemoveId.empty() && ctx.scene && ctx.scene->IsValid(m_pendingRemoveEntity))
            ? ctx.scene->Registry().try_get<UnresolvedComponents>(m_pendingRemoveEntity)
            : nullptr;
    const UnresolvedComponent* c = kept ? kept->Find(m_pendingRemoveId) : nullptr;
    if (!c) {
        // Nothing (left) to confirm: drop the request and a dialog still open
        // from an earlier frame (the entity or its data went away).
        if (!m_pendingRemoveId.empty()) CancelRemoveUnresolved();
        if (m_removeDialogOpen) {
            ui.CloseModal();
            m_removeDialogOpen = false;
        }
        return;
    }
    Slate::Theme& t = ui.theme();
    const Rect content = ui.BeginModal(id, "Remove Kept Component Data?", {520.0f, 170.0f});
    m_removeDialogOpen = true;
    const std::string owner = c->owner.empty() ? std::string("an unknown plugin") : c->owner;
    ui.LabelIn({content.x, content.y, content.w, 22.0f},
               "'" + c->id + "' comes from " + owner + ", which is not loaded.", t.text);
    ui.LabelIn({content.x, content.y + 24.0f, content.w, 22.0f},
               "Its data is kept in the scene. Removing it deletes that data", t.textDim);
    ui.LabelIn({content.x, content.y + 46.0f, content.w, 22.0f},
               "the next time the scene is saved.", t.textDim);
    // The button row closes the modal itself when either button is pressed.
    const Slate::Context::ModalResult r = ui.ModalButtonRow(id, content, "Remove", "Cancel");
    if (r.ok) {
        m_removeDialogOpen = false;
        ConfirmRemoveUnresolved(*ctx.scene);
    } else if (r.cancel || !r.open) {
        m_removeDialogOpen = false;
        CancelRemoveUnresolved();
    }
    ui.EndModal();
}

}  // namespace Luma::Editor::Panels
