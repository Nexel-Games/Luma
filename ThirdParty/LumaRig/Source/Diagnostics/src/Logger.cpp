// Copyright (c) 2026 Brickstar Games. All rights reserved.

#include "LumaRig/Diagnostics/Logger.hpp"

#include <algorithm>
#include <utility>

namespace lrb::diagnostics
{

Logger::Logger(std::size_t maxRetainedMessages)
    : m_maxRetainedMessages(maxRetainedMessages > 0 ? maxRetainedMessages : 1)
{
}

void Logger::AddSink(std::shared_ptr<ILogSink> sink)
{
    if (!sink)
    {
        return;
    }
    std::lock_guard lock(m_mutex);
    m_sinks.push_back(std::move(sink));
}

void Logger::RemoveSink(const ILogSink* sink)
{
    if (!sink)
    {
        return;
    }
    std::lock_guard lock(m_mutex);
    std::erase_if(m_sinks, [sink](const std::shared_ptr<ILogSink>& entry) {
        return entry.get() == sink;
    });
}

void Logger::Log(DiagnosticMessage message)
{
    std::vector<std::shared_ptr<ILogSink>> sinksCopy;
    {
        std::lock_guard lock(m_mutex);
        if (m_messages.size() >= m_maxRetainedMessages)
        {
            m_messages.erase(m_messages.begin());
        }
        m_messages.push_back(message);
        sinksCopy = m_sinks;
    }

    for (const auto& sink : sinksCopy)
    {
        if (sink)
        {
            sink->OnMessage(message);
        }
    }
}

void Logger::Log(
    Severity severity,
    std::string_view subsystem,
    std::string_view description,
    std::string_view errorId,
    std::string_view assetOrBoneId,
    std::string_view suggestedResolution)
{
    DiagnosticMessage msg;
    msg.severity = severity;
    msg.subsystem = std::string(subsystem);
    msg.errorId = std::string(errorId);
    msg.description = std::string(description);
    msg.assetOrBoneId = std::string(assetOrBoneId);
    msg.suggestedResolution = std::string(suggestedResolution);
    msg.timestamp = std::chrono::system_clock::now();
    Log(std::move(msg));
}

void Logger::Trace(std::string_view subsystem, std::string_view description)
{
    Log(Severity::Trace, subsystem, description);
}

void Logger::Info(std::string_view subsystem, std::string_view description)
{
    Log(Severity::Info, subsystem, description);
}

void Logger::Warning(std::string_view subsystem, std::string_view description, std::string_view errorId)
{
    Log(Severity::Warning, subsystem, description, errorId);
}

void Logger::Error(
    std::string_view subsystem,
    std::string_view description,
    std::string_view errorId,
    std::string_view suggestedResolution)
{
    Log(Severity::Error, subsystem, description, errorId, {}, suggestedResolution);
}

std::vector<DiagnosticMessage> Logger::GetMessages() const
{
    std::lock_guard lock(m_mutex);
    return m_messages;
}

std::size_t Logger::GetMessageCount() const
{
    std::lock_guard lock(m_mutex);
    return m_messages.size();
}

std::size_t Logger::CountBySeverity(Severity severity) const
{
    std::lock_guard lock(m_mutex);
    return static_cast<std::size_t>(std::count_if(
        m_messages.begin(),
        m_messages.end(),
        [severity](const DiagnosticMessage& msg) { return msg.severity == severity; }));
}

void Logger::Clear()
{
    std::lock_guard lock(m_mutex);
    m_messages.clear();
}

} // namespace lrb::diagnostics
