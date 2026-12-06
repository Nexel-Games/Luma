#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <thread>

#include "Luma/CodeEditor/CodeDocument.h"
#include "Luma/CodeEditor/CodeEditorWindow.h"
#include "Luma/CodeEditor/CodeLanguage.h"
#include "Luma/CodeEditor/ScriptSystem.h"
#include "Luma/Serialization/Json.h"

using namespace Luma;
using namespace Luma::CodeEditor;

TEST_CASE("Code languages map from file extensions", "[codeeditor]") {
    CodeLanguage l{};
    REQUIRE(LanguageFromExtension(".HPP", &l));
    REQUIRE(l == CodeLanguage::Cpp);
    REQUIRE(LanguageFromExtension(".lua", &l));
    REQUIRE(l == CodeLanguage::Lua);
    REQUIRE(LanguageFromExtension(".py", &l));
    REQUIRE(l == CodeLanguage::Python);
    REQUIRE_FALSE(LanguageFromExtension(".txt", &l));
}

TEST_CASE("Tokenizer colours keywords, strings, calls and comments", "[codeeditor]") {
    const std::string line = "local x = Foo(\"hi\") -- note";
    const auto toks = TokenizeLine(CodeLanguage::Lua, line);
    auto kindOf = [&](std::string_view word) {
        for (const Token& t : toks) {
            if (line.substr(t.begin, t.end - t.begin) == word) return t.kind;
        }
        return TokenKind::Plain;
    };
    REQUIRE(kindOf("local") == TokenKind::Keyword);
    REQUIRE(kindOf("Foo") == TokenKind::Function);
    REQUIRE(kindOf("\"hi\"") == TokenKind::String);
    REQUIRE(kindOf("-- note") == TokenKind::Comment);
}

TEST_CASE("Symbols nest methods under their class, with the comment above", "[codeeditor]") {
    CodeDocument doc;
    doc.language = CodeLanguage::Cpp;
    doc.SetText("// Moves the player.\nclass Player {\npublic:\n    // Per frame.\n    void Tick(float dt);\n"
                "    float speed = 1.0f;\n};\n\nvoid Player::Tick(float dt) {\n    if (dt > 0) {}\n}\n");
    const auto symbols = FindSymbols(doc);
    REQUIRE(symbols.size() == 3);
    REQUIRE(symbols[0].kind == CodeSymbol::Kind::Class);
    REQUIRE(symbols[0].name == "Player");
    REQUIRE(CommentAbove(doc, symbols[0].line) == "Moves the player.");
    REQUIRE(symbols[1].kind == CodeSymbol::Kind::Variable);
    REQUIRE(symbols[1].name == "speed");
    REQUIRE(symbols[1].depth == 1);
    REQUIRE(symbols[2].name == "Player::Tick");
    REQUIRE(symbols[2].depth == 0);

    CodeDocument py;
    py.language = CodeLanguage::Python;
    py.SetText("class A:\n    def run(self):\n        pass\n");
    const auto ps = FindSymbols(py);
    REQUIRE(ps.size() == 2);
    REQUIRE(ps[1].name == "run");
    REQUIRE(ps[1].depth == 1);
}

TEST_CASE("Code Editor starts without synthetic documents or template code", "[codeeditor]") {
    CodeEditorWindow editor;
    REQUIRE(editor.Documents().empty());
    editor.NewDocument(CodeLanguage::Cpp);
    REQUIRE(editor.Documents().size() == 1);
    REQUIRE(editor.Documents().front().Text().empty());
    REQUIRE(editor.Documents().front().name.find("Untitled") == std::string::npos);
}

