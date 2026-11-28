// Copyright (c) 2026 Brickstar Games. All rights reserved.
#pragma once

#include <chrono>
#include <cstdint>
#include <string>

namespace lrb::diagnostics
{

enum class Severity : std::uint8_t
{
    Trace = 0,
    Info,
    Warning,
    Error,
    Critical
};

[[nodiscard]] inline const char* ToString(Severity severity) noexcept
{
    switch (severity)
    {
    case Severity::Trace:    return "TRACE";
    case Severity::Info:     return "INFO";
    case Severity::Warning:  return "WARN";
    case Severity::Error:    return "ERROR";
    case Severity::Critical: return "CRITICAL";
    }
    return "UNKNOWN";
}

/// Structured diagnostic message as specified in LRB Section 18.
struct DiagnosticMessage
{
    Severity severity = Severity::Info;
    std::string subsystem;
    std::string errorId;
    std::string description;
    std::string assetOrBoneId;
    std::string suggestedResolution;
    std::chrono::system_clock::time_point timestamp = std::chrono::system_clock::now();
};

} // namespace lrb::diagnostics
