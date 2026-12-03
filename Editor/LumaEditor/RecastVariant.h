#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "RecastInspectorJournal.h"

#include "Luma/Scene/Scene.h"

namespace Luma::Editor {

enum class RecastActorEditKind { Add, Remove };

struct RecastActorEdit {
    RecastActorEditKind kind;
    std::string actorId;
    SerialValue components;
};

// Only plain root leaves and known built-in components are supported.
std::optional<RecastActorEdit> CaptureRecastRootActor(const Scene& scene, Entity actor,
                                                    RecastActorEditKind kind);

// Capture only Transform fields changed by an authored gizmo update. Newly
// placed actors carry the edited transform in their existing placement record.
void CaptureRecastGizmoTransform(Entity actor, const AssetId& actorId,
                                 const TransformComponent& before, const TransformComponent& after,
                                 RecastInspectorJournal& journal, std::vector<RecastActorEdit>& actors);

struct RecastVariant {
    std::string sourceScene;  // caller's canonical, project-relative scene key
    std::vector<RecastInspectorEdit> edits;
    std::vector<RecastActorEdit> actors{};
};

// The format stores authored property and root-actor changes, not game state or transient handles.
std::optional<std::string> EncodeRecastVariant(const RecastVariant& variant, std::string& error);
std::optional<RecastVariant> DecodeRecastVariant(std::string_view json, std::string& error);

// Transactional preview. Validates targets, compatibility and baselines on a
// separate scene. Neither source nor output changes on failure. No merge API.
bool BuildRecastPreview(const Scene& source, std::string_view sourceKey,
                        const RecastVariant& variant, Scene& preview, std::string& error);

}  // namespace Luma::Editor
