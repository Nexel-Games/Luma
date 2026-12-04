#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>

#include "Luma/Asset/AssetPath.h"
#include "Luma/AssetImport/ImportMetadata.h"
#include "Luma/AssetImport/ImportSession.h"
#include "Luma/AssetImport/TranslatorRegistry.h"
#include "Luma/Material/MaterialLibrary.h"

using Catch::Approx;
using namespace Luma;
using namespace Luma::Import;

namespace {

std::filesystem::path Fixture(const char* name) {
    return std::filesystem::path(LUMA_SOURCE_DIR) / "Tests" / "Fixtures" / "Import" / name;
}

struct Project {
    std::filesystem::path root;
    std::filesystem::path assets;
    AssetPathResolver paths;
    Material::MaterialLibrary materials;

    explicit Project(const char* name)
        : root(std::filesystem::temp_directory_path() / name),
          assets(root / "Assets"),
          materials(paths) {
        std::filesystem::remove_all(root);
        std::filesystem::create_directories(assets);
        paths.SetGameRoot(assets);
    }

    ~Project() { std::filesystem::remove_all(root); }
};

int FileNodes(const ImportScene& scene) {
    int count = 0;
    for (const ImportNode& node : scene.nodes) {
        if (node.kind == NodeKind::File) {
            ++count;
        }
    }
    return count;
}

bool WaitUntilStopped(ImportSession& session) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (std::chrono::steady_clock::now() < deadline) {
        if (!session.Running()) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return false;
}

bool HasTempFile(const std::filesystem::path& root) {
    if (!std::filesystem::exists(root)) {
        return false;
    }
    for (const auto& entry : std::filesystem::recursive_directory_iterator(root)) {
        if (entry.path().string().find(".tmp") != std::string::npos) {
            return true;
        }
    }
    return false;
}

}  // namespace

TEST_CASE("Translator registry finds model, image, and audio", "[import][session]") {
    const TranslatorRegistry registry = TranslatorRegistry::CreateDefault();
    REQUIRE(registry.Find(Fixture("robot.glb")) != nullptr);
    REQUIRE(registry.Find(Fixture("img_rgba.png")) != nullptr);
    REQUIRE(registry.Find(Fixture("tone_mono.wav")) != nullptr);
    REQUIRE(registry.Find(Fixture("robot.glb"))->CanTranslate(Fixture("robot.glb")));
    const std::vector<std::string> extensions = registry.SupportedExtensions();
    REQUIRE(std::find(extensions.begin(), extensions.end(), ".glb") != extensions.end());
    REQUIRE(std::find(extensions.begin(), extensions.end(), ".png") != extensions.end());
    REQUIRE(std::find(extensions.begin(), extensions.end(), ".wav") != extensions.end());
}

TEST_CASE("Import session translates, imports, reimports, and detects source edits", "[import][session]") {
    Project project("luma-session-import");
    const std::filesystem::path glb = project.root / "robot.glb";
    std::filesystem::copy_file(Fixture("robot.glb"), glb);

    ImportSession session;
    std::string error;
    REQUIRE(session.Translate({glb, Fixture("tone_mono.wav"), Fixture("img_rgba.png")}, &error));
    REQUIRE(FileNodes(session.Scene()) == 3);

    session.Settings().Meshes().Set("uniformScale", 2.0);
    const ImportPlan plan = session.Plan(project.assets);
    REQUIRE(plan.requests.size() > 3);

    FactoryContext context{session.Scene(), session.Settings(), &project.materials, project.paths,
                           [] { return false; }};
    session.Start(plan, context);
    REQUIRE(WaitUntilStopped(session));
    REQUIRE(session.Progress() == Approx(1.0f));

    const std::optional<ImportSummary> summary = session.TakeResult();
    REQUIRE(summary);
    REQUIRE(summary->failed == 0);
    REQUIRE(summary->created == plan.requests.size());
    REQUIRE(summary->files.size() == summary->created);
    REQUIRE(std::filesystem::exists(project.assets / "SM_Body.lmesh"));
    REQUIRE_FALSE(SourceChanged(project.assets / "SM_Body.lmesh"));

    const std::unique_ptr<ImportSession> reimport = ImportSession::ForReimport(project.assets / "SM_Body.lmesh", &error);
    REQUIRE(reimport);
    REQUIRE(reimport->Settings().Meshes().GetFloat("uniformScale") == Approx(2.0));

    {
        std::ofstream append(glb, std::ios::binary | std::ios::app);
        append << '\n';
    }
    REQUIRE(SourceChanged(project.assets / "SM_Body.lmesh"));
}

