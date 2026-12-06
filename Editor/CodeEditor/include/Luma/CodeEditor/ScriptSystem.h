#pragma once

#include <atomic>
#include <filesystem>
#include <functional>
#include <future>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "Luma/CodeEditor/CodeLanguage.h"
#include "Luma/Core/Types.h"

namespace Luma::CodeEditor {

enum class ScriptCapability : u8 {
    Build,
    Run,
    Debug,
    Stop,
    Format,
};

struct ScriptDiagnostic {
    enum class Severity : u8 { Info, Warning, Error };
    Severity severity = Severity::Error;
    std::string message;
    std::string source;
    usize line = 0;
    usize column = 0;
};

struct ScriptExecutionContext {
    std::filesystem::path script;
    std::filesystem::path workingDirectory;
    std::filesystem::path commandFile;
    std::vector<std::filesystem::path> moduleSearchPaths;
    i32 timeoutMilliseconds = 0;
};

struct ScriptExecutionResult {
    bool succeeded = false;
    bool cancelled = false;
    int exitCode = 0;
    std::string stdoutText;
    std::string stderrText;
    std::string runtimeVersion;
    std::vector<ScriptDiagnostic> diagnostics;
};

class IScriptExecutionBackend {
public:
    virtual ~IScriptExecutionBackend() = default;
    virtual CodeLanguage Language() const = 0;
    virtual bool Supports(ScriptCapability capability) const = 0;
    virtual ScriptExecutionResult Build(const ScriptExecutionContext& context) = 0;
    virtual ScriptExecutionResult Execute(const ScriptExecutionContext& context) = 0;
    virtual ScriptExecutionResult Format(const ScriptExecutionContext& context) = 0;
    virtual void Cancel() = 0;
};

class ScriptLanguageRegistry {
public:
    void Register(CodeLanguage language, IScriptExecutionBackend* backend);
    void Unregister(CodeLanguage language);
    IScriptExecutionBackend* Find(CodeLanguage language) const;
    bool Supports(CodeLanguage language, ScriptCapability capability) const;

private:
    std::unordered_map<int, IScriptExecutionBackend*> m_backends;
};

class PythonExecutionBackend final : public IScriptExecutionBackend {
public:
    PythonExecutionBackend();
    ~PythonExecutionBackend() override;

    CodeLanguage Language() const override { return CodeLanguage::Python; }
    bool Supports(ScriptCapability capability) const override;
    ScriptExecutionResult Build(const ScriptExecutionContext& context) override;
    ScriptExecutionResult Execute(const ScriptExecutionContext& context) override;
    ScriptExecutionResult Format(const ScriptExecutionContext& context) override;
    void Cancel() override;

    std::string RuntimeVersion() const;
    bool RuntimeAvailable() const;
    const std::filesystem::path& RuntimePath() const { return m_runtime; }

private:
    ScriptExecutionResult Run(const ScriptExecutionContext& context, const std::vector<std::string>& arguments);
    std::filesystem::path m_runtime;
    mutable std::mutex m_cancelMutex;
    std::atomic_bool m_cancelled{false};
    u64 m_processId = 0;
};

class ScriptExecutionManager {
public:
    ScriptExecutionManager();

    void RegisterDefaults();
    ScriptLanguageRegistry& Registry() { return m_registry; }
    const ScriptLanguageRegistry& Registry() const { return m_registry; }

    bool Start(const ScriptExecutionContext& context, CodeLanguage language, ScriptCapability capability);
    bool Cancel();
    bool Poll(ScriptExecutionResult* result);
    bool Running() const { return m_running.load(); }

private:
    ScriptLanguageRegistry m_registry;
    PythonExecutionBackend m_python;
    std::future<ScriptExecutionResult> m_future;
    mutable std::mutex m_futureMutex;
    std::atomic_bool m_running{false};
    IScriptExecutionBackend* m_active = nullptr;
};

}  // namespace Luma::CodeEditor
