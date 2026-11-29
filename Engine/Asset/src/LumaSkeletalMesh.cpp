#include "Luma/Asset/LumaSkeletalMesh.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
#include <limits>

#include "Luma/Core/Log.h"
#include "LumaMeshSerializationInternal.h"

namespace Luma {
namespace {

bool Fail(std::string* error, const char* message) {
    if (error != nullptr) {
        *error = message;
    }
    return false;
}

bool IsFinite(const Math::Mat4& matrix) {
    for (f32 value : matrix.m) {
        if (!std::isfinite(value)) {
            return false;
        }
    }
    return true;
}

struct FileHeader {
    char magic[4];
    u32 version;
    u32 flags;
    u32 reserved;
};

static_assert(sizeof(FileHeader) == 16);

bool WriteHeader(std::ofstream& file, const char* magic) {
    FileHeader header{{magic[0], magic[1], magic[2], magic[3]}, 1, 0, 0};
    file.write(reinterpret_cast<const char*>(&header), sizeof(header));
    return file.good();
}

bool ReadHeader(std::ifstream& file, const char* magic) {
    FileHeader header{};
    file.read(reinterpret_cast<char*>(&header), sizeof(header));
    return file.good() && header.version == 1 && header.flags == 0 &&
           std::equal(std::begin(header.magic), std::end(header.magic), magic);
}

bool WriteString(std::ofstream& file, const std::string& value) {
    if (value.size() > std::numeric_limits<u32>::max()) {
        return false;
    }
    const u32 length = static_cast<u32>(value.size());
    file.write(reinterpret_cast<const char*>(&length), sizeof(length));
    if (length > 0) {
        file.write(value.data(), length);
    }
    return file.good();
}

bool ReadString(std::ifstream& file, std::string& value) {
    u32 length = 0;
    file.read(reinterpret_cast<char*>(&length), sizeof(length));
    if (!file.good()) {
        return false;
    }
    value.resize(length);
    if (length > 0) {
        file.read(value.data(), length);
    }
    return file.good();
}

bool WriteMatrix(std::ofstream& file, const Math::Mat4& matrix) {
    file.write(reinterpret_cast<const char*>(matrix.m), sizeof(matrix.m));
    return file.good();
}

bool ReadMatrix(std::ifstream& file, Math::Mat4& matrix) {
    file.read(reinterpret_cast<char*>(matrix.m), sizeof(matrix.m));
    return file.good();
}

}  // namespace

bool LumaSkeletonData::IsValid(std::string* error) const {
    if (error != nullptr) {
        error->clear();
    }
    if (version != 1) {
        return Fail(error, "Unsupported skeleton data version");
    }
    if (joints.empty()) {
        return Fail(error, "Skeleton has no joints");
    }

    for (usize index = 0; index < joints.size(); ++index) {
        const LumaJoint& joint = joints[index];
        if (joint.name.empty()) {
            return Fail(error, "Skeleton contains an unnamed joint");
        }
        if (joint.parentIndex < -1 ||
            (joint.parentIndex >= 0 && static_cast<usize>(joint.parentIndex) >= index)) {
            return Fail(error, "Skeleton joints must be ordered after their parent");
        }
        if (!IsFinite(joint.localBindTransform)) {
            return Fail(error, "Skeleton contains a non-finite bind transform");
        }
    }
    return true;
}

bool LumaSkinBinding::IsValid(const LumaSkeletonData& skeleton, const LumaMeshData& mesh,
                              std::string* error) const {
    if (error != nullptr) {
        error->clear();
    }
    std::string validationError;
    if (!skeleton.IsValid(&validationError)) {
        return Fail(error, validationError.c_str());
    }
    if (!mesh.IsValid()) {
        return Fail(error, "Skinned mesh geometry is invalid");
    }
    if (!skeletonAsset.IsValid()) {
        return Fail(error, "Skin binding has no skeleton asset reference");
    }
    if (inverseBindMatrices.size() != skeleton.joints.size()) {
        return Fail(error, "Inverse-bind matrix count does not match the skeleton");
    }
    for (const Math::Mat4& matrix : inverseBindMatrices) {
        if (!IsFinite(matrix)) {
            return Fail(error, "Skin binding contains a non-finite inverse-bind matrix");
        }
    }
    if (vertexInfluenceRanges.size() != mesh.vertices.size()) {
        return Fail(error, "Skin influence range count does not match the vertex count");
    }

    for (const LumaVertexInfluenceRange& range : vertexInfluenceRanges) {
        if (range.count == 0 || range.offset > influences.size() ||
            range.count > influences.size() - range.offset) {
            return Fail(error, "Vertex has an empty or out-of-range influence list");
        }

        f32 weightSum = 0.0f;
        for (u32 i = 0; i < range.count; ++i) {
            const LumaBoneInfluence& influence = influences[range.offset + i];
            if (influence.jointIndex >= skeleton.joints.size()) {
                return Fail(error, "Skin influence references a missing joint");
            }
            if (!std::isfinite(influence.weight) || influence.weight < 0.0f) {
                return Fail(error, "Skin influence has an invalid weight");
            }
            weightSum += influence.weight;
        }
        if (!std::isfinite(weightSum) || std::fabs(weightSum - 1.0f) > 1.0e-3f) {
            return Fail(error, "Vertex skin weights must sum to one");
        }
    }
    return true;
}

bool LumaSkinnedMeshData::IsValid(const LumaSkeletonData& skeleton, std::string* error) const {
    if (error != nullptr) {
        error->clear();
    }
    if (version != 1) {
        return Fail(error, "Unsupported skinned mesh data version");
    }
    return skin.IsValid(skeleton, mesh, error);
}

namespace LumaSkeletonIO {

bool WriteSkeleton(const std::filesystem::path& outputPath, const LumaSkeletonData& skeleton) {
    std::string error;
    if (!skeleton.IsValid(&error) || skeleton.joints.size() > std::numeric_limits<u32>::max()) {
        LUMA_LOG_ERROR("LumaSkeletonIO", "Invalid skeleton data for '{}': {}",
                       outputPath.string(), error.empty() ? "too many joints" : error);
        return false;
    }

    std::ofstream file(outputPath, std::ios::binary);
    if (!file.is_open()) {
        LUMA_LOG_ERROR("LumaSkeletonIO", "Failed to open file for writing: {}", outputPath.string());
        return false;
    }
    if (!WriteHeader(file, "LSKL") || !WriteString(file, skeleton.name)) {
        return false;
    }

    const u32 jointCount = static_cast<u32>(skeleton.joints.size());
    file.write(reinterpret_cast<const char*>(&jointCount), sizeof(jointCount));
    for (const LumaJoint& joint : skeleton.joints) {
        if (!WriteString(file, joint.name)) {
            return false;
        }
        file.write(reinterpret_cast<const char*>(&joint.parentIndex), sizeof(joint.parentIndex));
        if (!WriteMatrix(file, joint.localBindTransform)) {
            return false;
        }
    }
    if (!file.good()) {
        return false;
    }
    LUMA_LOG_INFO("LumaSkeletonIO", "Wrote skeleton to: {} ({} joints)",
                  outputPath.string(), jointCount);
    return true;
}

std::optional<LumaSkeletonData> ReadSkeleton(const std::filesystem::path& inputPath) {
    std::ifstream file(inputPath, std::ios::binary);
    if (!file.is_open()) {
        LUMA_LOG_ERROR("LumaSkeletonIO", "Failed to open file for reading: {}", inputPath.string());
        return std::nullopt;
    }
    if (!ReadHeader(file, "LSKL")) {
        LUMA_LOG_ERROR("LumaSkeletonIO", "Invalid skeleton file header: {}", inputPath.string());
        return std::nullopt;
    }

    LumaSkeletonData skeleton;
    u32 jointCount = 0;
    if (!ReadString(file, skeleton.name)) {
        return std::nullopt;
    }
    file.read(reinterpret_cast<char*>(&jointCount), sizeof(jointCount));
    if (!file.good()) {
        return std::nullopt;
    }
    skeleton.joints.resize(jointCount);
    for (LumaJoint& joint : skeleton.joints) {
        if (!ReadString(file, joint.name)) {
            return std::nullopt;
        }
        file.read(reinterpret_cast<char*>(&joint.parentIndex), sizeof(joint.parentIndex));
        if (!ReadMatrix(file, joint.localBindTransform)) {
            return std::nullopt;
        }
    }
    std::string error;
    if (!file.good() || !skeleton.IsValid(&error)) {
        LUMA_LOG_ERROR("LumaSkeletonIO", "Invalid skeleton data in '{}': {}",
                       inputPath.string(), error);
        return std::nullopt;
    }
    return skeleton;
}

}  // namespace LumaSkeletonIO

namespace LumaSkinnedMeshIO {

bool WriteSkinnedMesh(const std::filesystem::path& outputPath, const LumaSkinnedMeshData& mesh,
                      const LumaSkeletonData& skeleton) {
    std::string error;
    if (!mesh.IsValid(skeleton, &error) ||
        mesh.skin.inverseBindMatrices.size() > std::numeric_limits<u32>::max() ||
        mesh.skin.vertexInfluenceRanges.size() > std::numeric_limits<u32>::max() ||
        mesh.skin.influences.size() > std::numeric_limits<u32>::max()) {
        LUMA_LOG_ERROR("LumaSkinnedMeshIO", "Invalid skinned mesh data for '{}': {}",
                       outputPath.string(), error.empty() ? "too many skin records" : error);
        return false;
    }

    std::ofstream file(outputPath, std::ios::binary);
    if (!file.is_open()) {
        LUMA_LOG_ERROR("LumaSkinnedMeshIO", "Failed to open file for writing: {}", outputPath.string());
        return false;
    }
    if (!WriteHeader(file, "LSKM") || !LumaMeshIO::Detail::WritePayload(file, mesh.mesh)) {
        return false;
    }

    file.write(reinterpret_cast<const char*>(mesh.skin.skeletonAsset.bytes),
               sizeof(mesh.skin.skeletonAsset.bytes));
    const u32 inverseBindCount = static_cast<u32>(mesh.skin.inverseBindMatrices.size());
    const u32 rangeCount = static_cast<u32>(mesh.skin.vertexInfluenceRanges.size());
    const u32 influenceCount = static_cast<u32>(mesh.skin.influences.size());
    file.write(reinterpret_cast<const char*>(&inverseBindCount), sizeof(inverseBindCount));
    for (const Math::Mat4& matrix : mesh.skin.inverseBindMatrices) {
        if (!WriteMatrix(file, matrix)) {
            return false;
        }
    }
    file.write(reinterpret_cast<const char*>(&rangeCount), sizeof(rangeCount));
    file.write(reinterpret_cast<const char*>(&influenceCount), sizeof(influenceCount));
    for (const LumaVertexInfluenceRange& range : mesh.skin.vertexInfluenceRanges) {
        file.write(reinterpret_cast<const char*>(&range.offset), sizeof(range.offset));
        file.write(reinterpret_cast<const char*>(&range.count), sizeof(range.count));
    }
    for (const LumaBoneInfluence& influence : mesh.skin.influences) {
        file.write(reinterpret_cast<const char*>(&influence.jointIndex), sizeof(influence.jointIndex));
        file.write(reinterpret_cast<const char*>(&influence.weight), sizeof(influence.weight));
    }
    if (!file.good()) {
        return false;
    }
    LUMA_LOG_INFO("LumaSkinnedMeshIO", "Wrote skinned mesh to: {} ({} vertices, {} influences)",
                  outputPath.string(), mesh.mesh.vertices.size(), influenceCount);
    return true;
}

std::optional<LumaSkinnedMeshData> ReadSkinnedMesh(const std::filesystem::path& inputPath,
                                                   std::string* error) {
    if (error != nullptr) {
        error->clear();
    }
    const auto fail = [&](const char* message) -> std::optional<LumaSkinnedMeshData> {
        if (error != nullptr) {
            *error = message;
        }
        LUMA_LOG_ERROR("LumaSkinnedMeshIO", "Failed to read '{}': {}", inputPath.string(), message);
        return std::nullopt;
    };

    std::ifstream file(inputPath, std::ios::binary);
    if (!file.is_open()) {
        return fail("Could not open file");
    }
    if (!ReadHeader(file, "LSKM")) {
        return fail("Invalid skinned mesh file header");
    }

    LumaSkinnedMeshData mesh;
    if (!LumaMeshIO::Detail::ReadPayload(file, mesh.mesh, 1)) {
        return fail("Invalid mesh geometry payload");
    }
    file.read(reinterpret_cast<char*>(mesh.skin.skeletonAsset.bytes),
              sizeof(mesh.skin.skeletonAsset.bytes));

    u32 inverseBindCount = 0, rangeCount = 0, influenceCount = 0;
    file.read(reinterpret_cast<char*>(&inverseBindCount), sizeof(inverseBindCount));
    if (!file.good()) {
        return fail("Truncated inverse-bind data");
    }
    constexpr u32 kMaxSkinRecords = 10'000'000;
    if (inverseBindCount > kMaxSkinRecords) {
        return fail("Inverse-bind matrix count exceeds the supported limit");
    }
    mesh.skin.inverseBindMatrices.resize(inverseBindCount);
    for (Math::Mat4& matrix : mesh.skin.inverseBindMatrices) {
        if (!ReadMatrix(file, matrix)) {
            return fail("Truncated inverse-bind data");
        }
    }
    file.read(reinterpret_cast<char*>(&rangeCount), sizeof(rangeCount));
    file.read(reinterpret_cast<char*>(&influenceCount), sizeof(influenceCount));
    if (!file.good()) {
        return fail("Truncated skin influence data");
    }
    if (rangeCount > kMaxSkinRecords || influenceCount > kMaxSkinRecords) {
        return fail("Skin influence record count exceeds the supported limit");
    }
    mesh.skin.vertexInfluenceRanges.resize(rangeCount);
    mesh.skin.influences.resize(influenceCount);
    for (LumaVertexInfluenceRange& range : mesh.skin.vertexInfluenceRanges) {
        file.read(reinterpret_cast<char*>(&range.offset), sizeof(range.offset));
        file.read(reinterpret_cast<char*>(&range.count), sizeof(range.count));
    }
    for (LumaBoneInfluence& influence : mesh.skin.influences) {
        file.read(reinterpret_cast<char*>(&influence.jointIndex), sizeof(influence.jointIndex));
        file.read(reinterpret_cast<char*>(&influence.weight), sizeof(influence.weight));
    }
    if (!file.good()) {
        return fail("Truncated skin influence data");
    }
    if (!mesh.mesh.IsValid() || !mesh.skin.skeletonAsset.IsValid() ||
        mesh.skin.vertexInfluenceRanges.size() != mesh.mesh.vertices.size()) {
        return fail("Skinned mesh geometry or skeleton reference is invalid");
    }
    for (const Math::Mat4& matrix : mesh.skin.inverseBindMatrices) {
        if (!IsFinite(matrix)) {
            return fail("Skin binding contains a non-finite inverse-bind matrix");
        }
    }
    for (const LumaVertexInfluenceRange& range : mesh.skin.vertexInfluenceRanges) {
        if (range.count == 0 || range.offset > mesh.skin.influences.size() ||
            range.count > mesh.skin.influences.size() - range.offset) {
            return fail("Vertex has an empty or out-of-range influence list");
        }
        f32 weightSum = 0.0f;
        for (u32 i = 0; i < range.count; ++i) {
            const LumaBoneInfluence& influence = mesh.skin.influences[range.offset + i];
            if (influence.jointIndex >= mesh.skin.inverseBindMatrices.size()) {
                return fail("Skin influence references a missing joint");
            }
            if (!std::isfinite(influence.weight) || influence.weight < 0.0f) {
                return fail("Skin influence has an invalid weight");
            }
            weightSum += influence.weight;
        }
        if (!std::isfinite(weightSum) || std::fabs(weightSum - 1.0f) > 1.0e-3f) {
            return fail("Vertex skin weights must sum to one");
        }
    }
    return mesh;
}

std::optional<LumaSkinnedMeshData> ReadSkinnedMesh(const std::filesystem::path& inputPath,
                                                   const LumaSkeletonData& skeleton,
                                                   std::string* error) {
    std::optional<LumaSkinnedMeshData> mesh = ReadSkinnedMesh(inputPath, error);
    if (!mesh) {
        return std::nullopt;
    }
    std::string validationError;
    if (!mesh->IsValid(skeleton, &validationError)) {
        if (error != nullptr) {
            *error = validationError;
        }
        LUMA_LOG_ERROR("LumaSkinnedMeshIO", "Failed to read '{}': {}", inputPath.string(),
                       validationError);
        return std::nullopt;
    }
    return mesh;
}

}  // namespace LumaSkinnedMeshIO

}  // namespace Luma