TEST_CASE("Reimport relocates a moved source and preserves the GUID",
          "[import][session][reimport]") {
    Project project("luma-relocate-import");
    const std::filesystem::path src = project.root / "tex.png";
    std::filesystem::copy_file(Fixture("img_rgba.png"), src);

    // Import the image to produce a texture asset + .meta.
    ImportSession session;
    std::string error;
    REQUIRE(session.Translate({src}, &error));
    const ImportPlan plan = session.Plan(project.assets);
    FactoryContext context{session.Scene(), session.Settings(), &project.materials, project.paths,
                           [] { return false; }};
    session.Start(plan, context);
    REQUIRE(WaitUntilStopped(session));
    const std::optional<ImportSummary> summary = session.TakeResult();
    REQUIRE(summary);
    REQUIRE(summary->failed == 0);
    REQUIRE_FALSE(summary->files.empty());
    const std::filesystem::path assetFile = summary->files.front();

    const std::optional<ImportMetadata> before = ReadMetadata(assetFile);
    REQUIRE(before);
    const AssetId guid = before->guid;
    REQUIRE(guid.IsValid());

    // Relocate the source (move it to a new path).
    const std::filesystem::path moved = project.root / "moved" / "tex.png";
    std::filesystem::create_directories(moved.parent_path());
    std::filesystem::rename(src, moved);

    // A plain reimport now fails — the recorded source is gone.
    REQUIRE_FALSE(ImportSession::ForReimport(assetFile, &error));
    REQUIRE_FALSE(error.empty());

    // A wrong-format replacement is rejected (can't re-point a texture at audio).
    const std::filesystem::path wav = project.root / "snd.wav";
    std::filesystem::copy_file(Fixture("tone_mono.wav"), wav);
    REQUIRE_FALSE(ImportSession::ForReimport(assetFile, &error, wav));
    REQUIRE_FALSE(error.empty());

    // Relocated reimport with the moved source succeeds.
    const std::unique_ptr<ImportSession> relocated =
        ImportSession::ForReimport(assetFile, &error, moved);
    REQUIRE(relocated);
    relocated->Settings().Common().Set("conflict", std::string("Overwrite"));
    const ImportPlan rplan = relocated->Plan(project.assets);
    FactoryContext rcontext{relocated->Scene(), relocated->Settings(), &project.materials,
                            project.paths, [] { return false; }};
    relocated->Start(rplan, rcontext);
    REQUIRE(WaitUntilStopped(*relocated));
    const std::optional<ImportSummary> rsummary = relocated->TakeResult();
    REQUIRE(rsummary);
    REQUIRE(rsummary->failed == 0);

    // The asset keeps its GUID, and its .meta now records the relocated source.
    const std::optional<ImportMetadata> after = ReadMetadata(assetFile);
    REQUIRE(after);
    CHECK(after->guid == guid);
    CHECK(std::filesystem::absolute(after->sourceFile).lexically_normal() ==
          std::filesystem::absolute(moved).lexically_normal());
}

TEST_CASE("Cancelling a multi-file import stops early", "[import][session]") {
    Project project("luma-session-cancel");
    std::vector<std::filesystem::path> copies;
    copies.reserve(50);
    for (int i = 0; i < 50; ++i) {
        const std::filesystem::path copy = project.root / ("img_" + std::to_string(i) + ".png");
        std::filesystem::copy_file(Fixture("img_rgba.png"), copy);
        copies.push_back(copy);
    }

    ImportSession session;
    std::string error;
    REQUIRE(session.Translate(copies, &error));
    const ImportPlan plan = session.Plan(project.assets);
    REQUIRE(plan.requests.size() == 50);

    std::atomic<int> checks{0};
    FactoryContext context{session.Scene(), session.Settings(), &project.materials, project.paths, [&] {
                               if (checks.fetch_add(1) == 0) {
                                   return false;
                               }
                               session.Cancel();
                               return true;
                           }};
    session.Start(plan, context);
    REQUIRE(WaitUntilStopped(session));
    const std::optional<ImportSummary> summary = session.TakeResult();
    REQUIRE(summary);
    REQUIRE(summary->created < 50);
    bool reported = false;
    for (const std::string& message : summary->messages) {
        if (message.find("cancel") != std::string::npos) {
            reported = true;
        }
    }
    REQUIRE(reported);
    REQUIRE_FALSE(HasTempFile(project.assets));
}

TEST_CASE("A missing texture is a warning, not a failed import", "[import][session]") {
    Project project("luma-session-missing-tex");
    const std::filesystem::path source = project.root / "Source";
    std::filesystem::create_directories(source);
    // The glTF and its buffer, but not the two PNGs it references.
    std::filesystem::copy_file(Fixture("robot.gltf"), source / "robot.gltf");
    std::filesystem::copy_file(Fixture("robot.bin"), source / "robot.bin");

    ImportSession session;
    std::string error;
    REQUIRE(session.Translate({source / "robot.gltf"}, &error));
    const ImportPlan plan = session.Plan(project.assets);
    REQUIRE(plan.warnings.size() == 2);
    for (const AssetRequest& request : plan.requests) REQUIRE(request.type != AssetType::Texture);

    FactoryContext context{session.Scene(), session.Settings(), &project.materials, project.paths,
                           [] { return false; }};
    session.Start(plan, context);
    REQUIRE(WaitUntilStopped(session));
    const std::optional<ImportSummary> summary = session.TakeResult();
    REQUIRE(summary);
    REQUIRE(summary->failed == 0);
    REQUIRE(summary->warnings.size() == 2);
    REQUIRE(std::filesystem::exists(project.assets / "M_Paint.lmat"));
    const Material::Material* paint = project.materials.GetMaterial("/Game/M_Paint");
    REQUIRE(paint);
    REQUIRE(paint->Input(Material::MaterialParameter::BaseColor).texture.empty());
    REQUIRE(paint->Input(Material::MaterialParameter::Normal).texture.empty());
}

TEST_CASE("Translator registration is atomic and releases claimed extensions", "[import][session]") {
    class Curve final : public ITranslator {
    public:
        std::string_view Name() const override { return "Curve"; }
        std::vector<std::string> Extensions() const override { return {".curve"}; }
        bool Translate(const std::filesystem::path&, ImportScene&, std::string*) override { return true; }
    };
    auto& registry = Translators();
    auto token = registry.Register(std::make_unique<Curve>(), "Curves");
    REQUIRE(token);
    CHECK(registry.Find("one.CURVE"));
    ImportSession session;
    CHECK(session.Translate({"one.curve"}, nullptr));
    std::string error;
    CHECK_FALSE(registry.Register(std::make_unique<Curve>(), "Another", &error));
    CHECK_FALSE(error.empty());
    token.Reset();
    CHECK_FALSE(registry.Find("one.curve"));
}
