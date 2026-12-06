#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <vector>

#include "Luma/Asset/AssetPath.h"
#include "Luma/AssetImport/Factories/FactoryCommon.h"
#include "Luma/Asset/ImageDecode.h"
#include "Luma/AssetImport/ImportMetadata.h"
#include "Luma/AssetImport/Translators/ImageTranslator.h"
#include "Luma/AssetImport/Translators/ModelTranslator.h"
#include "Luma/Asset/LumaMesh.h"
#include "Luma/Asset/LumaSkeletalMesh.h"
#include "Luma/Material/MaterialLibrary.h"
#include "Luma/Material/MaterialTypes.h"

using Catch::Approx;
using namespace Luma;
using namespace Luma::Import;

namespace {

std::filesystem::path Fixture(const char* name) {
    return std::filesystem::path(LUMA_SOURCE_DIR) / "Tests" / "Fixtures" / "Import" / name;
}

std::filesystem::path SkinFixture() {
    return std::filesystem::path(LUMA_SOURCE_DIR) / "ThirdParty" / "assimp" / "test" / "models" /
           "glTF2" / "simple_skin" / "simple_skin.gltf";
}

std::filesystem::path AnimationFixture() {
    return std::filesystem::path(LUMA_SOURCE_DIR) / "ThirdParty" / "assimp" / "test" / "models" /
           "FBX" / "animation_with_skeleton.fbx";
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

    FactoryContext Context(const ImportScene& scene, const PipelineStack& settings, bool cancel = false) {
        return FactoryContext{scene, settings, &materials, paths, [cancel] { return cancel; }};
    }
};

std::string ReadBytes(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

void WriteBmp(const std::filesystem::path& file, int width, int height) {
    const int row = width * 3;
    const int pixels = row * height;
    std::vector<std::uint8_t> data(54 + static_cast<size_t>(pixels), 0);
    data[0] = 'B';
    data[1] = 'M';
    const auto store = [&](int offset, std::uint32_t value) {
        data[offset] = static_cast<std::uint8_t>(value);
        data[offset + 1] = static_cast<std::uint8_t>(value >> 8);
        data[offset + 2] = static_cast<std::uint8_t>(value >> 16);
        data[offset + 3] = static_cast<std::uint8_t>(value >> 24);
    };
    store(2, static_cast<std::uint32_t>(data.size()));
    store(10, 54);
    store(14, 40);
    store(18, static_cast<std::uint32_t>(width));
    store(22, static_cast<std::uint32_t>(height));
    data[26] = 1;
    data[28] = 24;
    std::ofstream out(file, std::ios::binary);
    out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
}

const AssetRequest* FindFile(const ImportPlan& plan, const char* name) {
    for (const AssetRequest& request : plan.requests) {
        if (request.destFile.filename() == name) {
            return &request;
        }
    }
    return nullptr;
}

}  // namespace

TEST_CASE("Robot GLB import writes meshes, materials, and textures", "[import][factory]") {
    Project project("luma-factory-robot");
    ImportScene scene;
    std::string error;
    REQUIRE(ModelTranslator{}.Translate(Fixture("robot.glb"), scene, &error));
    PipelineStack settings;
    settings.Textures().Set("maxSize", "256");
    const ImportPlan plan = settings.BuildPlan(scene, project.assets);
    FactoryContext context = project.Context(scene, settings);

    for (const AssetRequest& request : plan.requests) {
        const FactoryResult result = CreateAsset(request, context);
        INFO(result.error);
        REQUIRE(result.ok);
        REQUIRE(std::filesystem::exists(result.file));
        REQUIRE(std::filesystem::exists(MetadataPathFor(result.file)));
    }

    for (const char* name : {"SM_Body.lmesh", "SM_Arm.lmesh", "M_Paint.lmat", "M_Metal.lmat", "T_Paint_D.png",
                             "T_Paint_N.png"}) {
        REQUIRE(std::filesystem::exists(project.assets / name));
        REQUIRE(std::filesystem::exists(project.assets / (std::string(name) + ".meta")));
    }

    const auto body = LumaMeshIO::ReadMesh(project.assets / "SM_Body.lmesh");
    REQUIRE(body);
    REQUIRE(body->vertices.size() == 24);
    REQUIRE_FALSE(body->submeshes.empty());
    REQUIRE(body->submeshes[0].materialName == "/Game/M_Paint");

    const Material::Material* paint = project.materials.GetMaterial("/Game/M_Paint");
    REQUIRE(paint != nullptr);
    REQUIRE(paint->Input(Material::MaterialParameter::BaseColor).texture == "/Game/T_Paint_D");
    REQUIRE(paint->Input(Material::MaterialParameter::Normal).texture == "/Game/T_Paint_N");
    REQUIRE(paint->Input(Material::MaterialParameter::Roughness).constant.x == Approx(0.6f));

    const auto diffuse = DecodeImageFile(project.assets / "T_Paint_D.png", &error);
    REQUIRE(diffuse);
    REQUIRE(diffuse->width == 64);
    REQUIRE(diffuse->height == 64);

    const AssetRequest* bodyRequest = FindFile(plan, "SM_Body.lmesh");
    REQUIRE(bodyRequest != nullptr);
    auto first = ReadMetadata(bodyRequest->destFile);
    REQUIRE(first);
    CHECK(first->placement.IsIdentity());  // new imports place as-is
    // The asset's placement transform (Inspector) survives a reimport.
    first->placement.position = {0.0f, 1.5f, 0.0f};
    first->placement.rotation = {0.0f, 90.0f, 0.0f};
    first->placement.scale = {0.01f, 0.01f, 0.01f};
    std::string metaError;
    REQUIRE(WriteMetadata(bodyRequest->destFile, *first, &metaError));
    const auto reread = ReadMetadata(bodyRequest->destFile);
    REQUIRE(reread);
    CHECK(reread->placement.rotation.y == Approx(90.0f));
    CHECK(reread->placement.scale.x == Approx(0.01f));
    AssetRequest again = *bodyRequest;
    again.policy = ConflictPolicy::Overwrite;
    again.exists = true;
    const FactoryResult overwritten = CreateAsset(again, context);
    REQUIRE(overwritten.ok);
    const auto second = ReadMetadata(bodyRequest->destFile);
    REQUIRE(second);
    REQUIRE(second->guid == first->guid);
    CHECK(second->placement.position.y == Approx(1.5f));
    CHECK(second->placement.rotation.y == Approx(90.0f));
    CHECK(second->placement.scale.z == Approx(0.01f));

    std::ofstream oldFile(project.assets / "SM_Arm.lmesh", std::ios::binary | std::ios::trunc);
    oldFile << "keep-me";
    oldFile.close();
    AssetRequest skip = *FindFile(plan, "SM_Arm.lmesh");
    skip.policy = ConflictPolicy::Skip;
    skip.exists = true;
    const FactoryResult skipped = CreateAsset(skip, context);
    REQUIRE(skipped.ok);
    REQUIRE(skipped.skipped);
    REQUIRE(ReadBytes(project.assets / "SM_Arm.lmesh") == "keep-me");
}

TEST_CASE("A cancelled import leaves no files or temp files", "[import][factory]") {
    Project project("luma-factory-cancel");
    ImportScene scene;
    std::string error;
    REQUIRE(ModelTranslator{}.Translate(Fixture("robot.glb"), scene, &error));
    PipelineStack settings;
    const ImportPlan plan = settings.BuildPlan(scene, project.assets);
    FactoryContext context = project.Context(scene, settings, true);
    for (const AssetRequest& request : plan.requests) {
        const FactoryResult result = CreateAsset(request, context);
        REQUIRE_FALSE(result.ok);
    }
    for (const auto& entry : std::filesystem::directory_iterator(project.assets)) {
        const std::string name = entry.path().filename().string();
        REQUIRE(name.find(".tmp") == std::string::npos);
        REQUIRE(entry.path().extension() != ".lmesh");
        REQUIRE(entry.path().extension() != ".lmat");
        REQUIRE(entry.path().extension() != ".png");
    }
}

TEST_CASE("Skeletal import writes matching skeleton and skinned mesh assets", "[import][factory][skeletal]") {
    Project project("luma-factory-skin");
    ImportScene scene;
    std::string error;
    REQUIRE(ModelTranslator{}.Translate(SkinFixture(), scene, &error));
    PipelineStack settings;
    const ImportPlan plan = settings.BuildPlan(scene, project.assets);
    FactoryContext context = project.Context(scene, settings);

    const AssetRequest* skeletonRequest = nullptr;
    const AssetRequest* meshRequest = nullptr;
    for (const AssetRequest& request : plan.requests) {
        if (request.type == AssetType::Skeleton) skeletonRequest = &request;
        if (request.type == AssetType::SkeletalMesh) meshRequest = &request;
    }
    REQUIRE(skeletonRequest != nullptr);
    REQUIRE(meshRequest != nullptr);
    REQUIRE(meshRequest->skeletonAsset.IsValid());

    const FactoryResult skeletonResult = CreateAsset(*skeletonRequest, context);
    INFO(skeletonResult.error);
    REQUIRE(skeletonResult.ok);
    const FactoryResult meshResult = CreateAsset(*meshRequest, context);
    INFO(meshResult.error);
    REQUIRE(meshResult.ok);

    const auto skeleton = LumaSkeletonIO::ReadSkeleton(skeletonResult.file);
    REQUIRE(skeleton);
    const auto mesh = LumaSkinnedMeshIO::ReadSkinnedMesh(meshResult.file, *skeleton, &error);
    INFO(error);
    REQUIRE(mesh);
    const auto skeletonMetadata = ReadMetadata(skeletonResult.file);
    const auto meshMetadata = ReadMetadata(meshResult.file);
    REQUIRE(skeletonMetadata);
    REQUIRE(meshMetadata);
    REQUIRE(mesh->skin.skeletonAsset == skeletonMetadata->guid);
    REQUIRE(skeletonMetadata->type == AssetType::Skeleton);
    REQUIRE(meshMetadata->type == AssetType::SkeletalMesh);
}

TEST_CASE("Combining skeletal parts writes one skinned mesh with a section per part",
          "[import][factory][skeletal]") {
    Project project("luma-factory-skin-combine");
    ImportScene scene;
    std::string error;
    REQUIRE(ModelTranslator{}.Translate(Fixture("skinned_two_parts.gltf"), scene, &error));
    REQUIRE(scene.OfKind(NodeKind::SkeletalMesh).size() == 2);

    PipelineStack settings;  // skeletal combine is on by default
    REQUIRE(settings.Meshes().GetBool("combineSkeletalMeshes"));
    const ImportPlan plan = settings.BuildPlan(scene, project.assets);
    FactoryContext context = project.Context(scene, settings);

    const AssetRequest* skeletonRequest = nullptr;
    const AssetRequest* meshRequest = nullptr;
    int skeletalMeshCount = 0;
    for (const AssetRequest& request : plan.requests) {
        if (request.type == AssetType::Skeleton) skeletonRequest = &request;
        if (request.type == AssetType::SkeletalMesh) {
            meshRequest = &request;
            ++skeletalMeshCount;
        }
    }
    REQUIRE(skeletonRequest != nullptr);
    REQUIRE(meshRequest != nullptr);
    REQUIRE(skeletalMeshCount == 1);              // the two parts collapsed into one asset
    REQUIRE(meshRequest->sources.size() == 2);    // ... built from both source nodes

    const FactoryResult skeletonResult = CreateAsset(*skeletonRequest, context);
    INFO(skeletonResult.error);
    REQUIRE(skeletonResult.ok);
    const FactoryResult meshResult = CreateAsset(*meshRequest, context);
    INFO(meshResult.error);
    REQUIRE(meshResult.ok);

    const auto skeleton = LumaSkeletonIO::ReadSkeleton(skeletonResult.file);
    REQUIRE(skeleton);
    const auto mesh = LumaSkinnedMeshIO::ReadSkinnedMesh(meshResult.file, *skeleton, &error);
    INFO(error);
    REQUIRE(mesh);
    CHECK(mesh->mesh.submeshes.size() == 2);      // a section per merged part
    CHECK(mesh->skin.vertexInfluenceRanges.size() == mesh->mesh.vertices.size());
    REQUIRE(mesh->IsValid(*skeleton, &error));
}

TEST_CASE("Animated FBX import writes a clip bound to its planned skeleton",
          "[import][factory][animation][skeletal]") {
    Project project("luma-factory-animation");
    ImportScene scene;
    std::string error;
    REQUIRE(ModelTranslator{}.Translate(AnimationFixture(), scene, &error));
    PipelineStack settings;
    settings.Meshes().Set("importMeshes", false);
    settings.Materials().Set("materialMode", "Do Not Import");
    const ImportPlan plan = settings.BuildPlan(scene, project.assets);
    const AssetRequest* skeletonRequest = nullptr;
    const AssetRequest* clipRequest = nullptr;
    for (const AssetRequest& request : plan.requests) {
        if (request.type == AssetType::Skeleton) skeletonRequest = &request;
        if (request.type == AssetType::AnimationClip) clipRequest = &request;
    }
    REQUIRE(skeletonRequest);
    REQUIRE(clipRequest);

    ModelPayloadCache modelCache;
    FactoryContext context = project.Context(scene, settings);
    context.modelCache = &modelCache;
    const FactoryResult skeletonResult = CreateAsset(*skeletonRequest, context);
    INFO(skeletonResult.error);
    REQUIRE(skeletonResult.ok);
    const FactoryResult clipResult = CreateAsset(*clipRequest, context);
    INFO(clipResult.error);
    REQUIRE(clipResult.ok);

    const auto skeleton = LumaSkeletonIO::ReadSkeleton(skeletonResult.file);
    REQUIRE(skeleton);
    const auto clip = LumaAnimationIO::ReadAnimation(clipResult.file, &error);
    INFO(error);
    REQUIRE(clip);
    const auto skeletonMetadata = ReadMetadata(skeletonResult.file);
    REQUIRE(skeletonMetadata);
    CHECK(clip->skeletonAsset == skeletonMetadata->guid);
    CHECK(clip->IsValidForJointCount(skeleton->joints.size(), &error));
}

TEST_CASE("PSD imports as PNG and maxSize downscales only when needed", "[import][factory]") {
    Project project("luma-factory-images");
    std::string error;
    PipelineStack settings;
    settings.Textures().Set("maxSize", "256");

    ImportScene psd;
    REQUIRE(ImageTranslator{}.Translate(Fixture("img.psd"), psd, &error));
    FactoryContext context = project.Context(psd, settings);
    const ImportPlan psdPlan = settings.BuildPlan(psd, project.assets);
    REQUIRE(psdPlan.requests.size() == 1);
    const FactoryResult psdResult = CreateAsset(psdPlan.requests[0], context);
    INFO(psdResult.error);
    REQUIRE(psdResult.ok);
    REQUIRE(psdResult.file.extension() == ".png");
    const auto decoded = DecodeImageFile(psdResult.file, &error);
    REQUIRE(decoded);
    REQUIRE(decoded->width == 32);
    REQUIRE(decoded->height == 16);

    WriteBmp(project.assets / "big.bmp", 1024, 1024);
    ImportScene big;
    REQUIRE(ImageTranslator{}.Translate(project.assets / "big.bmp", big, &error));
    const ImportPlan bigPlan = settings.BuildPlan(big, project.assets);
    REQUIRE(bigPlan.requests.size() == 1);
    const FactoryResult bigResult = CreateAsset(bigPlan.requests[0], project.Context(big, settings));
    INFO(bigResult.error);
    REQUIRE(bigResult.ok);
    const auto scaled = DecodeImageFile(bigResult.file, &error);
    REQUIRE(scaled);
    REQUIRE(scaled->width == 256);
    REQUIRE(scaled->height == 256);
}

TEST_CASE("Asset factories register by asset type id", "[import][factory][registry]") {
    // Built-ins register through the same API plugins use.
    for (const char* id : {"mesh", "skeleton", "skeletal-mesh", "material", "texture", "sound"})
        CHECK(AssetFactories().Find(id) != nullptr);

    bool called = false;
    std::string error;
    RegistrationToken token = AssetFactories().Register(
        "plugin.foo",
        [&called](const AssetRequest& request, const FactoryContext&) {
            called = true;
            FactoryResult result;
            result.ok = true;
            result.file = request.destFile;
            return result;
        },
        "TestPlugin", &error);
    REQUIRE(token.IsActive());
    CHECK_FALSE(AssetFactories().Register("plugin.foo", [](const AssetRequest&, const FactoryContext&) {
                    return FactoryResult{};
                }, "Other", &error).IsActive());
    CHECK(error.find("plugin.foo") != std::string::npos);
    CHECK_FALSE(AssetFactories().Register("", [](const AssetRequest&, const FactoryContext&) { return FactoryResult{}; },
                                          "Other", &error).IsActive());

    ImportScene scene;
    PipelineStack settings;
    AssetPathResolver paths;
    FactoryContext context{scene, settings, nullptr, paths, {}};
    AssetRequest request;
    request.typeId = "plugin.foo";
    request.destFile = "Foo.lfoo";
    const FactoryResult result = CreateAsset(request, context);
    CHECK(called);
    CHECK(result.ok);

    token.Reset();
    CHECK(AssetFactories().Find("plugin.foo") == nullptr);
    CHECK_FALSE(CreateAsset(request, context).ok);
}
