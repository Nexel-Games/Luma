#include "Luma/API/Logging.h"

#include <string>

#include "Luma/Core/Log.h"

namespace Luma::API::LogApi {
namespace {

LogLevel ToEngineLevel(Level level) {
    switch (level) {
        case Level::Trace: return LogLevel::Trace;
        case Level::Debug: return LogLevel::Debug;
        case Level::Info: return LogLevel::Info;
        case Level::Warning: return LogLevel::Warning;
        case Level::Error: return LogLevel::Error;
        case Level::Critical: return LogLevel::Fatal;
    }
    return LogLevel::Info;
}

}  // namespace

VoidResult Log(const ApiContext& ctx, Level level, const std::string& message) {
    if (VoidResult p = ctx.RequirePermission(Permission::Logging); !p) return p;
    // Prefix with execution context so gameplay log lines are traceable.
    std::string line;
    line.reserve(message.size() + 32);
    line += "[";
    line += ToString(ctx.GetEnvironment());
    if (!ctx.EntityContext().IsNull()) {
        line += " entity#";
        line += std::to_string(ctx.EntityContext().entity);
    }
    line += "] ";
    line += message;
    // Gameplay logs are user-facing (shown in the editor Output Log).
    Luma::Log::Detail::Dispatch(ToEngineLevel(level), "Gameplay", line, true);
    return {};
}

VoidResult Trace(const ApiContext& ctx, const std::string& message) { return Log(ctx, Level::Trace, message); }
VoidResult Debug(const ApiContext& ctx, const std::string& message) { return Log(ctx, Level::Debug, message); }
VoidResult Info(const ApiContext& ctx, const std::string& message) { return Log(ctx, Level::Info, message); }
VoidResult Warning(const ApiContext& ctx, const std::string& message) { return Log(ctx, Level::Warning, message); }
VoidResult Error(const ApiContext& ctx, const std::string& message) { return Log(ctx, Level::Error, message); }

}  // namespace Luma::API::LogApi
