#include "Luma/Platform/Process.h"

#include "Luma/Core/Log.h"

#if defined(_WIN32)
#include <windows.h>
#include <shellapi.h>
#endif

namespace Luma {

#if defined(_WIN32)

namespace {

std::wstring Widen(const std::string& utf8) {
    if (utf8.empty()) return {};
    int len = MultiByteToWideChar(CP_UTF8, 0, utf8.data(),
                                  static_cast<int>(utf8.size()), nullptr, 0);
    std::wstring wide(static_cast<usize>(len), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(),
                        static_cast<int>(utf8.size()), wide.data(), len);
    return wide;
}

}  // namespace

std::filesystem::path ExecutablePath() {
    wchar_t buffer[MAX_PATH];
    DWORD length = GetModuleFileNameW(nullptr, buffer, MAX_PATH);
    if (length == 0) return {};
    return std::filesystem::path(std::wstring(buffer, length));
}

bool LaunchDetached(const std::filesystem::path& exe,
                    const std::vector<std::string>& args) {
    std::wstring commandLine = L"\"" + exe.wstring() + L"\"";
    for (const std::string& arg : args) {
        commandLine += L" \"" + Widen(arg) + L"\"";
    }

    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};

    std::vector<wchar_t> mutableCmd(commandLine.begin(), commandLine.end());
    mutableCmd.push_back(L'\0');

    BOOL ok = CreateProcessW(nullptr, mutableCmd.data(), nullptr, nullptr, FALSE,
                             DETACHED_PROCESS | CREATE_NEW_PROCESS_GROUP,
                             nullptr, nullptr, &startup, &process);
    if (!ok) {
        LUMA_LOG_ERROR("Process", "CreateProcess failed ({})", GetLastError());
        return false;
    }
    CloseHandle(process.hProcess);
    CloseHandle(process.hThread);
    return true;
}

bool LaunchCaptured(const std::filesystem::path& exe,
                    const std::vector<std::string>& args,
                    const std::filesystem::path& workingDirectory,
                    u64& outProcessId,
                    const std::filesystem::path& stdoutFile,
                    const std::filesystem::path& stderrFile) {
    std::wstring commandLine;
    std::wstring executable = exe.wstring();
    commandLine = L"\"" + exe.wstring() + L"\"";
    for (const std::string& arg : args) {
        commandLine += L" \"" + Widen(arg) + L"\"";
    }

    SECURITY_ATTRIBUTES security{};
    security.nLength = sizeof(security);
    security.bInheritHandle = TRUE;
    HANDLE outHandle = CreateFileW(stdoutFile.c_str(), GENERIC_WRITE, FILE_SHARE_READ,
                                   &security, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    HANDLE errHandle = CreateFileW(stderrFile.c_str(), GENERIC_WRITE, FILE_SHARE_READ,
                                   &security, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (outHandle == INVALID_HANDLE_VALUE || errHandle == INVALID_HANDLE_VALUE) {
        if (outHandle != INVALID_HANDLE_VALUE) CloseHandle(outHandle);
        if (errHandle != INVALID_HANDLE_VALUE) CloseHandle(errHandle);
        return false;
    }

    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    startup.hStdOutput = outHandle;
    startup.hStdError = errHandle;
    PROCESS_INFORMATION process{};
    std::vector<wchar_t> mutableCmd(commandLine.begin(), commandLine.end());
    mutableCmd.push_back(L'\0');
    const BOOL ok = CreateProcessW(executable.empty() ? nullptr : executable.c_str(),
                                   mutableCmd.data(), nullptr, nullptr, TRUE,
                                   CREATE_NEW_PROCESS_GROUP, nullptr,
                                   workingDirectory.empty() ? nullptr : workingDirectory.c_str(),
                                   &startup, &process);
    CloseHandle(outHandle);
    CloseHandle(errHandle);
    if (!ok) return false;
    outProcessId = static_cast<u64>(process.dwProcessId);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return true;
}

bool TerminateCaptured(u64 processId) {
    if (processId == 0) return false;
    HANDLE process = OpenProcess(PROCESS_TERMINATE, FALSE, static_cast<DWORD>(processId));
    if (!process) return false;
    const BOOL ok = TerminateProcess(process, 1);
    CloseHandle(process);
    return ok != FALSE;
}

bool ProcessCapturedRunning(u64 processId) {
    if (processId == 0) return false;
    HANDLE process = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION,
                                FALSE, static_cast<DWORD>(processId));
    if (!process) return false;
    const DWORD state = WaitForSingleObject(process, 0);
    CloseHandle(process);
    return state == WAIT_TIMEOUT;
}

int WaitForCaptured(u64 processId, i32 timeoutMilliseconds) {
    if (processId == 0) return -1;
    HANDLE process = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION,
                                FALSE, static_cast<DWORD>(processId));
    if (!process) return -1;
    const DWORD timeout = timeoutMilliseconds > 0 ? static_cast<DWORD>(timeoutMilliseconds) : INFINITE;
    const DWORD state = WaitForSingleObject(process, timeout);
    if (state != WAIT_OBJECT_0) {
        CloseHandle(process);
        return -1;
    }
    DWORD exitCode = 0;
    GetExitCodeProcess(process, &exitCode);
    CloseHandle(process);
    return static_cast<int>(exitCode);
}

bool OpenExternal(const std::string& target) {
    if (target.empty()) return false;
    HINSTANCE result = ShellExecuteW(nullptr, L"open", Widen(target).c_str(), nullptr, nullptr,
                                     SW_SHOWNORMAL);
    return reinterpret_cast<INT_PTR>(result) > 32;
}

#else  // non-Windows stub (filled in when other platforms are supported)

std::filesystem::path ExecutablePath() { return {}; }
bool LaunchDetached(const std::filesystem::path&,
                    const std::vector<std::string>&) {
    LUMA_LOG_ERROR("Process", "LaunchDetached not implemented on this platform");
    return false;
}

bool OpenExternal(const std::string&) {
    LUMA_LOG_ERROR("Process", "OpenExternal not implemented on this platform");
    return false;
}

bool LaunchCaptured(const std::filesystem::path&,
                    const std::vector<std::string>&,
                    const std::filesystem::path&,
                    u64&,
                    const std::filesystem::path&,
                    const std::filesystem::path&) {
    LUMA_LOG_ERROR("Process", "LaunchCaptured not implemented on this platform");
    return false;
}

bool TerminateCaptured(u64) {
    LUMA_LOG_ERROR("Process", "TerminateCaptured not implemented on this platform");
    return false;
}

bool ProcessCapturedRunning(u64) { return false; }
int WaitForCaptured(u64, i32) { return -1; }

#endif

}  // namespace Luma
