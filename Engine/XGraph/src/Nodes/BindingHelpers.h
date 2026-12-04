#pragma once

// Shared helpers for XGraph runtime node bindings.
//
// Internal to Engine/XGraph/src/Nodes. Keeps pin-name lookups, execution
// results and the engine's transform/rotation conventions in one place so the
// binding files agree with the rest of Luma (TransformComponent composes
// T * Ry * Rx * Rz * S).

#include <cmath>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "Luma/API/Context.h"
#include "Luma/API/Result.h"
#include "Luma/API/Types.h"
#include "Luma/Math/Math.h"
#include "Luma/Math/MathUtils.h"
#include "Luma/Math/Quat.h"
#include "Luma/XGraph/Core/XGraphRegistry.h"
#include "Luma/XGraph/Runtime/ExecutionContext.h"
#include "Luma/XGraph/Runtime/RuntimeValues.h"

namespace Luma::XGraph::Binding {

using Inputs = std::unordered_map<std::string, RuntimeValue>;
using Outputs = std::unordered_map<std::string, RuntimeValue>;

inline RuntimeValue GetIn(const Inputs& in, std::string_view key, RuntimeValue fallback = {}) {
    auto it = in.find(std::string(key));
    return it != in.end() ? it->second : std::move(fallback);
}

inline NodeExecutionResult Ok(std::string next = "Then") {
    return {true, std::move(next), false, {}};
}

// Reads a node property, tolerating either the declared capitalisation
// ("IncludeScale") or the lowercase form used by the generated catalog.
inline const SerialValue* Prop(const NodeInstance& node, std::string_view name) {
    if (const SerialValue* v = node.GetProperty(std::string(name))) return v;
    std::string lower(name);
    for (char& c : lower) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return node.GetProperty(lower);
}

// Parses a color property written as "(r,g,b,a)", "r,g,b" or "#RRGGBB".
inline API::ColorValue ParseColor(std::string_view text, API::ColorValue fallback = {1, 1, 1, 1}) {
    std::string cleaned;
    for (char c : text) {
        if (c != '(' && c != ')' && c != ' ') cleaned.push_back(c);
    }
    if (cleaned.empty()) return fallback;
    if (cleaned[0] == '#') {
        if (cleaned.size() < 7) return fallback;
        auto hex = [](char c) -> int {
            if (c >= '0' && c <= '9') return c - '0';
            if (c >= 'a' && c <= 'f') return c - 'a' + 10;
            if (c >= 'A' && c <= 'F') return c - 'A' + 10;
            return -1;
        };
        API::ColorValue out = fallback;
        const int r = hex(cleaned[1]) * 16 + hex(cleaned[2]);
        const int g = hex(cleaned[3]) * 16 + hex(cleaned[4]);
        const int b = hex(cleaned[5]) * 16 + hex(cleaned[6]);
        if (r < 0 || g < 0 || b < 0) return fallback;
        out.r = static_cast<f32>(r) / 255.0f;
        out.g = static_cast<f32>(g) / 255.0f;
        out.b = static_cast<f32>(b) / 255.0f;
        return out;
    }
    std::vector<f32> parts;
    usize start = 0;
    while (start <= cleaned.size() && parts.size() < 4) {
        const usize comma = cleaned.find(',', start);
        const std::string piece = cleaned.substr(
            start, comma == std::string::npos ? std::string::npos : comma - start);
        if (piece.empty()) break;
        try {
            parts.push_back(static_cast<f32>(std::stod(piece)));
        } catch (...) {
            return fallback;
        }
        if (comma == std::string::npos) break;
        start = comma + 1;
    }
    if (parts.size() < 3) return fallback;
    return {parts[0], parts[1], parts[2], parts.size() > 3 ? parts[3] : 1.0f};
}

// Fails the node when the graph is running without an execution context.
inline NodeExecutionResult RequireApi(ExecutionContext& ctx, const NodeInstance& node,
                                      std::string_view what) {
    if (ctx.Api() != nullptr) return {true, {}, false, {}};
    return ctx.Fail(node, std::string(what) + " requires an active Scene / ApiContext.",
                    "XG_NO_SCENE");
}

// --- Rotations ---------------------------------------------------------------
// Luma stores authored rotation as Euler degrees applied Ry * Rx * Rz.

inline Math::Quat EulerToQuat(const Math::Vec3& eulerDegrees) {
    using namespace Math;
    const f32 k = kPi / 180.0f;
    Quat qx = Quat::FromAxisAngle({1.0f, 0.0f, 0.0f}, eulerDegrees.x * k);
    Quat qy = Quat::FromAxisAngle({0.0f, 1.0f, 0.0f}, eulerDegrees.y * k);
    Quat qz = Quat::FromAxisAngle({0.0f, 0.0f, 1.0f}, eulerDegrees.z * k);
    return Normalize(qy * qx * qz);
}

inline Math::Vec3 QuatToEuler(const Math::Quat& q) {
    using namespace Math;
    const f32 k = 180.0f / kPi;
    Mat4 r = Normalize(q).ToMat4();
    // Column-major storage: element (row, col) lives at m[col * 4 + row].
    const f32 m00 = r.m[0], m10 = r.m[1], m20 = r.m[2];
    const f32 m01 = r.m[4], m11 = r.m[5], m21 = r.m[6];
    const f32 m02 = r.m[8], m12 = r.m[9], m22 = r.m[10];

    // R = Ry(y) * Rx(x) * Rz(z)  ->  sin(x) = -R12.
    f32 sinX = std::clamp(-m12, -1.0f, 1.0f);
    f32 cosX = std::sqrt(std::max(0.0f, 1.0f - sinX * sinX));
    f32 x = std::asin(sinX);
    f32 y = 0.0f;
    f32 z = 0.0f;
    if (cosX > 1e-4f) {
        y = std::atan2(m02, m22);
        z = std::atan2(m10, m11);
    } else {
        // Gimbal lock: fold the Z rotation into Y.
        z = 0.0f;
        y = std::atan2(m01 * (sinX >= 0.0f ? 1.0f : -1.0f), m00);
    }
    (void)m20;
    (void)m21;
    return {x * k, y * k, z * k};
}

// --- Transforms --------------------------------------------------------------

inline Math::Mat4 TransformToMatrix(const API::TransformValue& t) {
    using namespace Math;
    return Translate(t.position) * EulerToQuat(t.eulerDegrees).ToMat4() *
           Scale(t.scale);
}

inline API::TransformValue MatrixToTransform(const Math::Mat4& mat) {
    using namespace Math;
    API::TransformValue out;
    out.position = {mat.m[12], mat.m[13], mat.m[14]};

    Vec3 cx{mat.m[0], mat.m[1], mat.m[2]};
    Vec3 cy{mat.m[4], mat.m[5], mat.m[6]};
    Vec3 cz{mat.m[8], mat.m[9], mat.m[10]};
    f32 sx = Length(cx);
    f32 sy = Length(cy);
    f32 sz = Length(cz);

    // A negative determinant means the basis is mirrored; keep it in X.
    const f32 det =
        mat.m[0] * (mat.m[5] * mat.m[10] - mat.m[6] * mat.m[9]) -
        mat.m[4] * (mat.m[1] * mat.m[10] - mat.m[2] * mat.m[9]) +
        mat.m[8] * (mat.m[1] * mat.m[6] - mat.m[2] * mat.m[5]);
    if (det < 0.0f) sx = -sx;

    out.scale = {sx, sy, sz};

    const f32 invX = std::abs(sx) > 1e-8f ? 1.0f / sx : 0.0f;
    const f32 invY = std::abs(sy) > 1e-8f ? 1.0f / sy : 0.0f;
    const f32 invZ = std::abs(sz) > 1e-8f ? 1.0f / sz : 0.0f;

    Mat4 rot = Mat4::Identity();
    rot.m[0] = mat.m[0] * invX;
    rot.m[1] = mat.m[1] * invX;
    rot.m[2] = mat.m[2] * invX;
    rot.m[4] = mat.m[4] * invY;
    rot.m[5] = mat.m[5] * invY;
    rot.m[6] = mat.m[6] * invY;
    rot.m[8] = mat.m[8] * invZ;
    rot.m[9] = mat.m[9] * invZ;
    rot.m[10] = mat.m[10] * invZ;

    // Rotation matrix -> quaternion (Shepperd's method, branch on the trace).
    const f32 trace = rot.m[0] + rot.m[5] + rot.m[10];
    Quat q;
    if (trace > 0.0f) {
        f32 s = std::sqrt(trace + 1.0f) * 2.0f;
        q.w = 0.25f * s;
        q.x = (rot.m[6] - rot.m[9]) / s;
        q.y = (rot.m[8] - rot.m[2]) / s;
        q.z = (rot.m[1] - rot.m[4]) / s;
    } else if (rot.m[0] > rot.m[5] && rot.m[0] > rot.m[10]) {
        f32 s = std::sqrt(1.0f + rot.m[0] - rot.m[5] - rot.m[10]) * 2.0f;
        q.w = (rot.m[6] - rot.m[9]) / s;
        q.x = 0.25f * s;
        q.y = (rot.m[4] + rot.m[1]) / s;
        q.z = (rot.m[8] + rot.m[2]) / s;
    } else if (rot.m[5] > rot.m[10]) {
        f32 s = std::sqrt(1.0f + rot.m[5] - rot.m[0] - rot.m[10]) * 2.0f;
        q.w = (rot.m[8] - rot.m[2]) / s;
        q.x = (rot.m[4] + rot.m[1]) / s;
        q.y = 0.25f * s;
        q.z = (rot.m[6] + rot.m[9]) / s;
    } else {
        f32 s = std::sqrt(1.0f + rot.m[10] - rot.m[0] - rot.m[5]) * 2.0f;
        q.w = (rot.m[1] - rot.m[4]) / s;
        q.x = (rot.m[8] + rot.m[2]) / s;
        q.y = (rot.m[6] + rot.m[9]) / s;
        q.z = 0.25f * s;
    }
    out.eulerDegrees = QuatToEuler(q);
    return out;
}

}  // namespace Luma::XGraph::Binding
