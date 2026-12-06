#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "Luma/Core/Types.h"

// Process utilities used to connect the project browser to the editor: the
// browser relaunches this same executable in editor mode (Godot's model) and
// then exits.

namespace Luma {

// Absolute path to the currently running executable.
std::filesystem::path ExecutablePath();

// Launches `exe` with `args` as a detached process (does not wait). Arguments
// are quoted; UTF-8 is converted to the platform's wide encoding. Returns true
// if the process was started.
bool LaunchDetached(const std::filesystem::path& exe,
                    const std::vector<std::string>& args);

// Starts a process and captures its stdout/stderr into files while returning
// a process identifier for cooperative stop operations.
bool LaunchCaptured(const std::filesystem::path& exe,
                    const std::vector<std::string>& args,
                    const std::filesystem::path& workingDirectory,
                    u64& outProcessId,
                    const std::filesystem::path& stdoutFile,
                    const std::filesystem::path& stderrFile);

// Requests termination of a process started by LaunchCaptured.
bool TerminateCaptured(u64 processId);
bool ProcessCapturedRunning(u64 processId);
int WaitForCaptured(u64 processId, i32 timeoutMilliseconds);

// Opens a file, folder, or URL with the OS shell (https://..., a path, ...).
bool OpenExternal(const std::string& target);

}  // namespace Luma
