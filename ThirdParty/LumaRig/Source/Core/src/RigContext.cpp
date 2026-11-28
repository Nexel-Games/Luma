// Copyright (c) 2026 Brickstar Games. All rights reserved.

#include "LumaRig/Core/RigContext.hpp"
#include "LumaRig/Core/Version.hpp"

#include <fstream>
#include <sstream>
#include <utility>

namespace lrb::core
{

bool StdFileSystemHost::Exists(const std::filesystem::path& path) const
{
    std::error_code ec;
    return std::filesystem::exists(path, ec);
}

std::optional<std::string> StdFileSystemHost::ReadTextFile(const std::filesystem::path& path) const
{
    std::ifstream file(path, std::ios::in);
    if (!file.is_open())
    {
        return std::nullopt;
    }
    std::ostringstream ss;
    ss << file.rdbuf();
    return ss.str();
}

bool StdFileSystemHost::WriteTextFile(const std::filesystem::path& path, std::string_view content)
{
    if (path.has_parent_path())
    {
        std::error_code ec;
        std::filesystem::create_directories(path.parent_path(), ec);
    }
    std::ofstream file(path, std::ios::out | std::ios::trunc);
    if (!file.is_open())
    {
        return false;
    }
    file.write(content.data(), static_cast<std::streamsize>(content.size()));
    return file.good();
}

RigContext::RigContext(std::shared_ptr<IFileSystemHost> fileSystem)
    : m_fileSystem(fileSystem ? std::move(fileSystem) : std::make_shared<StdFileSystemHost>())
{
}

RigContext::~RigContext()
{
    if (m_initialized)
    {
        Shutdown();
    }
}

bool RigContext::Initialize(const std::filesystem::path& configPath)
{
    if (m_initialized)
    {
        m_logger.Warning("Core", "RigContext::Initialize called when already initialized.", "LRB_CORE_ALREADY_INIT");
        return true;
    }

    m_configPath = configPath;
    m_logger.Info("Core", std::string(VersionInfo::kProductName) + " — " + VersionInfo::kPhase);

    if (m_fileSystem->Exists(m_configPath))
    {
        if (m_config.LoadFromFile(*m_fileSystem, m_configPath))
        {
            m_logger.Info("Core", "Loaded configuration from '" + m_configPath.string() + "'.");
        }
        else
        {
            m_logger.Warning(
                "Core",
                "Failed to parse configuration file '" + m_configPath.string() + "'; using defaults.",
                "LRB_CONFIG_LOAD_WARN");
        }
    }
    else
    {
        m_logger.Info("Core", "No existing configuration found; using Phase 1 defaults.");
    }

    m_initialized = true;
    return true;
}

void RigContext::Shutdown()
{
    if (!m_initialized)
    {
        return;
    }

    if (!SaveConfig())
    {
        m_logger.Warning(
            "Core",
            "Could not save configuration to '" + m_configPath.string() + "' during shutdown.",
            "LRB_CONFIG_SAVE_WARN");
    }

    m_logger.Info("Core", "RigContext shut down cleanly.");
    m_initialized = false;
}

bool RigContext::SaveConfig()
{
    return m_config.SaveToFile(*m_fileSystem, m_configPath);
}

} // namespace lrb::core
