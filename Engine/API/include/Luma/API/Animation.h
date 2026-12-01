#pragma once

#include <string>

#include "Luma/API/Context.h"
#include "Luma/API/Handles.h"
#include "Luma/API/Result.h"

// Animation API — drives the real AnimationPlayerComponent / AnimationBlueprint
// playback state on a skeletal actor. It controls playback and reports the
// actual state the runtime holds; it introduces no new animation algorithms and
// never returns fabricated state.

namespace Luma::API::AnimationApi {

enum class PlayState : u8 { Stopped, Playing, Paused };

// Playback control (operates on AnimationPlayerComponent).
VoidResult Play(ApiContext& ctx, EntityHandle e, const std::string& clip);
VoidResult Stop(ApiContext& ctx, EntityHandle e);
VoidResult Pause(ApiContext& ctx, EntityHandle e);
VoidResult Resume(ApiContext& ctx, EntityHandle e);

VoidResult SetSpeed(ApiContext& ctx, EntityHandle e, f32 speed);
Result<f32> GetSpeed(const ApiContext& ctx, EntityHandle e);
VoidResult SetTime(ApiContext& ctx, EntityHandle e, f64 seconds);
Result<f64> GetTime(const ApiContext& ctx, EntityHandle e);
VoidResult SetLooping(ApiContext& ctx, EntityHandle e, bool looping);
Result<bool> IsLooping(const ApiContext& ctx, EntityHandle e);
Result<PlayState> GetState(const ApiContext& ctx, EntityHandle e);
Result<std::string> GetClip(const ApiContext& ctx, EntityHandle e);

// Clip duration, read from the referenced AnimationClip asset (requires a bound
// asset registry to resolve the clip file).
Result<f64> GetDuration(const ApiContext& ctx, EntityHandle e);

// Animation Blueprint assignment + parameters (AnimationBlueprintComponent).
VoidResult SetBlueprint(ApiContext& ctx, EntityHandle e, const std::string& blueprintPath);
Result<std::string> GetBlueprint(const ApiContext& ctx, EntityHandle e);
VoidResult SetBlueprintSpeed(ApiContext& ctx, EntityHandle e, f32 speed);

}  // namespace Luma::API::AnimationApi
