#include "AnimationGraphInternal.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <map>
#include <numeric>

#include "Luma/Math/Transform.h"

namespace Luma::AnimationGraphDetail {
bool BlendLocalPoses(const std::vector<Math::Mat4>& from, const std::vector<Math::Mat4>& to,
                     f32 alpha, std::vector<Math::Mat4>& result, std::string* error) {
    if (from.size() != to.size()) {
        if (error) *error = "Transition poses have different joint counts";
        return false;
    }
    result.resize(from.size());
    alpha = std::clamp(alpha, 0.0f, 1.0f);
    for (usize i = 0; i < from.size(); ++i) {
        Math::Vec3 fromTranslation, fromScale, toTranslation, toScale;
        Math::Quat fromRotation, toRotation;
        if (!Math::DecomposeTRS(from[i], fromTranslation, fromRotation, fromScale) ||
            !Math::DecomposeTRS(to[i], toTranslation, toRotation, toScale)) {
            if (error) *error = "Transition pose contains a transform that cannot be decomposed";
            return false;
        }
        result[i] = Math::ComposeTRS(fromTranslation + (toTranslation - fromTranslation) * alpha,
                                     Math::Slerp(fromRotation, toRotation, alpha),
                                     fromScale + (toScale - fromScale) * alpha);
    }
    return true;
}

using BlendPoint = Math::Vec2;
using BlendTriangle = CompiledBlendTriangle;

f64 Cross2(BlendPoint a, BlendPoint b, BlendPoint c) {
    return static_cast<f64>(b.x - a.x) * (c.y - a.y) -
           static_cast<f64>(b.y - a.y) * (c.x - a.x);
}

bool TriangleWeights(BlendPoint a, BlendPoint b, BlendPoint c, BlendPoint point,
                     std::array<f64, 3>& weights) {
    const f64 area = Cross2(a, b, c);
    if (std::abs(area) < 1e-9) return false;
    weights[0] = Cross2(point, b, c) / area;
    weights[1] = Cross2(a, point, c) / area;
    weights[2] = 1.0 - weights[0] - weights[1];
    return true;
}

bool CircumcircleContains(BlendPoint a, BlendPoint b, BlendPoint c, BlendPoint p) {
    const f64 ax = static_cast<f64>(a.x) - p.x;
    const f64 ay = static_cast<f64>(a.y) - p.y;
    const f64 bx = static_cast<f64>(b.x) - p.x;
    const f64 by = static_cast<f64>(b.y) - p.y;
    const f64 cx = static_cast<f64>(c.x) - p.x;
    const f64 cy = static_cast<f64>(c.y) - p.y;
    const f64 determinant = (ax * ax + ay * ay) * (bx * cy - cx * by) -
                            (bx * bx + by * by) * (ax * cy - cx * ay) +
                            (cx * cx + cy * cy) * (ax * by - bx * ay);
    return Cross2(a, b, c) >= 0.0 ? determinant >= -1e-8 : determinant <= 1e-8;
}

bool BuildBlendTriangles(const std::vector<CompiledBlendSpaceSample>& samples,
                         std::vector<BlendTriangle>& triangles) {
    triangles.clear();
    const usize count = samples.size();
    std::vector<BlendPoint> points;
    points.reserve(count + 3);
    f32 minX = samples.front().x, maxX = minX, minY = samples.front().y, maxY = minY;
    for (const auto& sample : samples) {
        points.push_back({sample.x, sample.y});
        minX = std::min(minX, sample.x); maxX = std::max(maxX, sample.x);
        minY = std::min(minY, sample.y); maxY = std::max(maxY, sample.y);
    }
    const f32 span = std::max({maxX - minX, maxY - minY, 1.0f});
    const f32 centerX = (minX + maxX) * 0.5f, centerY = (minY + maxY) * 0.5f;
    points.push_back({centerX - 32.0f * span, centerY - 16.0f * span});
    points.push_back({centerX + 32.0f * span, centerY - 16.0f * span});
    points.push_back({centerX, centerY + 32.0f * span});
    std::vector<BlendTriangle> working{{count, count + 1, count + 2}};
    for (usize pointIndex = 0; pointIndex < count; ++pointIndex) {
        std::vector<bool> bad(working.size(), false);
        std::map<std::pair<usize, usize>, u32> boundary;
        for (usize triangleIndex = 0; triangleIndex < working.size(); ++triangleIndex) {
            const auto& triangle = working[triangleIndex];
            if (!CircumcircleContains(points[triangle.a], points[triangle.b], points[triangle.c], points[pointIndex])) continue;
            bad[triangleIndex] = true;
            for (const auto edge : {std::pair{triangle.a, triangle.b}, std::pair{triangle.b, triangle.c},
                                    std::pair{triangle.c, triangle.a}})
                ++boundary[{std::min(edge.first, edge.second), std::max(edge.first, edge.second)}];
        }
        std::vector<BlendTriangle> retained;
        retained.reserve(working.size() + boundary.size());
        for (usize i = 0; i < working.size(); ++i) if (!bad[i]) retained.push_back(working[i]);
        for (const auto& [edge, uses] : boundary) {
            if (uses != 1 || std::abs(Cross2(points[edge.first], points[edge.second], points[pointIndex])) < 1e-8)
                continue;
            BlendTriangle triangle{edge.first, edge.second, pointIndex};
            if (Cross2(points[triangle.a], points[triangle.b], points[triangle.c]) < 0.0)
                std::swap(triangle.a, triangle.b);
            retained.push_back(triangle);
        }
        working = std::move(retained);
    }
    for (const auto& triangle : working)
        if (triangle.a < count && triangle.b < count && triangle.c < count) triangles.push_back(triangle);
    return !triangles.empty();
}

bool ComputeBlendSpaceWeights(const std::vector<CompiledBlendSpaceSample>& samples,
                              u8 dimensions, f32 x, f32 y, std::vector<f32>& weights,
                              std::string* error,
                              const std::vector<BlendTriangle>* preparedTriangles) {
    if (samples.empty() || (dimensions != 1 && dimensions != 2) ||
        !std::isfinite(x) || !std::isfinite(y)) {
        if (error) *error = "Blend Space has invalid samples or coordinates";
        return false;
    }
    weights.assign(samples.size(), 0.0f);
    if (dimensions == 1) {
        std::vector<usize> order(samples.size());
        std::iota(order.begin(), order.end(), 0);
        std::sort(order.begin(), order.end(), [&](usize a, usize b) { return samples[a].x < samples[b].x; });
        if (x <= samples[order.front()].x) { weights[order.front()] = 1.0f; return true; }
        if (x >= samples[order.back()].x) { weights[order.back()] = 1.0f; return true; }
        for (usize i = 1; i < order.size(); ++i) {
            const usize left = order[i - 1], right = order[i];
            if (x > samples[right].x) continue;
            const f32 span = samples[right].x - samples[left].x;
            if (span <= 1e-6f) { if (error) *error = "Blend Space 1D sample coordinates must be unique"; return false; }
            const f32 alpha = std::clamp((x - samples[left].x) / span, 0.0f, 1.0f);
            weights[left] = 1.0f - alpha;
            weights[right] = alpha;
            return true;
        }
        return true;
    }

    std::vector<BlendTriangle> generatedTriangles;
    const std::vector<BlendTriangle>& triangles = preparedTriangles ? *preparedTriangles : generatedTriangles;
    if (!preparedTriangles && !BuildBlendTriangles(samples, generatedTriangles)) {
        if (error) *error = "Blend Space 2D samples must contain a non-degenerate triangle";
        return false;
    }
    const BlendPoint point{x, y};
    for (const BlendTriangle& triangle : triangles) {
        std::array<f64, 3> barycentric{};
        if (!TriangleWeights({samples[triangle.a].x, samples[triangle.a].y},
                             {samples[triangle.b].x, samples[triangle.b].y},
                             {samples[triangle.c].x, samples[triangle.c].y}, point, barycentric)) continue;
        if (barycentric[0] >= -1e-6 && barycentric[1] >= -1e-6 && barycentric[2] >= -1e-6) {
            weights[triangle.a] = static_cast<f32>(std::max(0.0, barycentric[0]));
            weights[triangle.b] = static_cast<f32>(std::max(0.0, barycentric[1]));
            weights[triangle.c] = static_cast<f32>(std::max(0.0, barycentric[2]));
            const f32 sum = weights[triangle.a] + weights[triangle.b] + weights[triangle.c];
            for (f32& weight : weights) weight /= sum;
            return true;
        }
    }

    std::map<std::pair<usize, usize>, u32> edgeUse;
    for (const BlendTriangle& triangle : triangles) {
        for (const auto edge : {std::pair{triangle.a, triangle.b}, std::pair{triangle.b, triangle.c},
                                std::pair{triangle.c, triangle.a}}) {
            ++edgeUse[{std::min(edge.first, edge.second), std::max(edge.first, edge.second)}];
        }
    }
    f64 nearestDistance = std::numeric_limits<f64>::max();
    usize nearestA = 0, nearestB = 0;
    f32 nearestT = 0.0f;
    for (const auto& [edge, useCount] : edgeUse) {
        if (useCount != 1) continue;
        const BlendPoint a{samples[edge.first].x, samples[edge.first].y};
        const BlendPoint b{samples[edge.second].x, samples[edge.second].y};
        const f64 dx = static_cast<f64>(b.x) - a.x, dy = static_cast<f64>(b.y) - a.y;
        const f64 lengthSquared = dx * dx + dy * dy;
        const f32 t = lengthSquared > 0.0
                          ? static_cast<f32>(std::clamp(((x - a.x) * dx + (y - a.y) * dy) / lengthSquared,
                                                        0.0, 1.0))
                          : 0.0f;
        const f64 px = a.x + dx * t, py = a.y + dy * t;
        const f64 distance = (x - px) * (x - px) + (y - py) * (y - py);
        if (distance < nearestDistance) { nearestDistance = distance; nearestA = edge.first; nearestB = edge.second; nearestT = t; }
    }
    weights[nearestA] = 1.0f - nearestT;
    weights[nearestB] = nearestT;
    return true;
}

bool BlendWeightedPoses(const std::vector<std::vector<Math::Mat4>>& poses,
                        const std::vector<f32>& weights, std::vector<Math::Mat4>& result,
                        std::string* error) {
    if (poses.empty() || poses.size() != weights.size()) {
        if (error) *error = "Blend Space pose and weight counts do not match";
        return false;
    }
    usize jointCount = 0;
    for (usize i = 0; i < poses.size(); ++i)
        if (weights[i] > 0.0f) { jointCount = poses[i].size(); break; }
    if (jointCount == 0) {
        if (error) *error = "Blend Space produced no active animation samples";
        return false;
    }
    for (usize i = 0; i < poses.size(); ++i) if (weights[i] > 0.0f && poses[i].size() != jointCount) {
        if (error) *error = "Blend Space samples produced different joint counts";
        return false;
    }
    result.resize(jointCount);
    for (usize joint = 0; joint < jointCount; ++joint) {
        Math::Vec3 translation{}, scale{};
        Math::Quat rotation{};
        bool hasRotation = false;
        f32 accumulated = 0.0f;
        for (usize sample = 0; sample < poses.size(); ++sample) {
            const f32 weight = weights[sample];
            if (weight <= 0.0f) continue;
            Math::Vec3 sampleTranslation, sampleScale;
            Math::Quat sampleRotation;
            if (!Math::DecomposeTRS(poses[sample][joint], sampleTranslation, sampleRotation, sampleScale)) {
                if (error) *error = "Blend Space sample pose contains a non-decomposable transform";
                return false;
            }
            translation = translation + sampleTranslation * weight;
            scale = scale + sampleScale * weight;
            if (!hasRotation) { rotation = sampleRotation; accumulated = weight; hasRotation = true; }
            else {
                const f32 blend = weight / (accumulated + weight);
                rotation = Math::Slerp(rotation, sampleRotation, blend);
                accumulated += weight;
            }
        }
        result[joint] = Math::ComposeTRS(translation, rotation, scale);
    }
    return true;
}

}  // namespace Luma::AnimationGraphDetail
