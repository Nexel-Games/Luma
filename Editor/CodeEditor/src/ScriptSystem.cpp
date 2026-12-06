#include "Luma/CodeEditor/ScriptSystem.h"

#include <cctype>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <regex>
#include <sstream>

#include "Luma/Core/Log.h"
#include "Luma/Platform/Process.h"
#include "Luma/Serialization/Json.h"

namespace Luma::CodeEditor {

void ScriptLanguageRegistry::Register(CodeLanguage language, IScriptExecutionBackend* backend) {
    m_backends[static_cast<int>(language)] = backend;
}

void ScriptLanguageRegistry::Unregister(CodeLanguage language) {
    m_backends.erase(static_cast<int>(language));
}

IScriptExecutionBackend* ScriptLanguageRegistry::Find(CodeLanguage language) const {
    const auto it = m_backends.find(static_cast<int>(language));
    return it == m_backends.end() ? nullptr : it->second;
}

bool ScriptLanguageRegistry::Supports(CodeLanguage language, ScriptCapability capability) const {
    const IScriptExecutionBackend* backend = Find(language);
    return backend && backend->Supports(capability);
}

namespace {

bool FileExists(const std::filesystem::path& path) {
    std::error_code ec;
    return !path.empty() && std::filesystem::is_regular_file(path, ec);
}

std::string ReadAll(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return {};
    std::ostringstream stream;
    stream << in.rdbuf();
    return stream.str();
}

std::filesystem::path FindExecutable(std::string_view name) {
#if defined(_WIN32)
    const char* path = std::getenv("PATH");
    if (!path) return {};
    std::string drive;
    std::stringstream paths(path);
    while (std::getline(paths, drive, ';')) {
        std::filesystem::path candidate = std::filesystem::path(drive) / (std::string(name) + ".exe");
        if (FileExists(candidate)) return candidate;
    }
#else
    const char* path = std::getenv("PATH");
    if (!path) return {};
    std::string dir;
    std::stringstream paths(path);
    while (std::getline(paths, dir, ':')) {
        std::filesystem::path candidate = std::filesystem::path(dir) / std::string(name);
        if (FileExists(candidate)) return candidate;
    }
#endif
    return {};
}

}  // namespace

PythonExecutionBackend::PythonExecutionBackend() {
    m_runtime = FindExecutable("python");
    if (m_runtime.empty()) m_runtime = FindExecutable("python3");
    if (m_runtime.empty()) m_runtime = FindExecutable("py");
}

PythonExecutionBackend::~PythonExecutionBackend() {
    Cancel();
}

bool PythonExecutionBackend::Supports(ScriptCapability capability) const {
    return RuntimeAvailable() &&
           (capability == ScriptCapability::Build ||
            capability == ScriptCapability::Run ||
            capability == ScriptCapability::Format);
}

std::string PythonExecutionBackend::RuntimeVersion() const {
    if (!RuntimeAvailable()) return "Python unavailable";

    const auto temp = std::filesystem::temp_directory_path();
    const auto out = temp / "luma_python_version_stdout.txt";
    const auto err = temp / "luma_python_version_stderr.txt";
    u64 processId = 0;
    if (!LaunchCaptured(m_runtime, {"-c", "import sys; print(sys.version)"},
                        temp, processId, out, err)) return "Python unavailable";
    WaitForCaptured(processId, 5000);
    std::string version = ReadAll(out);
    if (!version.empty() && version.back() == '\n') version.pop_back();
    return version.empty() ? "Python unavailable" : version;
}

bool PythonExecutionBackend::RuntimeAvailable() const {
    return FileExists(m_runtime);
}

ScriptExecutionResult PythonExecutionBackend::Build(const ScriptExecutionContext& context) {
    if (!RuntimeAvailable()) {
        ScriptExecutionResult result;
        result.stderrText = "Python runtime is not installed or could not be located.";
        result.diagnostics.push_back({ScriptDiagnostic::Severity::Error,
                                      "Python runtime unavailable",
                                      context.script.string(), 1, 1});
        return result;
    }
    return Run(context, {"-m", "py_compile", context.script.string()});
}

ScriptExecutionResult PythonExecutionBackend::Execute(const ScriptExecutionContext& context) {
    if (!RuntimeAvailable()) {
        ScriptExecutionResult result;
        result.stderrText = "Python runtime is not installed or could not be located.";
        result.diagnostics.push_back({ScriptDiagnostic::Severity::Error,
                                      "Python runtime unavailable",
                                      context.script.string(), 1, 1});
        return result;
    }
    if (context.commandFile.empty()) {
        return Run(context, {"-u", context.script.string()});
    }

    const auto temp = std::filesystem::temp_directory_path();
    const u64 nonce = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto wrapper = temp / ("luma_python_bootstrap_" + std::to_string(nonce) + ".py");
    std::ofstream out(wrapper, std::ios::trunc);
    out << "import os, sys, types, json, runpy, math\n";
    out << "os.environ['LUMA_COMMAND_FILE'] = " << std::quoted(context.commandFile.generic_string()) << "\n";
    std::filesystem::path projectRoot;
    for (std::filesystem::path dir = context.script.parent_path(); !dir.empty(); dir = dir.parent_path()) {
        if (dir.filename() == "Assets") {
            projectRoot = dir.parent_path();
            break;
        }
    }
    if (!projectRoot.empty()) {
        out << "os.environ['LUMA_PROJECT_ROOT'] = " << std::quoted(projectRoot.generic_string()) << "\n";
    }
    out << "luma = types.ModuleType('luma')\n";
    out << "luma.__path__ = []\n";
    out << "materials = types.ModuleType('luma.materials')\n";
    out << "nodes = types.ModuleType('luma.materials.nodes')\n";
    out << "textures = types.ModuleType('luma.materials.textures')\n";
    out << "parameters = types.ModuleType('luma.materials.parameters')\n";
    out << "graph_module = types.ModuleType('luma.materials.graph')\n";
    out << "validation = types.ModuleType('luma.materials.validation')\n";
    out << "_command_path = os.environ['LUMA_COMMAND_FILE']\n";
    out << "_command_lock = None\n";
    out << "def _vec(v):\n";
    out << "    if isinstance(v, (list, tuple)): return [float(v[0]), float(v[1]), float(v[2]), float(v[3]) if len(v)>3 else 0.0]\n";
    out << "    return [0.0,0.0,0.0,0.0]\n";
    out << "def _send(command):\n";
    out << "    with open(_command_path, 'a', encoding='utf-8') as f:\n";
    out << "        f.write(json.dumps(command, separators=(',', ':'))+'\\n')\n";
    out << "_SETTING_SPECS = {\n";
    out << "    'domain': {'type':'enum','values':('Surface','PostProcess')},\n";
    out << "    'blendMode': {'type':'enum','values':('Opaque','Masked','Translucent','Additive','Modulate')},\n";
    out << "    'shadingModel': {'type':'enum','values':('DefaultLit','Unlit','Subsurface','ClearCoat','TwoSidedFoliage')},\n";
    out << "    'twoSided': {'type':'bool'},\n";
    out << "    'opacityMaskClip': {'type':'float','minimum':0.0,'maximum':1.0},\n";
    out << "    'translucencyLighting': {'type':'enum','values':('SurfacePerPixel','Unlit')},\n";
    out << "    'refraction': {'type':'enum','values':('None','IndexOfRefraction','PixelOffset')},\n";
    out << "    'postProcessLocation': {'type':'enum','values':('BeforeTonemapping','AfterTonemapping')},\n";
    out << "    'postProcessPriority': {'type':'int','minimum':-2147483648,'maximum':2147483647},\n";
    out << "}\n";
    out << "_DEFAULT_SETTINGS = {\n";
    out << "    'domain':'Surface','blendMode':'Opaque','shadingModel':'DefaultLit',\n";
    out << "    'twoSided':False,'opacityMaskClip':0.3333,'translucencyLighting':'SurfacePerPixel',\n";
    out << "    'refraction':'None','postProcessLocation':'BeforeTonemapping','postProcessPriority':0,\n";
    out << "}\n";
    out << "def supported_settings():\n";
    out << "    return {name:{key:(tuple(value) if key=='values' else value) for key,value in spec.items()} for name,spec in _SETTING_SPECS.items()}\n";
    out << "def _validated_settings(settings):\n";
    out << "    if not isinstance(settings, dict): raise TypeError('material settings must be a dict')\n";
    out << "    validated = {}\n";
    out << "    for name,value in settings.items():\n";
    out << "        spec = _SETTING_SPECS.get(name)\n";
    out << "        if spec is None: raise ValueError('Unknown material setting: '+str(name))\n";
    out << "        kind = spec['type']\n";
    out << "        if kind == 'enum':\n";
    out << "            if not isinstance(value, str): raise TypeError(name+' must be a string enum value')\n";
    out << "            if value not in spec['values']: raise ValueError('Invalid value '+repr(value)+' for '+name+'; valid values: '+', '.join(spec['values']))\n";
    out << "        elif kind == 'bool':\n";
    out << "            if type(value) is not bool: raise TypeError(name+' must be a bool')\n";
    out << "        elif kind == 'float':\n";
    out << "            if isinstance(value, bool) or not isinstance(value, (int, float)): raise TypeError(name+' must be a number')\n";
    out << "            try: value = float(value)\n";
    out << "            except OverflowError: raise ValueError(name+' must be finite and between 0.0 and 1.0')\n";
    out << "            if not math.isfinite(value) or not spec['minimum'] <= value <= spec['maximum']: raise ValueError(name+' must be finite and between 0.0 and 1.0')\n";
    out << "        elif kind == 'int':\n";
    out << "            if type(value) is not int: raise TypeError(name+' must be an integer')\n";
    out << "            if not spec['minimum'] <= value <= spec['maximum']: raise ValueError(name+' is outside the supported 32-bit integer range')\n";
    out << "        validated[name] = value\n";
    out << "    return validated\n";
    out << "class Material:\n";
    out << "    def __init__(self, path, name=None): self.path=path; self.name=name or path.rsplit('/',1)[-1]; self.nodes=[]; self.links=[]; self.settings=dict(_DEFAULT_SETTINGS)\n";
    out << "    def add_node(self, type, x=0.0, y=0.0, properties=None):\n";
    out << "        node_id=len(self.nodes)+2; self.nodes.append({'id':node_id,'type':type,'position':[float(x),float(y)],'properties':properties or {}}); return node_id\n";
    out << "    def connect(self, from_node, from_pin, to_node, to_pin): self.links.append({'from':[int(from_node),int(from_pin)],'to':[int(to_node),int(to_pin)]})\n";
    out << "    def set_settings(self, settings): self.settings.update(_validated_settings(settings)); return self\n";
    out << "    def save(self): _send({'op':'create_material','path':self.path,'name':self.name,'settings':dict(self.settings),'nodes':self.nodes,'links':self.links})\n";
    out << "def create(name='/Game/Materials/M_New', **kwargs):\n";
    out << "    path=name if name.startswith('/') else '/Game/Materials/'+name\n";
    out << "    material=Material(path, kwargs.get('name'))\n";
    out << "    if 'settings' in kwargs: material.set_settings(kwargs['settings'])\n";
    out << "    return material\n";
    out << "def load(path): return Material(path)\n";
    out << "def generate(path, graph=None, name=None, settings=None):\n";
    out << "    material=Material(path, name)\n";
    out << "    if graph is not None:\n";
    out << "        material.nodes=graph.get('nodes',[]); material.links=graph.get('links',[])\n";
    out << "    if settings is not None: material.set_settings(settings)\n";
    out << "    material.save(); return material\n";
    out << "materials.create=create; materials.load=load; materials.generate=generate; materials.supported_settings=supported_settings; materials.SUPPORTED_SETTINGS=supported_settings()\n";
    out << "nodes.Add=Material.add_node; nodes.VectorParameter=lambda m:m\n";
    out << "sys.modules['luma']=luma\n";
    out << "for _name,_module in [('luma.materials',materials),('luma.materials.nodes',nodes),('luma.materials.textures',textures),('luma.materials.parameters',parameters),('luma.materials.graph',graph_module),('luma.materials.validation',validation)]: sys.modules[_name]=_module\n";
    out << "luma.materials=materials\n";
    out << "import contextlib, io, traceback\n";
    out << "_stdout, _stderr = io.StringIO(), io.StringIO()\n";
    out << "_exit_code = 0\n";
    out << "try:\n";
    out << "    with contextlib.redirect_stdout(_stdout), contextlib.redirect_stderr(_stderr):\n";
    out << "        runpy.run_path(sys.argv[1], run_name='__main__')\n";
    out << "except BaseException as _exc:\n";
    out << "    traceback.print_exc(file=_stderr)\n";
    out << "    _exit_code = 1\n";
    out << "_send({'op':'script_output','stdout':_stdout.getvalue(),'stderr':_stderr.getvalue(),'exitCode':_exit_code})\n";
    out << "raise SystemExit(_exit_code)\n";
    out.close();
    if (!out) {
        ScriptExecutionResult result;
        result.stderrText = "Could not write the Python bootstrap script.";
        result.diagnostics.push_back({ScriptDiagnostic::Severity::Error,
                                      result.stderrText, context.script.string(), 1, 1});
        std::error_code ec;
        std::filesystem::remove(wrapper, ec);
        return result;
    }
    std::error_code ec;
    std::filesystem::remove(context.commandFile, ec);
    ScriptExecutionResult result =
        Run(context, {"-u", wrapper.string(), context.script.string()});
    std::filesystem::remove(wrapper, ec);
    return result;
}

ScriptExecutionResult PythonExecutionBackend::Format(const ScriptExecutionContext& context) {
    ScriptExecutionResult result;
    if (!FileExists(context.script)) {
        result.stderrText = "Cannot format an unsaved Python document.";
        return result;
    }

    std::ifstream in(context.script);
    std::vector<std::string> lines;
    for (std::string line; std::getline(in, line);) {
        while (!line.empty() && (line.back() == ' ' || line.back() == '\t')) line.pop_back();
        for (usize i = 0; i < line.size(); ++i) {
            if (line[i] == '\t') line.replace(i, 1, 4, ' ');
        }
        lines.push_back(std::move(line));
    }
    std::ofstream out(context.script, std::ios::trunc);
    for (const std::string& line : lines) out << line << '\n';
    result.succeeded = static_cast<bool>(out);
    result.runtimeVersion = RuntimeVersion();
    if (!result.succeeded) result.stderrText = "Could not write formatted Python source.";
    return result;
}

void PythonExecutionBackend::Cancel() {
    m_cancelled.store(true);
    std::lock_guard lock(m_cancelMutex);
    if (m_processId != 0) TerminateCaptured(m_processId);
}

ScriptExecutionResult PythonExecutionBackend::Run(const ScriptExecutionContext& context,
                                                  const std::vector<std::string>& arguments) {
    m_cancelled.store(false);
    ScriptExecutionResult result;
    result.runtimeVersion = RuntimeVersion();

    const auto temp = std::filesystem::temp_directory_path();
    const u64 nonce = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto out = temp / ("luma_python_" + std::to_string(nonce) + ".stdout");
    const auto err = temp / ("luma_python_" + std::to_string(nonce) + ".stderr");

    u64 processId = 0;
    if (!LaunchCaptured(m_runtime, arguments, context.workingDirectory,
                        processId, out, err)) {
        result.stderrText = "Could not start Python process.";
        result.diagnostics.push_back({ScriptDiagnostic::Severity::Error,
                                      result.stderrText, context.script.string(), 1, 1});
        return result;
    }
    {
        std::lock_guard lock(m_cancelMutex);
        m_processId = processId;
    }

    int exitCode = WaitForCaptured(processId, context.timeoutMilliseconds);
    if (exitCode < 0) {
        if (m_cancelled.load()) {
            result.cancelled = true;
            result.stderrText = "Python execution cancelled.";
        } else {
            result.stderrText = "Python execution timed out.";
        }
    } else {
        result.exitCode = exitCode;
        result.succeeded = exitCode == 0;
    }
    {
        std::lock_guard lock(m_cancelMutex);
        m_processId = 0;
    }
    result.stdoutText = ReadAll(out);
    result.stderrText = ReadAll(err);
    if (!context.commandFile.empty()) {
        std::ifstream commandIn(context.commandFile);
        for (std::string commandLine; std::getline(commandIn, commandLine);) {
            std::string parseError;
            const auto command = ParseJson(commandLine, &parseError);
            if (!command || !command->IsObject()) continue;
            const SerialValue* op = command->Find("op");
            if (!op || op->AsString() != "script_output") continue;
            if (const SerialValue* stdoutValue = command->Find("stdout")) {
                result.stdoutText += stdoutValue->AsString();
            }
            if (const SerialValue* stderrValue = command->Find("stderr")) {
                result.stderrText += stderrValue->AsString();
            }
            if (const SerialValue* exitValue = command->Find("exitCode")) {
                result.exitCode = static_cast<int>(exitValue->AsInt(result.exitCode));
                result.succeeded = result.exitCode == 0;
            }
        }
    }

    std::regex location(R"(([^\s]+\.py):([0-9]+)(?:[:0-9]+)?(?:\s|$))");
    for (std::sregex_iterator it(result.stderrText.begin(), result.stderrText.end(), location), end; it != end; ++it) {
        ScriptDiagnostic diagnostic;
        diagnostic.severity = ScriptDiagnostic::Severity::Error;
        diagnostic.source = (*it)[1].str();
        diagnostic.line = std::max<usize>(1, std::stoull((*it)[2].str()));
        diagnostic.message = "Python exception or syntax error";
        result.diagnostics.push_back(std::move(diagnostic));
    }
    if (result.diagnostics.empty() && !result.succeeded && !result.cancelled) {
        result.diagnostics.push_back({ScriptDiagnostic::Severity::Error,
                                      result.stderrText.empty() ? "Python script failed"
                                                                : "Python script reported an error",
                                      context.script.string(), 1, 1});
    }

    std::error_code ec;
    std::filesystem::remove(out, ec);
    std::filesystem::remove(err, ec);
    return result;
}

ScriptExecutionManager::ScriptExecutionManager() {
    RegisterDefaults();
}

void ScriptExecutionManager::RegisterDefaults() {
    m_registry.Register(CodeLanguage::Python, &m_python);
}

bool ScriptExecutionManager::Start(const ScriptExecutionContext& context,
                                   CodeLanguage language,
                                   ScriptCapability capability) {
    IScriptExecutionBackend* backend = m_registry.Find(language);
    if (!backend || !backend->Supports(capability) || m_running.load()) return false;
    m_active = backend;
    m_running.store(true);
    std::lock_guard lock(m_futureMutex);
    m_future = std::async(std::launch::async, [backend, context, capability]() {
        switch (capability) {
            case ScriptCapability::Build: return backend->Build(context);
            case ScriptCapability::Run: return backend->Execute(context);
            case ScriptCapability::Format: return backend->Format(context);
            case ScriptCapability::Debug:
            case ScriptCapability::Stop:
                return ScriptExecutionResult{};
        }
        return ScriptExecutionResult{};
    });
    return true;
}

bool ScriptExecutionManager::Cancel() {
    if (!m_running.load()) return false;
    if (m_active) m_active->Cancel();
    return true;
}

bool ScriptExecutionManager::Poll(ScriptExecutionResult* result) {
    if (!m_running.load()) return false;
    std::lock_guard lock(m_futureMutex);
    if (m_future.valid() && m_future.wait_for(std::chrono::milliseconds(0)) == std::future_status::ready) {
        if (result) *result = m_future.get();
        m_running.store(false);
        m_active = nullptr;
        return true;
    }
    return false;
}

}  // namespace Luma::CodeEditor
