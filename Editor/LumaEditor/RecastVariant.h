#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "RecastInspectorJournal.h"

namespace Luma { class Scene; }

namespace Luma::Editor {

struct RecastVariant {
    std::string sourceScene;  // caller's canonical, project-relative scene key
    std::vector<RecastInspectorEdit> edits;
};

// The format stores only authored property changes, not game state or transient handles.
std::optional<std::string> EncodeRecastVariant(const RecastVariant& variant, std::string& error);
std::optional<RecastVariant> DecodeRecastVariant(std::string_view json, std::string& error);

// Transactional preview. Validates targets, compatibility and baselines on a
// separate scene. Neither source nor output changes on failure. No merge API.
bool BuildRecastPreview(const Scene& source, std::string_view sourceKey,
                        const RecastVariant& variant, Scene& preview, std::string& error);

}  // namespace Luma::Editor
