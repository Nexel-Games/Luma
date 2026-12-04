#pragma once

#include <atomic>
#include <memory>
#include <string>

#include "Luma/API/Context.h"
#include "Luma/API/Handles.h"
#include "Luma/API/Result.h"
#include "Luma/Asset/AssetType.h"

// Asset API — runtime asset resolution over the existing Asset Registry. It
// exposes identity/validity/type/availability and an async resolve backed by
// the Job System. It does not duplicate the registry and does not expose
// unrestricted filesystem modification as a gameplay operation.

namespace Luma::API::AssetApi {

enum class LoadState : u8 { Unloaded, Loading, Ready, Failed };

// A pending asynchronous resolve. The shared state is updated by a job; the
// handle is filled before the state flips to Ready. Safe to poll from any thread.
struct ResourceRequest {
    struct Shared {
        std::atomic<LoadState> state{LoadState::Unloaded};
        AssetHandle asset;
    };
    std::shared_ptr<Shared> data = std::make_shared<Shared>();
    std::string path;

    LoadState State() const { return data ? data->state.load(std::memory_order_acquire)
                                          : LoadState::Unloaded; }
    AssetHandle Asset() const { return data ? data->asset : AssetHandle{}; }
    bool Ready() const { return State() == LoadState::Ready; }
};

// Resolve an asset by its virtual content path ("/Game/Meshes/SM_Rock").
Result<AssetHandle> Resolve(const ApiContext& ctx, const std::string& virtualPath);
// Resolve by content id.
Result<AssetHandle> ResolveById(const ApiContext& ctx, AssetId id);

bool IsValid(const ApiContext& ctx, AssetHandle asset);
Result<AssetType> GetType(const ApiContext& ctx, AssetHandle asset);
bool IsAvailable(const ApiContext& ctx, AssetHandle asset);  // indexed and present on disk
Result<std::string> GetPath(const ApiContext& ctx, AssetHandle asset);

// Synchronous load == resolve against the registry (returns Ready/Failed).
Result<LoadState> Load(const ApiContext& ctx, AssetHandle asset);
// Asynchronous resolve via the Job System (falls back to synchronous when no
// job system is bound). Poll ResourceRequest::State().
Result<ResourceRequest> RequestAsync(ApiContext& ctx, const std::string& virtualPath);

// Whether an asset of `type` can satisfy a slot expecting `expected`.
bool IsCompatible(AssetType expected, AssetType actual);

}  // namespace Luma::API::AssetApi
