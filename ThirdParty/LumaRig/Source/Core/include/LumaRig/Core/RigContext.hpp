// Copyright (c) 2026 Brickstar Games. All rights reserved.
#pragma once

#include "LumaRig/Core/AppConfig.hpp"
#include "LumaRig/Core/HostInterfaces.hpp"
#include "LumaRig/Diagnostics/Logger.hpp"

#include <filesystem>
#include <memory>

namespace lrb::core
{

/// Root non-global context for Luma Rig Core.
/// Owns diagnostics, configuration, and host service references with explicit lifetime.
class RigContext
{
public:
    explicit RigContext(std::shared_ptr<IFileSystemHost> fileSystem = nullptr);
    ~RigContext();

    RigContext(const RigContext&) = delete;
    RigContext& operator=(const RigContext&) = delete;

    bool Initialize(const std::filesystem::path& configPath = "lrb_config.cfg");
    void Shutdown();

    [[nodiscard]] bool IsInitialized() const noexcept { return m_initialized; }

    [[nodiscard]] diagnostics::Logger& GetLogger() noexcept { return m_logger; }
    [[nodiscard]] const diagnostics::Logger& GetLogger() const noexcept { return m_logger; }

    [[nodiscard]] AppConfig& GetConfig() noexcept { return m_config; }
    [[nodiscard]] const AppConfig& GetConfig() const noexcept { return m_config; }

    [[nodiscard]] IFileSystemHost& GetFileSystem() noexcept { return *m_fileSystem; }
    [[nodiscard]] const IFileSystemHost& GetFileSystem() const noexcept { return *m_fileSystem; }

    bool SaveConfig();

private:
    bool m_initialized = false;
    std::filesystem::path m_configPath{"lrb_config.cfg"};
    std::shared_ptr<IFileSystemHost> m_fileSystem;
    diagnostics::Logger m_logger;
    AppConfig m_config;
};

} // namespace lrb::core
