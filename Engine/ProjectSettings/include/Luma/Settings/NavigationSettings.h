#pragma once

#include <string_view>

#include "Luma/Core/Types.h"
#include "Luma/Serialization/SerialValue.h"

// Per-project navigation-mesh settings (Config/Navigation.json, section
// "Project.Navigation"). These are the default agent profile and voxel/build
// parameters a navmesh baker (Recast-style) uses. Units are world metres /
// degrees; a baker reads them when it rasterizes the scene.

namespace Luma::Settings {

inline constexpr std::string_view kNavigationConfigFile = "Navigation.json";
inline constexpr std::string_view kNavigationPageId = "Project.Navigation";

struct NavigationSettings {
    // Default agent the navmesh is built for.
    f32 agentRadius = 0.5f;    // m
    f32 agentHeight = 2.0f;    // m
    f32 agentMaxSlope = 45.0f; // degrees an agent can walk up
    f32 agentMaxClimb = 0.4f;  // m step height an agent can step over

    // Voxelization.
    f32 cellSize = 0.3f;    // m, xz rasterization resolution
    f32 cellHeight = 0.2f;  // m, y rasterization resolution

    // Region / contour simplification.
    f32 minRegionArea = 8.0f;      // m^2; smaller islands are discarded
    f32 mergeRegionArea = 20.0f;   // m^2; regions smaller than this are merged
    f32 maxEdgeLength = 12.0f;     // m; longer contour edges are subdivided
    f32 maxEdgeError = 1.3f;       // voxels; contour simplification error
    f32 detailSampleDistance = 6.0f;   // voxels; detail mesh sampling
    f32 detailSampleMaxError = 1.0f;   // voxels; detail mesh max error
};

void Sanitize(NavigationSettings& s);
SerialValue SaveNavigation(const NavigationSettings& s);
NavigationSettings LoadNavigation(const SerialValue& section);  // Null/missing -> defaults

}  // namespace Luma::Settings
