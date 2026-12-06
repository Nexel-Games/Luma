#pragma once

#include <vector>

#include "Luma/Core/Types.h"
#include "Luma/Math/Math.h"

namespace Luma {

// Splits a frame's volumetric particles into spatially separate volumes
// (renderer-internal; pure CPU, unit-tested).
//
// The volumetric pass voxelises particles into a fixed-resolution cubic grid.
// One grid fitted around every volumetric particle in the scene spreads its
// voxels over the gap between unrelated effects (a campfire and a tornado
// eight metres apart), so each effect gets only a fraction of the resolution.
// Clustering gives every separate group of particles its own grid instead.
//
// Particles are linked when their cells (of `linkDistance`) touch; groups
// whose bounds overlap are merged (overlapping volumes cannot be composited
// back to front correctly), and while there are more than `maxClusters` the
// pair whose merged volume is smallest is merged.

struct VolumeCluster {
    Math::Vec3 boundsMin{0.0f, 0.0f, 0.0f};  // particle extents included
    Math::Vec3 boundsMax{0.0f, 0.0f, 0.0f};
    std::vector<u32> particles;  // indices into the input arrays, ascending
};

// `centers[i]` / `extents[i]` are particle i's centre and half-size.
// Deterministic: the same input yields the same clusters in the same order
// (ordered by their lowest particle index).
std::vector<VolumeCluster> BuildVolumeClusters(const Math::Vec3* centers, const Math::Vec3* extents,
                                               u32 count, u32 maxClusters, f32 linkDistance);

}  // namespace Luma
