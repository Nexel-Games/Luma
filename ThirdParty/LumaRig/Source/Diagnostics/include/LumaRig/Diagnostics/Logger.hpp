// Copyright (c) 2026 Brickstar Games. All rights reserved.
#pragma once

#include "LumaRig/Diagnostics/DiagnosticMessage.hpp"

#include <cstddef>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

namespace lrb::diagnostics
{

/// Host-agnostic log sink interface.
class ILogSink
{
public:
    virtual ~ILogSink() = default;
    virtual void OnMessage(const DiagnosticMessage& message) = 0;
};

/// Thread-safe, non-global diagnostic logger owned by RigContext (or standalone).
class Logger
{
public:
    explicit Logger(std::size_t maxRetainedMessages = 2000);
    ~Logger() = default;

    Logger(const Logger&) = delete;
    Logger& operator=(const Logger&) = delete;

    void AddSink(std::shared_ptr<ILogSink> sink);
    void RemoveSink(const ILogSink* sink);

    void Log(DiagnosticMessage message);

    void Log(
        Severity severity,
        std::string_view subsystem,
        std::string_view description,
        std::string_view errorId = {},
        std::string_view assetOrBoneId = {},
        std::string_view suggestedResolution = {});

    void Trace(std::string_view subsystem, std::string_view description);
    void Info(std::string_view subsystem, std::string_view description);
    void Warning(std::string_view subsystem, std::string_view description, std::string_view errorId = {});
    void Error(
        std::string_view subsystem,
        std::string_view description,
        std::string_view errorId = {},
        std::string_view suggestedResolution = {});

    [[nodiscard]] std::vector<DiagnosticMessage> GetMessages() const;
    [[nodiscard]] std::size_t GetMessageCount() const;
    [[nodiscard]] std::size_t CountBySeverity(Severity severity) const;
    void Clear();

private:
    mutable std::mutex m_mutex;
    std::size_t m_maxRetainedMessages;
    std::vector<DiagnosticMessage> m_messages;
    std::vector<std::shared_ptr<ILogSink>> m_sinks;
};

} // namespace lrb::diagnostics
