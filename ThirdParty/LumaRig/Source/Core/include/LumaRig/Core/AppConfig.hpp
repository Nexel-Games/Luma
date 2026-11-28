// Copyright (c) 2026 Brickstar Games. All rights reserved.
#pragma once

#include "LumaRig/Core/HostInterfaces.hpp"

#include <cstdint>
#include <filesystem>

namespace lrb::core
{

struct PanelVisibility
{
    bool characterViewport = true;
    bool skeletonHierarchy = true;
    bool rigInspector = true;
    bool boneMapping = true;
    bool skinWeightEditor = true;
    bool rigAssetBrowser = true;
    bool console = true;
    bool animationPreview = true;
};

/// Persistent standalone application configuration.
struct AppConfig
{
    std::uint32_t windowWidth = 1600;
    std::uint32_t windowHeight = 960;
    bool windowMaximized = false;

    PanelVisibility panels;
    ViewportRenderOptions viewportOptions;
    CameraState defaultCamera;

    [[nodiscard]] static AppConfig CreateDefault() noexcept
    {
        return AppConfig{};
    }

    bool LoadFromFile(const IFileSystemHost& fs, const std::filesystem::path& path);
    bool SaveToFile(IFileSystemHost& fs, const std::filesystem::path& path) const;
};

} // namespace lrb::core
