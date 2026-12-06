#include <catch2/catch_test_macros.hpp>

#include <filesystem>

#include "Luma/Asset/LumaSkeletalMesh.h"

using namespace Luma;

namespace {

LumaSkinnedMeshData MakeSkinnedMesh(const LumaSkeletonData& skeleton) {
    LumaSkinnedMeshData data;
    data.mesh.vertices.resize(3);
    data.mesh.indices = {0, 1, 2};
    data.mesh.submeshes.push_back({0, 3, 0, 3, "Body", {}});
    data.skin.skeletonAsset = MakeAssetIdFromKey("skeleton");
    data.skin.inverseBindMatrices.resize(skeleton.joints.size(), Math::Mat4::Identity());
    data.skin.vertexInfluenceRanges = {{0, 2}, {2, 1}, {3, 1}};
    data.skin.influences = {{0, 0.5f}, {1, 0.5f}, {1, 1.0f}, {0, 1.0f}};
    return data;
}

LumaSkeletonData MakeSkeleton() {
    LumaSkeletonData skeleton;
    skeleton.name = "Humanoid";
    skeleton.joints = {{"Root", -1, Math::Mat4::Identity()},
                       {"Arm", 0, Math::Mat4::Identity()}};
    return skeleton;
}

}  // namespace

TEST_CASE("Skeleton data validates parent-first hierarchies", "[asset][skeletal]") {
    LumaSkeletonData skeleton = MakeSkeleton();
    CHECK(skeleton.IsValid());

    skeleton.joints[0].parentIndex = 1;
    std::string error;
    CHECK_FALSE(skeleton.IsValid(&error));
    CHECK_FALSE(error.empty());
}

TEST_CASE("Skinned mesh data accepts variable normalized influences", "[asset][skeletal]") {
    const LumaSkeletonData skeleton = MakeSkeleton();
    const LumaSkinnedMeshData mesh = MakeSkinnedMesh(skeleton);
    std::string error;

    CHECK(mesh.IsValid(skeleton, &error));
    CHECK(error.empty());
}

TEST_CASE("Skinned mesh data rejects invalid weights and joint references", "[asset][skeletal]") {
    const LumaSkeletonData skeleton = MakeSkeleton();
    LumaSkinnedMeshData mesh = MakeSkinnedMesh(skeleton);

    mesh.skin.influences[0].weight = 0.25f;
    std::string error;
    CHECK_FALSE(mesh.IsValid(skeleton, &error));
    CHECK(error == "Vertex skin weights must sum to one");

    mesh = MakeSkinnedMesh(skeleton);
    mesh.skin.influences[0].jointIndex = 2;
    CHECK_FALSE(mesh.IsValid(skeleton, &error));
    CHECK(error == "Skin influence references a missing joint");
}

TEST_CASE("Skeleton and skinned mesh files round-trip", "[asset][skeletal][serialization]") {
    const std::filesystem::path folder =
        std::filesystem::temp_directory_path() / "luma-skeletal-io-roundtrip";
    std::filesystem::remove_all(folder);
    std::filesystem::create_directories(folder);

    const LumaSkeletonData skeleton = MakeSkeleton();
    LumaSkinnedMeshData mesh = MakeSkinnedMesh(skeleton);
    mesh.skin.inverseBindMatrices[1].m[12] = 2.5f;
    const std::filesystem::path skeletonFile = folder / "Humanoid.lskeleton";
    const std::filesystem::path meshFile = folder / "Body.lskmesh";

    REQUIRE(LumaSkeletonIO::WriteSkeleton(skeletonFile, skeleton));
    REQUIRE(LumaSkinnedMeshIO::WriteSkinnedMesh(meshFile, mesh, skeleton));

    const auto loadedSkeleton = LumaSkeletonIO::ReadSkeleton(skeletonFile);
    REQUIRE(loadedSkeleton);
    CHECK(loadedSkeleton->name == skeleton.name);
    REQUIRE(loadedSkeleton->joints.size() == skeleton.joints.size());
    CHECK(loadedSkeleton->joints[1].parentIndex == skeleton.joints[1].parentIndex);

    std::string error;
    const auto loadedMesh = LumaSkinnedMeshIO::ReadSkinnedMesh(meshFile, *loadedSkeleton, &error);
    INFO(error);
    REQUIRE(loadedMesh);
    CHECK(loadedMesh->mesh.name == mesh.mesh.name);
    CHECK(loadedMesh->mesh.vertices.size() == mesh.mesh.vertices.size());
    CHECK(loadedMesh->skin.skeletonAsset == mesh.skin.skeletonAsset);
    CHECK(loadedMesh->skin.vertexInfluenceRanges.size() == mesh.skin.vertexInfluenceRanges.size());
    CHECK(loadedMesh->skin.influences.size() == mesh.skin.influences.size());
    CHECK(loadedMesh->skin.inverseBindMatrices[1].m[12] == 2.5f);

    std::filesystem::remove_all(folder);
}
