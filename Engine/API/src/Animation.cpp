#include "Luma/API/Animation.h"

#include "Luma/Asset/AssetRegistry.h"
#include "Luma/Asset/LumaAnimation.h"
#include "Luma/Scene/Components.h"
#include "Luma/Scene/Scene.h"

namespace Luma::API::AnimationApi {
namespace {

VoidResult RequireWrite(ApiContext& ctx) {
    if (VoidResult p = ctx.RequirePermission(Permission::WriteComponents); !p) return p;
    return ctx.RequireOwnerThread();
}

}  // namespace

#define API_GET_PLAYER(result_t)                                                           \
    const Entity e_ = ctx.Resolve(e);                                                        \
    if (e_ == kNullEntity) return result_t::Fail(Status::InvalidEntity, "Entity does not resolve"); \
    const auto* pc = ctx.GetScene().Registry().try_get<AnimationPlayerComponent>(e_);        \
    if (pc == nullptr) return result_t::Fail(Status::InvalidComponent, "No AnimationPlayerComponent");

#define API_EDIT_PLAYER                                                                      \
    if (VoidResult w_ = RequireWrite(ctx); !w_) return w_;                                   \
    const Entity e_ = ctx.Resolve(e);                                                          \
    if (e_ == kNullEntity) return VoidResult::Fail(Status::InvalidEntity, "Entity does not resolve"); \
    auto* pc = ctx.GetScene().Registry().try_get<AnimationPlayerComponent>(e_);               \
    if (pc == nullptr) return VoidResult::Fail(Status::InvalidComponent, "No AnimationPlayerComponent");

VoidResult Play(ApiContext& ctx, EntityHandle e, const std::string& clip) {
    API_EDIT_PLAYER
    pc->clip = clip;
    pc->playing = true;
    pc->timeSeconds = 0.0;
    return {};
}

VoidResult Stop(ApiContext& ctx, EntityHandle e) {
    API_EDIT_PLAYER
    pc->playing = false;
    pc->timeSeconds = 0.0;
    return {};
}

VoidResult Pause(ApiContext& ctx, EntityHandle e) {
    API_EDIT_PLAYER
    pc->playing = false;
    return {};
}

VoidResult Resume(ApiContext& ctx, EntityHandle e) {
    API_EDIT_PLAYER
    pc->playing = true;
    return {};
}

VoidResult SetSpeed(ApiContext& ctx, EntityHandle e, f32 speed) {
    API_EDIT_PLAYER
    pc->speed = speed;
    return {};
}

Result<f32> GetSpeed(const ApiContext& ctx, EntityHandle e) {
    API_GET_PLAYER(Result<f32>)
    return pc->speed;
}

VoidResult SetTime(ApiContext& ctx, EntityHandle e, f64 seconds) {
    if (seconds < 0.0) return VoidResult::Fail(Status::InvalidParameter, "Negative time");
    API_EDIT_PLAYER
    pc->timeSeconds = seconds;
    return {};
}

Result<f64> GetTime(const ApiContext& ctx, EntityHandle e) {
    API_GET_PLAYER(Result<f64>)
    return pc->timeSeconds;
}

VoidResult SetLooping(ApiContext& ctx, EntityHandle e, bool looping) {
    API_EDIT_PLAYER
    pc->looping = looping;
    return {};
}

Result<bool> IsLooping(const ApiContext& ctx, EntityHandle e) {
    API_GET_PLAYER(Result<bool>)
    return pc->looping;
}

Result<PlayState> GetState(const ApiContext& ctx, EntityHandle e) {
    API_GET_PLAYER(Result<PlayState>)
    if (pc->playing) return PlayState::Playing;
    return pc->timeSeconds > 0.0 ? PlayState::Paused : PlayState::Stopped;
}

Result<std::string> GetClip(const ApiContext& ctx, EntityHandle e) {
    API_GET_PLAYER(Result<std::string>)
    return pc->clip;
}

Result<f64> GetDuration(const ApiContext& ctx, EntityHandle e) {
    API_GET_PLAYER(Result<f64>)
    if (pc->clip.empty()) return Result<f64>::Fail(Status::InvalidOperation, "No clip assigned");
    AssetRegistry* registry = ctx.Assets();
    if (registry == nullptr) {
        return Result<f64>::Fail(Status::MissingDependency, "Clip duration needs an asset registry");
    }
    const AssetData* a = nullptr;
    for (const AssetData* candidate : registry->FilterByType(AssetType::AnimationClip)) {
        if (candidate == nullptr) continue;
        if (registry->DisplayPathFor(candidate->packagePath) == pc->clip ||
            candidate->packagePath.string() == pc->clip || candidate->assetName == pc->clip) {
            a = candidate;
            break;
        }
    }
    if (a == nullptr) return Result<f64>::Fail(Status::NotFound, "Clip asset not found");
    std::string error;
    std::optional<LumaAnimationClipData> clip = LumaAnimationIO::ReadAnimation(a->packagePath, &error);
    if (!clip) return Result<f64>::Fail(Status::InvalidAsset, "Failed to read clip: " + error);
    return clip->durationSeconds;
}

VoidResult SetBlueprint(ApiContext& ctx, EntityHandle e, const std::string& blueprintPath) {
    if (VoidResult w = RequireWrite(ctx); !w) return w;
    const Entity entity = ctx.Resolve(e);
    if (entity == kNullEntity) return VoidResult::Fail(Status::InvalidEntity, "Entity does not resolve");
    auto& reg = ctx.GetScene().Registry();
    auto& bp = reg.get_or_emplace<AnimationBlueprintComponent>(entity);
    bp.blueprint = blueprintPath;
    return {};
}

Result<std::string> GetBlueprint(const ApiContext& ctx, EntityHandle e) {
    const Entity entity = ctx.Resolve(e);
    if (entity == kNullEntity) return Result<std::string>::Fail(Status::InvalidEntity, "Entity does not resolve");
    const auto* bp = ctx.GetScene().Registry().try_get<AnimationBlueprintComponent>(entity);
    if (bp == nullptr) return Result<std::string>::Fail(Status::InvalidComponent, "No AnimationBlueprintComponent");
    return bp->blueprint;
}

VoidResult SetBlueprintSpeed(ApiContext& ctx, EntityHandle e, f32 speed) {
    if (VoidResult w = RequireWrite(ctx); !w) return w;
    const Entity entity = ctx.Resolve(e);
    if (entity == kNullEntity) return VoidResult::Fail(Status::InvalidEntity, "Entity does not resolve");
    auto* bp = ctx.GetScene().Registry().try_get<AnimationBlueprintComponent>(entity);
    if (bp == nullptr) return VoidResult::Fail(Status::InvalidComponent, "No AnimationBlueprintComponent");
    bp->speed = speed;
    return {};
}

}  // namespace Luma::API::AnimationApi
