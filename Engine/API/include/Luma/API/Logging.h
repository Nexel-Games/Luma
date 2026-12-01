#pragma once

#include <string>

#include "Luma/API/Context.h"
#include "Luma/API/Result.h"

// Logging API — a unified gameplay logging surface over the engine logger. It
// does not create a separate logging system; it routes to Luma::Log with a
// gameplay category and optional execution context (scene / entity / function).

namespace Luma::API::LogApi {

enum class Level : u8 { Trace, Debug, Info, Warning, Error, Critical };

// Logs `message` at `level` under a "Gameplay" category, prefixed with the
// context (environment, entity) when available. Requires the Logging permission.
VoidResult Log(const ApiContext& ctx, Level level, const std::string& message);

VoidResult Trace(const ApiContext& ctx, const std::string& message);
VoidResult Debug(const ApiContext& ctx, const std::string& message);
VoidResult Info(const ApiContext& ctx, const std::string& message);
VoidResult Warning(const ApiContext& ctx, const std::string& message);
VoidResult Error(const ApiContext& ctx, const std::string& message);

}  // namespace Luma::API::LogApi
