#pragma once

#include <string>
#include <vector>

#include "Luma/Scene/AnimationGraph.h"

namespace Luma::AnimationGraphDetail {
using BlendTriangle = CompiledBlendTriangle;
bool BlendLocalPoses(const std::vector<Math::Mat4>& from, const std::vector<Math::Mat4>& to,
                     f32 alpha, std::vector<Math::Mat4>& result, std::string* error);
bool BuildBlendTriangles(const std::vector<CompiledBlendSpaceSample>& samples,
                         std::vector<BlendTriangle>& triangles);
bool ComputeBlendSpaceWeights(const std::vector<CompiledBlendSpaceSample>& samples, u8 dimensions,
                              f32 x, f32 y, std::vector<f32>& weights, std::string* error,
                              const std::vector<BlendTriangle>* preparedTriangles = nullptr);
bool BlendWeightedPoses(const std::vector<std::vector<Math::Mat4>>& poses,
                        const std::vector<f32>& weights, std::vector<Math::Mat4>& result,
                        std::string* error);
}  // namespace Luma::AnimationGraphDetail