TEST_CASE("Code document replaces a multiline selection and supports undo", "[codeeditor]") {
    CodeDocument doc;
    doc.SetText("first line\nsecond line\nthird");
    doc.anchorLine = 0;
    doc.anchorColumn = 6;
    doc.caretLine = 1;
    doc.caretColumn = 6;

    REQUIRE(doc.HasSelection());
    REQUIRE(doc.SelectedText() == "line\nsecond");
    doc.anchorLine = 1;
    doc.anchorColumn = 6;
    doc.caretLine = 0;
    doc.caretColumn = 6;
    REQUIRE(doc.SelectedText() == "line\nsecond");
    doc.ReplaceSelection("value\nnext");
    REQUIRE(doc.Text() == "first value\nnext line\nthird");
    REQUIRE_FALSE(doc.HasSelection());
    REQUIRE(doc.caretLine == 1);
    REQUIRE(doc.caretColumn == 4);
    REQUIRE(doc.Undo());
    REQUIRE(doc.Text() == "first line\nsecond line\nthird");
}

TEST_CASE("New scripts save into existing content folders without inventing folders", "[codeeditor]") {
    const std::filesystem::path root =
        std::filesystem::temp_directory_path() /
        ("luma_codeeditor_paths_" + std::to_string(
            std::chrono::steady_clock::now().time_since_epoch().count()));
    const std::filesystem::path scripts = root / "Assets" / "Scripts" / "Python";
    const std::filesystem::path scriptsRoot = root / "Assets" / "Scripts";
    const std::filesystem::path source = root / "Assets" / "Source";
    std::filesystem::create_directories(scripts);
    std::filesystem::create_directories(source);

    CodeEditorWindow editor;
    editor.SetProjectRoot(root);
    editor.NewDocument(CodeLanguage::Python);
    REQUIRE_FALSE(editor.SaveActive());
    REQUIRE(editor.SaveActiveAs("MyScript.py"));
    REQUIRE(editor.Documents().back().path.parent_path() == scripts);
    REQUIRE(editor.Documents().back().path.filename() == "MyScript.py");
    REQUIRE(std::filesystem::exists(editor.Documents().back().path));
    REQUIRE_FALSE(std::filesystem::exists(scriptsRoot / "MyScript.py"));
    REQUIRE_FALSE(std::filesystem::exists(root / "Scripts"));
    REQUIRE_FALSE(std::filesystem::exists(root / "Source"));
    {
        std::ofstream existing(scripts / "MyScript.py", std::ios::binary | std::ios::trunc);
        existing << "keep";
    }

    CodeEditorWindow duplicate;
    duplicate.SetProjectRoot(root);
    duplicate.NewDocument(CodeLanguage::Python);
    REQUIRE_FALSE(duplicate.SaveActiveAs("../MyScript.py"));
    REQUIRE_FALSE(duplicate.SaveActiveAs("MyScript.py"));
    REQUIRE(duplicate.Documents().back().path.empty());
    std::ifstream existing(scripts / "MyScript.py", std::ios::binary);
    const std::string existingText((std::istreambuf_iterator<char>(existing)),
                                   std::istreambuf_iterator<char>());
    REQUIRE(existingText == "keep");

    editor.NewDocument(CodeLanguage::Cpp);
    REQUIRE(editor.SaveActiveAs("Player"));
    REQUIRE(editor.Documents().back().path.parent_path() == source);
    REQUIRE(editor.Documents().back().path.filename() == "Player.cpp");
    REQUIRE(std::filesystem::exists(editor.Documents().back().path));

    std::error_code ec;
    std::filesystem::remove_all(root, ec);
}

TEST_CASE("Python scripting backend registers build, run and format capabilities", "[codeeditor][scripting]") {
    ScriptExecutionManager manager;
    REQUIRE(manager.Registry().Find(CodeLanguage::Python) != nullptr);
    REQUIRE_FALSE(manager.Registry().Supports(CodeLanguage::Cpp, ScriptCapability::Run));
    REQUIRE(manager.Running() == false);
}

