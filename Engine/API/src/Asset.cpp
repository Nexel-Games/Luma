#include "Luma/API/Asset.h"

#include "Luma/Asset/AssetRegistry.h"
#include "Luma/Jobs/JobSystem.h"

namespace Luma::API::AssetApi {
namespace {

// Resolve a virtual/display path to an indexed asset (read-only registry access).
const AssetData* ResolvePath(const AssetRegistry& registry, const std::string& path) {
    for (const AssetData* a : registry.All()) {
        if (a == nullptr || a->IsFolder()) continue;
        if (registry.DisplayPathFor(a->packagePath) == path || a->packagePath.string() == path ||
            a->assetName == path) {
            return a;
        }
    }
    return nullptr;
}

}  // namespace

Result<AssetHandle> Resolve(const ApiContext& ctx, const std::string& virtualPath) {
    AssetRegistry* registry = ctx.Assets();
    if (registry == nullptr) {
        return Result<AssetHandle>::Fail(Status::MissingDependency, "No asset registry bound");
    }
    const AssetData* a = ResolvePath(*registry, virtualPath);
    if (a == nullptr) {
        return Result<AssetHandle>::Fail(Status::NotFound, "No asset at '" + virtualPath + "'");
    }
    return AssetHandle{a->id};
}

Result<AssetHandle> ResolveById(const ApiContext& ctx, AssetId id) {
    AssetRegistry* registry = ctx.Assets();
    if (registry == nullptr) {
        return Result<AssetHandle>::Fail(Status::MissingDependency, "No asset registry bound");
    }
    if (registry->Lookup(id) == nullptr) {
        return Result<AssetHandle>::Fail(Status::InvalidAsset, "No asset with that id");
    }
    return AssetHandle{id};
}

bool IsValid(const ApiContext& ctx, AssetHandle asset) {
    AssetRegistry* registry = ctx.Assets();
    return registry != nullptr && asset.id.IsValid() && registry->Lookup(asset.id) != nullptr;
}

Result<AssetType> GetType(const ApiContext& ctx, AssetHandle asset) {
    AssetRegistry* registry = ctx.Assets();
    if (registry == nullptr) {
        return Result<AssetType>::Fail(Status::MissingDependency, "No asset registry bound");
    }
    const AssetData* a = registry->Lookup(asset.id);
    if (a == nullptr) return Result<AssetType>::Fail(Status::InvalidAsset, "Unknown asset");
    return a->type;
}

bool IsAvailable(const ApiContext& ctx, AssetHandle asset) {
    AssetRegistry* registry = ctx.Assets();
    if (registry == nullptr) return false;
    const AssetData* a = registry->Lookup(asset.id);
    if (a == nullptr) return false;
    std::error_code ec;
    return std::filesystem::exists(a->packagePath, ec);
}

Result<std::string> GetPath(const ApiContext& ctx, AssetHandle asset) {
    AssetRegistry* registry = ctx.Assets();
    if (registry == nullptr) {
        return Result<std::string>::Fail(Status::MissingDependency, "No asset registry bound");
    }
    const AssetData* a = registry->Lookup(asset.id);
    if (a == nullptr) return Result<std::string>::Fail(Status::InvalidAsset, "Unknown asset");
    return registry->DisplayPathFor(a->packagePath);
}

Result<LoadState> Load(const ApiContext& ctx, AssetHandle asset) {
    if (!asset.id.IsValid()) return Result<LoadState>::Fail(Status::InvalidAsset, "Null asset");
    return IsValid(ctx, asset) ? LoadState::Ready : LoadState::Failed;
}

Result<ResourceRequest> RequestAsync(ApiContext& ctx, const std::string& virtualPath) {
    AssetRegistry* registry = ctx.Assets();
    if (registry == nullptr) {
        return Result<ResourceRequest>::Fail(Status::MissingDependency, "No asset registry bound");
    }
    ResourceRequest request;
    request.path = virtualPath;
    auto shared = request.data;

    auto resolve = [registry, virtualPath, shared] {
        shared->state.store(LoadState::Loading, std::memory_order_release);
        const AssetData* a = ResolvePath(*registry, virtualPath);
        if (a != nullptr) {
            shared->asset = AssetHandle{a->id};
            shared->state.store(LoadState::Ready, std::memory_order_release);
        } else {
            shared->state.store(LoadState::Failed, std::memory_order_release);
        }
    };

    if (Jobs::JobSystem* jobs = ctx.Jobs()) {
        jobs->Schedule(Jobs::JobDesc{"API.Asset.RequestAsync", Jobs::Priority::Normal, {}, false},
                       resolve);
    } else {
        resolve();  // no job system: resolve synchronously (still a valid request)
    }
    return request;
}

bool IsCompatible(AssetType expected, AssetType actual) {
    if (expected == actual) return true;
    // A material instance can satisfy a material slot.
    if (expected == AssetType::Material && actual == AssetType::MaterialInstance) return true;
    // A skeletal mesh can satisfy a mesh slot.
    if (expected == AssetType::Mesh && actual == AssetType::SkeletalMesh) return true;
    return false;
}

}  // namespace Luma::API::AssetApi
