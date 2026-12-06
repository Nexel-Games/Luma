// Copyright (c) 2026 Brickstar Games. All rights reserved.

#include "LumaRig/Core/AppConfig.hpp"

#include <charconv>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>

namespace lrb::core
{
namespace
{

std::string_view Trim(std::string_view sv) noexcept
{
    while (!sv.empty() && (sv.front() == ' ' || sv.front() == '\t' || sv.front() == '\r' || sv.front() == '\n'))
    {
        sv.remove_prefix(1);
    }
    while (!sv.empty() && (sv.back() == ' ' || sv.back() == '\t' || sv.back() == '\r' || sv.back() == '\n'))
    {
        sv.remove_suffix(1);
    }
    return sv;
}

bool ParseBool(std::string_view value, bool fallback) noexcept
{
    if (value == "true" || value == "1") return true;
    if (value == "false" || value == "0") return false;
    return fallback;
}

std::uint32_t ParseUInt(std::string_view value, std::uint32_t fallback) noexcept
{
    std::uint32_t out = fallback;
    const auto [ptr, ec] = std::from_chars(value.data(), value.data() + value.size(), out);
    if (ec == std::errc{} && ptr == value.data() + value.size())
    {
        return out;
    }
    return fallback;
}

float ParseFloat(std::string_view value, float fallback) noexcept
{
    std::string temp(value);
    char* end = nullptr;
    const float out = std::strtof(temp.c_str(), &end);
    if (end != temp.c_str() && *end == '\0')
    {
        return out;
    }
    return fallback;
}

} // namespace

bool AppConfig::LoadFromFile(const IFileSystemHost& fs, const std::filesystem::path& path)
{
    const auto content = fs.ReadTextFile(path);
    if (!content.has_value())
    {
        return false;
    }

    std::unordered_map<std::string, std::string> kv;
    std::istringstream stream(*content);
    std::string line;
    while (std::getline(stream, line))
    {
        const std::string_view trimmed = Trim(line);
        if (trimmed.empty() || trimmed.front() == '#' || trimmed.front() == ';')
        {
            continue;
        }
        const std::size_t eq = trimmed.find('=');
        if (eq == std::string_view::npos)
        {
            continue;
        }
        const std::string_view key = Trim(trimmed.substr(0, eq));
        const std::string_view val = Trim(trimmed.substr(eq + 1));
        if (!key.empty())
        {
            kv[std::string(key)] = std::string(val);
        }
    }

    auto get = [&kv](const char* k) -> std::string_view {
        auto it = kv.find(k);
        return it != kv.end() ? std::string_view(it->second) : std::string_view{};
    };

    if (auto v = get("window.width"); !v.empty()) windowWidth = math::Clamp(ParseUInt(v, windowWidth), 640u, 7680u);
    if (auto v = get("window.height"); !v.empty()) windowHeight = math::Clamp(ParseUInt(v, windowHeight), 480u, 4320u);
    if (auto v = get("window.maximized"); !v.empty()) windowMaximized = ParseBool(v, windowMaximized);

    if (auto v = get("panel.viewport"); !v.empty()) panels.characterViewport = ParseBool(v, panels.characterViewport);
    if (auto v = get("panel.hierarchy"); !v.empty()) panels.skeletonHierarchy = ParseBool(v, panels.skeletonHierarchy);
    if (auto v = get("panel.inspector"); !v.empty()) panels.rigInspector = ParseBool(v, panels.rigInspector);
    if (auto v = get("panel.bone_mapping"); !v.empty()) panels.boneMapping = ParseBool(v, panels.boneMapping);
    if (auto v = get("panel.skin_weight_editor"); !v.empty()) panels.skinWeightEditor = ParseBool(v, panels.skinWeightEditor);
    if (auto v = get("panel.asset_browser"); !v.empty()) panels.rigAssetBrowser = ParseBool(v, panels.rigAssetBrowser);
    if (auto v = get("panel.console"); !v.empty()) panels.console = ParseBool(v, panels.console);
    if (auto v = get("panel.animation_preview"); !v.empty()) panels.animationPreview = ParseBool(v, panels.animationPreview);

    if (auto v = get("viewport.grid"); !v.empty()) viewportOptions.showGrid = ParseBool(v, viewportOptions.showGrid);
    if (auto v = get("viewport.axes"); !v.empty()) viewportOptions.showAxes = ParseBool(v, viewportOptions.showAxes);
    if (auto v = get("viewport.wireframe"); !v.empty()) viewportOptions.wireframe = ParseBool(v, viewportOptions.wireframe);
    if (auto v = get("viewport.test_geometry"); !v.empty()) viewportOptions.showTestGeometry = ParseBool(v, viewportOptions.showTestGeometry);
    if (auto v = get("viewport.rig_controls"); !v.empty()) viewportOptions.showRigControls = ParseBool(v, viewportOptions.showRigControls);

    if (auto v = get("camera.distance"); !v.empty()) defaultCamera.distance = math::Clamp(ParseFloat(v, defaultCamera.distance), 0.2f, 100.0f);
    if (auto v = get("camera.yaw"); !v.empty()) defaultCamera.yawDegrees = ParseFloat(v, defaultCamera.yawDegrees);
    if (auto v = get("camera.pitch"); !v.empty()) defaultCamera.pitchDegrees = math::Clamp(ParseFloat(v, defaultCamera.pitchDegrees), -89.0f, 89.0f);

    return true;
}

bool AppConfig::SaveToFile(IFileSystemHost& fs, const std::filesystem::path& path) const
{
    std::ostringstream out;
    out << "# Luma Rig Builder Configuration (LRB-001)\n";
    out << "window.width=" << windowWidth << "\n";
    out << "window.height=" << windowHeight << "\n";
    out << "window.maximized=" << (windowMaximized ? "true" : "false") << "\n";
    out << "panel.viewport=" << (panels.characterViewport ? "true" : "false") << "\n";
    out << "panel.hierarchy=" << (panels.skeletonHierarchy ? "true" : "false") << "\n";
    out << "panel.inspector=" << (panels.rigInspector ? "true" : "false") << "\n";
    out << "panel.bone_mapping=" << (panels.boneMapping ? "true" : "false") << "\n";
    out << "panel.skin_weight_editor=" << (panels.skinWeightEditor ? "true" : "false") << "\n";
    out << "panel.asset_browser=" << (panels.rigAssetBrowser ? "true" : "false") << "\n";
    out << "panel.console=" << (panels.console ? "true" : "false") << "\n";
    out << "panel.animation_preview=" << (panels.animationPreview ? "true" : "false") << "\n";
    out << "viewport.grid=" << (viewportOptions.showGrid ? "true" : "false") << "\n";
    out << "viewport.axes=" << (viewportOptions.showAxes ? "true" : "false") << "\n";
    out << "viewport.wireframe=" << (viewportOptions.wireframe ? "true" : "false") << "\n";
    out << "viewport.test_geometry=" << (viewportOptions.showTestGeometry ? "true" : "false") << "\n";
    out << "viewport.rig_controls=" << (viewportOptions.showRigControls ? "true" : "false") << "\n";
    out << "camera.distance=" << defaultCamera.distance << "\n";
    out << "camera.yaw=" << defaultCamera.yawDegrees << "\n";
    out << "camera.pitch=" << defaultCamera.pitchDegrees << "\n";

    return fs.WriteTextFile(path, out.str());
}

} // namespace lrb::core