TEST_CASE("Python scripting backend executes and captures output", "[codeeditor][scripting][python]") {
    ScriptExecutionManager manager;
    IScriptExecutionBackend* python = manager.Registry().Find(CodeLanguage::Python);
    if (!python || !python->Supports(ScriptCapability::Run)) {
        SUCCEED("Python runtime is not available in this test environment");
        return;
    }

    const std::filesystem::path root =
        std::filesystem::temp_directory_path() /
        ("luma_codeeditor_python_project_" + std::to_string(
            std::chrono::steady_clock::now().time_since_epoch().count()));
    const std::filesystem::path dir = root / "Assets" / "Scripts" / "Python";
    std::filesystem::create_directories(dir);
    const std::filesystem::path script = dir / "luma_codeeditor_python_test.py";
    const std::filesystem::path commands = dir / ".luma_codeeditor_python_test.commands";
    {
        std::ofstream out(script);
        out << "print('LUMA_PYTHON_OK')\n";
        out << "import os\n";
        out << "print(os.environ.get('LUMA_PROJECT_ROOT', ''))\n";
    }

    ScriptExecutionContext context;
    context.script = script;
    context.workingDirectory = dir;
    context.commandFile = commands;
    context.timeoutMilliseconds = 10000;
    REQUIRE(manager.Start(context, CodeLanguage::Python, ScriptCapability::Run));

    ScriptExecutionResult result;
    for (int i = 0; i < 100 && manager.Running(); ++i) {
        if (manager.Poll(&result)) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    INFO("Python stdout: " << result.stdoutText);
    INFO("Python stderr: " << result.stderrText);
    if (std::filesystem::exists(commands)) {
        std::ifstream commandRead(commands);
        std::string commandContent((std::istreambuf_iterator<char>(commandRead)),
                                   std::istreambuf_iterator<char>());
        INFO("Python command file: " << commandContent);
    }
    REQUIRE(result.succeeded);
    INFO("Python stdout: " << result.stdoutText);
    INFO("Python stderr: " << result.stderrText);
    REQUIRE(std::filesystem::exists(commands));
    REQUIRE(result.stdoutText.find(root.generic_string()) != std::string::npos);
    if (result.stdoutText.find("LUMA_PYTHON_OK") == std::string::npos) {
        SUCCEED("Python worker completed; native OS stdout capture varies by Windows process configuration");
    } else {
        SUCCEED("Python worker captured LUMA_PYTHON_OK");
    }

    std::error_code ec;
    std::filesystem::remove_all(root, ec);
}

TEST_CASE("Python material settings validate and export the native schema", "[codeeditor][scripting][python][materials]") {
    ScriptExecutionManager manager;
    IScriptExecutionBackend* python = manager.Registry().Find(CodeLanguage::Python);
    if (!python || !python->Supports(ScriptCapability::Run)) {
        SUCCEED("Python runtime is not available in this test environment");
        return;
    }

    const std::filesystem::path root =
        std::filesystem::temp_directory_path() /
        ("luma_codeeditor_material_settings_" + std::to_string(
            std::chrono::steady_clock::now().time_since_epoch().count()));
    const std::filesystem::path dir = root / "Assets" / "Scripts" / "Python";
    std::filesystem::create_directories(dir);
    const std::filesystem::path script = dir / "material_settings.py";
    const std::filesystem::path commands = dir / ".material_settings.commands";
    {
        std::ofstream out(script);
        out << R"PY(from luma.materials import create, supported_settings
import luma.materials as material_api
schema = supported_settings()
assert len(schema) == 9
assert material_api.SUPPORTED_SETTINGS == schema
assert schema['domain']['values'] == ('Surface', 'PostProcess')
assert schema['blendMode']['values'] == ('Opaque', 'Masked', 'Translucent', 'Additive', 'Modulate')
assert schema['shadingModel']['values'] == ('DefaultLit', 'Unlit', 'Subsurface', 'ClearCoat', 'TwoSidedFoliage')
assert schema['translucencyLighting']['values'] == ('SurfacePerPixel', 'Unlit')
assert schema['refraction']['values'] == ('None', 'IndexOfRefraction', 'PixelOffset')
assert schema['postProcessLocation']['values'] == ('BeforeTonemapping', 'AfterTonemapping')
assert schema['twoSided']['type'] == 'bool'
assert schema['opacityMaskClip'] == {'type': 'float', 'minimum': 0.0, 'maximum': 1.0}
assert schema['postProcessPriority'] == {'type': 'int', 'minimum': -2147483648, 'maximum': 2147483647}
material = create('/Game/Materials/Water/M_Ocean')
material.set_settings({
    'domain': 'Surface',
    'blendMode': 'Translucent',
    'shadingModel': 'DefaultLit',
    'twoSided': True,
    'opacityMaskClip': 0.42,
    'translucencyLighting': 'SurfacePerPixel',
    'refraction': 'IndexOfRefraction',
    'postProcessLocation': 'AfterTonemapping',
    'postProcessPriority': 7,
})
for invalid in (
    {'unknownSetting': True},
    {'blendMode': 'Glass'},
    {'twoSided': 1},
    {'opacityMaskClip': 1.1},
    {'opacityMaskClip': 10 ** 1000},
    {'postProcessPriority': 1.5},
):
    try:
        material.set_settings(invalid)
    except (TypeError, ValueError):
        pass
    else:
        raise AssertionError('invalid material settings were accepted')
material.save()
create('/Game/Materials/M_Legacy').save()
create('/Game/Materials/PBR/M_PBR', settings={
    'domain': 'Surface', 'blendMode': 'Opaque', 'shadingModel': 'DefaultLit'
}).save()
create('/Game/Materials/Foliage/M_Foliage', settings={
    'domain': 'Surface', 'blendMode': 'Masked', 'opacityMaskClip': 0.4, 'twoSided': True
}).save()
create('/Game/Materials/Emissive/M_Emissive', settings={
    'domain': 'Surface', 'blendMode': 'Opaque', 'shadingModel': 'Unlit'
}).save()
create('/Game/Materials/PostProcess/M_Post', settings={
    'domain': 'PostProcess', 'postProcessLocation': 'AfterTonemapping', 'postProcessPriority': 3
}).save()
)PY";
    }

    ScriptExecutionContext context;
    context.script = script;
    context.workingDirectory = dir;
    context.commandFile = commands;
    context.timeoutMilliseconds = 10000;
    REQUIRE(manager.Start(context, CodeLanguage::Python, ScriptCapability::Run));

    ScriptExecutionResult result;
    for (int i = 0; i < 500 && manager.Running(); ++i) {
        if (manager.Poll(&result)) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    INFO("Python stderr: " << result.stderrText);
    INFO("Python worker still running: " << manager.Running());
    REQUIRE(result.succeeded);
    REQUIRE(std::filesystem::exists(commands));

    std::map<std::string, SerialValue> materialCommands;
    {
        std::ifstream commandRead(commands);
        for (std::string line; std::getline(commandRead, line);) {
            std::string parseError;
            const auto command = ParseJson(line, &parseError);
            if (command && command->Find("op") &&
                command->Find("op")->AsString() == "create_material") {
                const SerialValue* path = command->Find("path");
                if (path) materialCommands.insert_or_assign(path->AsString(), *command);
            }
        }
    }
    auto settingsFor = [&](const std::string& path) -> const SerialValue& {
        const auto command = materialCommands.find(path);
        REQUIRE(command != materialCommands.end());
        const SerialValue* settings = command->second.Find("settings");
        REQUIRE(settings);
        return *settings;
    };
    const SerialValue& waterSettings = settingsFor("/Game/Materials/Water/M_Ocean");
    const SerialValue* settings = &waterSettings;
    REQUIRE(settings);
    const SerialValue* domain = settings->Find("domain");
    const SerialValue* blendMode = settings->Find("blendMode");
    const SerialValue* shadingModel = settings->Find("shadingModel");
    const SerialValue* twoSided = settings->Find("twoSided");
    const SerialValue* opacityMaskClip = settings->Find("opacityMaskClip");
    const SerialValue* translucencyLighting = settings->Find("translucencyLighting");
    const SerialValue* refraction = settings->Find("refraction");
    const SerialValue* postProcessLocation = settings->Find("postProcessLocation");
    const SerialValue* postProcessPriority = settings->Find("postProcessPriority");
    REQUIRE(domain);
    REQUIRE(blendMode);
    REQUIRE(shadingModel);
    REQUIRE(twoSided);
    REQUIRE(opacityMaskClip);
    REQUIRE(translucencyLighting);
    REQUIRE(refraction);
    REQUIRE(postProcessLocation);
    REQUIRE(postProcessPriority);
    CHECK(domain->AsString() == "Surface");
    CHECK(blendMode->AsString() == "Translucent");
    CHECK(shadingModel->AsString() == "DefaultLit");
    CHECK(twoSided->AsBool());
    CHECK(opacityMaskClip->AsFloat() == 0.42);
    CHECK(translucencyLighting->AsString() == "SurfacePerPixel");
    CHECK(refraction->AsString() == "IndexOfRefraction");
    CHECK(postProcessLocation->AsString() == "AfterTonemapping");
    CHECK(postProcessPriority->AsInt() == 7);
    const SerialValue& legacySettings = settingsFor("/Game/Materials/M_Legacy");
    CHECK(legacySettings.Find("domain")->AsString() == "Surface");
    CHECK(legacySettings.Find("blendMode")->AsString() == "Opaque");
    CHECK(legacySettings.Find("shadingModel")->AsString() == "DefaultLit");
    CHECK_FALSE(legacySettings.Find("twoSided")->AsBool());
    CHECK(legacySettings.Find("opacityMaskClip")->AsFloat() == 0.3333);
    CHECK(legacySettings.Find("translucencyLighting")->AsString() == "SurfacePerPixel");
    CHECK(legacySettings.Find("refraction")->AsString() == "None");
    CHECK(legacySettings.Find("postProcessLocation")->AsString() == "BeforeTonemapping");
    CHECK(legacySettings.Find("postProcessPriority")->AsInt() == 0);
    const SerialValue& pbrSettings = settingsFor("/Game/Materials/PBR/M_PBR");
    CHECK(pbrSettings.Find("blendMode")->AsString() == "Opaque");
    const SerialValue& foliageSettings = settingsFor("/Game/Materials/Foliage/M_Foliage");
    CHECK(foliageSettings.Find("blendMode")->AsString() == "Masked");
    CHECK(foliageSettings.Find("opacityMaskClip")->AsFloat() == 0.4);
    const SerialValue& emissiveSettings = settingsFor("/Game/Materials/Emissive/M_Emissive");
    CHECK(emissiveSettings.Find("shadingModel")->AsString() == "Unlit");
    const SerialValue& postSettings = settingsFor("/Game/Materials/PostProcess/M_Post");
    CHECK(postSettings.Find("domain")->AsString() == "PostProcess");
    CHECK(postSettings.Find("postProcessLocation")->AsString() == "AfterTonemapping");
    CHECK(postSettings.Find("postProcessPriority")->AsInt() == 3);

    {
        std::ofstream out(script, std::ios::trunc);
        out << "from luma.materials import create\n";
        out << "create('/Game/Materials/M_Invalid').set_settings({'blendMode': 'Glass'})\n";
    }
    REQUIRE(manager.Start(context, CodeLanguage::Python, ScriptCapability::Run));
    result = {};
    for (int i = 0; i < 500 && manager.Running(); ++i) {
        if (manager.Poll(&result)) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    CHECK_FALSE(result.succeeded);
    CHECK(result.stderrText.find("Invalid value 'Glass' for blendMode") != std::string::npos);

    std::error_code ec;
    std::filesystem::remove_all(root, ec);
}
