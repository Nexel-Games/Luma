// Copyright (c) 2026 Brickstar Games. All rights reserved.
#include "Luma/Rig/Retarget.h"

#include <cmath>
#include <set>
#include <unordered_map>
#include <vector>

#include "Luma/Math/Quat.h"
#include "Luma/Math/Transform.h"

namespace Luma::Rig {
namespace {

// Unit-quaternion inverse is the conjugate.
Math::Quat Conj(const Math::Quat& q) { return {-q.x, -q.y, -q.z, q.w}; }

Math::Vec3 PositionOf(const Math::Mat4& m) { return {m.m[12], m.m[13], m.m[14]}; }

// Column-major point transform.
Math::Vec3 TransformPoint(const Math::Mat4& m, const Math::Vec3& p) {
    return {m.m[0] * p.x + m.m[4] * p.y + m.m[8] * p.z + m.m[12],
            m.m[1] * p.x + m.m[5] * p.y + m.m[9] * p.z + m.m[13],
            m.m[2] * p.x + m.m[6] * p.y + m.m[10] * p.z + m.m[14]};
}

f32 Length(const Math::Vec3& v) { return std::sqrt(Math::Dot(v, v)); }

// Shortest-arc rotation taking unit vector `from` onto unit vector `to`.
Math::Quat FromTo(const Math::Vec3& from, const Math::Vec3& to) {
    const f32 d = Math::Dot(from, to);
    if (d > 0.999999f) return Math::Quat::Identity();
    if (d < -0.999999f) {
        // Opposite: rotate 180 degrees about any axis perpendicular to `from`.
        Math::Vec3 axis = Math::Cross(Math::Vec3{1.0f, 0.0f, 0.0f}, from);
        if (Length(axis) < 1e-4f) axis = Math::Cross(Math::Vec3{0.0f, 1.0f, 0.0f}, from);
        const f32 len = Length(axis);
        return {axis.x / len, axis.y / len, axis.z / len, 0.0f};
    }
    const Math::Vec3 axis = Math::Cross(from, to);
    return Math::Normalize(Math::Quat{axis.x, axis.y, axis.z, 1.0f + d});
}

struct Bind {
    Math::Vec3 translation{0.0f, 0.0f, 0.0f};
    Math::Quat rotation = Math::Quat::Identity();
    Math::Vec3 scale{1.0f, 1.0f, 1.0f};
};

std::vector<Bind> LocalBinds(const LumaSkeletonData& skeleton) {
    std::vector<Bind> binds(skeleton.joints.size());
    for (usize i = 0; i < skeleton.joints.size(); ++i) {
        if (!Math::DecomposeTRS(skeleton.joints[i].localBindTransform, binds[i].translation,
                                binds[i].rotation, binds[i].scale)) {
            binds[i] = Bind{};
        }
    }
    return binds;
}

int ParentOf(const LumaSkeletonData& skeleton, int joint) {
    const int parent = skeleton.joints[static_cast<usize>(joint)].parentIndex;
    return parent >= 0 && parent < joint ? parent : -1;  // parents precede children
}

// Model-space bind matrices and rotations, composed down the hierarchy.
void GlobalBinds(const LumaSkeletonData& skeleton, const std::vector<Bind>& binds,
                 std::vector<Math::Mat4>& matrices, std::vector<Math::Quat>& rotations) {
    const usize count = skeleton.joints.size();
    matrices.assign(count, Math::Mat4::Identity());
    rotations.assign(count, Math::Quat::Identity());
    for (usize i = 0; i < count; ++i) {
        const int parent = ParentOf(skeleton, static_cast<int>(i));
        const Math::Mat4& local = skeleton.joints[i].localBindTransform;
        matrices[i] = parent >= 0 ? matrices[static_cast<usize>(parent)] * local : local;
        const Math::Quat parentRot =
            parent >= 0 ? rotations[static_cast<usize>(parent)] : Math::Quat::Identity();
        rotations[i] = Math::Normalize(parentRot * binds[i].rotation);
    }
}

// The bone each slot points toward (its continuation down the limb/spine),
// used to compare bone directions between the two bind poses. "" = a leaf.
std::string ChildSlot(const std::string& slot) {
    static const std::unordered_map<std::string, std::string> kChild = {
        {"root", "pelvis"},
        {"pelvis", "spine"},
        {"spine", "chest"},
        {"chest", "neck"},
        {"neck", "head"},
        {"left_clavicle", "left_upper_arm"},
        {"left_upper_arm", "left_lower_arm"},
        {"left_lower_arm", "left_hand"},
        {"right_clavicle", "right_upper_arm"},
        {"right_upper_arm", "right_lower_arm"},
        {"right_lower_arm", "right_hand"},
        {"left_upper_leg", "left_lower_leg"},
        {"left_lower_leg", "left_foot"},
        {"left_foot", "left_toe"},
        {"right_upper_leg", "right_lower_leg"},
        {"right_lower_leg", "right_foot"},
        {"right_foot", "right_toe"},
        {"tail_base", "tail_tip"},
    };
    if (const auto it = kChild.find(slot); it != kChild.end()) return it->second;
    // Finger segments chain by number: "<side>_<digit>_1" -> "_2" -> "_3" (leaf).
    // Only finger slots end in "_1"/"_2"; a stray hit just yields an unmapped key.
    if (slot.size() > 2 && slot[slot.size() - 2] == '_' && (slot.back() == '1' || slot.back() == '2'))
        return slot.substr(0, slot.size() - 1) + static_cast<char>(slot.back() + 1);
    return {};
}

// Slot whose ChildSlot is `slot` (so leaves inherit their parent's alignment).
std::string ParentSlot(const std::string& slot) {
    static const std::unordered_map<std::string, std::string> kParent = [] {
        std::unordered_map<std::string, std::string> m;
        for (const char* key : {"root", "pelvis", "spine", "chest", "neck", "left_clavicle",
                                "left_upper_arm", "left_lower_arm", "right_clavicle",
                                "right_upper_arm", "right_lower_arm", "left_upper_leg",
                                "left_lower_leg", "left_foot", "right_upper_leg",
                                "right_lower_leg", "right_foot", "tail_base"}) {
            if (std::string child = ChildSlot(key); !child.empty()) m[child] = key;
        }
        return m;
    }();
    if (const auto it = kParent.find(slot); it != kParent.end()) return it->second;
    if (slot.size() > 2 && slot[slot.size() - 2] == '_' && (slot.back() == '2' || slot.back() == '3'))
        return slot.substr(0, slot.size() - 1) + static_cast<char>(slot.back() - 1);
    return {};
}

template <typename Key, typename Value, typename Lerp>
Value SampleKeys(const std::vector<Key>& keys, f64 t, const Value& fallback, Lerp lerp) {
    if (keys.empty()) return fallback;
    if (t <= keys.front().timeSeconds) return keys.front().value;
    if (t >= keys.back().timeSeconds) return keys.back().value;
    for (usize i = 1; i < keys.size(); ++i) {
        if (t <= keys[i].timeSeconds) {
            const Key& a = keys[i - 1];
            const Key& b = keys[i];
            const f64 span = b.timeSeconds - a.timeSeconds;
            const f32 u = span > 0.0 ? static_cast<f32>((t - a.timeSeconds) / span) : 0.0f;
            return lerp(a.value, b.value, u);
        }
    }
    return keys.back().value;
}

Math::Quat SampleRot(const std::vector<LumaAnimationRotationKey>& keys, f64 t, const Math::Quat& fallback) {
    return SampleKeys(keys, t, fallback,
                      [](const Math::Quat& a, const Math::Quat& b, f32 u) { return Math::Slerp(a, b, u); });
}

Math::Vec3 SampleVec(const std::vector<LumaAnimationVectorKey>& keys, f64 t, const Math::Vec3& fallback) {
    return SampleKeys(keys, t, fallback, [](const Math::Vec3& a, const Math::Vec3& b, f32 u) {
        return a + (b - a) * u;
    });
}

struct MappedBone {
    int sourceJoint = -1;
    std::string slot;
    Math::Quat alignedBind = Math::Quat::Identity();  // target bind, re-aimed to the source's pose
};

}  // namespace

bool RetargetClipThroughRig(const LumaSkeletonData& sourceSkeleton,
                            const LumaSkeletonData& targetSkeleton,
                            std::span<const BoneMappingSlot> sourceSlots,
                            std::span<const BoneMappingSlot> targetSlots,
                            const LumaAnimationClipData& clip, LumaAnimationClipData& out,
                            std::string* error) {
    auto fail = [&](const char* message) {
        if (error) *error = message;
        return false;
    };

    const int sourceCount = static_cast<int>(sourceSkeleton.joints.size());
    const int targetCount = static_cast<int>(targetSkeleton.joints.size());

    // Slot -> joint on each side; the mapped pairs are the slots both share.
    std::unordered_map<std::string, int> sourceJointOf, targetJointOf;
    for (const BoneMappingSlot& s : sourceSlots)
        if (s.jointIndex >= 0 && s.jointIndex < sourceCount) sourceJointOf[s.key] = s.jointIndex;
    for (const BoneMappingSlot& s : targetSlots)
        if (s.jointIndex >= 0 && s.jointIndex < targetCount) targetJointOf[s.key] = s.jointIndex;

    std::unordered_map<int, MappedBone> mapped;  // by target joint
    for (const auto& [slot, targetJoint] : targetJointOf) {
        const auto src = sourceJointOf.find(slot);
        if (src == sourceJointOf.end()) continue;
        MappedBone bone;
        bone.sourceJoint = src->second;
        bone.slot = slot;
        mapped[targetJoint] = bone;
    }
    if (mapped.empty()) return fail("The clip and the character share no mapped bones to retarget through.");

    const std::vector<Bind> srcBind = LocalBinds(sourceSkeleton);
    const std::vector<Bind> dstBind = LocalBinds(targetSkeleton);
    std::vector<Math::Mat4> srcBindMat, dstBindMat;
    std::vector<Math::Quat> srcBindRot, dstBindRot;
    GlobalBinds(sourceSkeleton, srcBind, srcBindMat, srcBindRot);
    GlobalBinds(targetSkeleton, dstBind, dstBindMat, dstBindRot);

    // ---- Bind-pose alignment --------------------------------------------
    // The two skeletons can rest in different poses (a Mixamo T-pose vs a
    // UE-style A-pose). For each mapped bone, find the rotation that aims the
    // target bone along the source bone's bind direction (toward its mapped
    // child). Without it the source's motion is applied on top of a differently
    // posed rest and limbs fold through the body.
    std::unordered_map<std::string, Math::Quat> alignOf;  // by slot
    for (const auto& [slot, targetJoint] : targetJointOf) {
        const std::string child = ChildSlot(slot);
        if (child.empty()) continue;
        const auto srcIt = sourceJointOf.find(slot);
        const auto srcChild = sourceJointOf.find(child);
        const auto dstChild = targetJointOf.find(child);
        if (srcIt == sourceJointOf.end() || srcChild == sourceJointOf.end() || dstChild == targetJointOf.end())
            continue;
        const Math::Vec3 srcDir = PositionOf(srcBindMat[static_cast<usize>(srcChild->second)]) -
                                  PositionOf(srcBindMat[static_cast<usize>(srcIt->second)]);
        const Math::Vec3 dstDir = PositionOf(dstBindMat[static_cast<usize>(dstChild->second)]) -
                                  PositionOf(dstBindMat[static_cast<usize>(targetJoint)]);
        const f32 srcLen = Length(srcDir), dstLen = Length(dstDir);
        if (srcLen < 1e-6f || dstLen < 1e-6f) continue;
        alignOf[slot] = FromTo(dstDir * (1.0f / dstLen), srcDir * (1.0f / srcLen));
    }
    // Leaves (hands, head, toes) and bones whose child is unmapped inherit the
    // nearest aligned ancestor slot's correction.
    auto alignmentFor = [&](const std::string& slot) {
        std::string s = slot;
        for (int guard = 0; guard < 16; ++guard) {
            if (const auto it = alignOf.find(s); it != alignOf.end()) return it->second;
            const std::string parent = ParentSlot(s);
            if (parent.empty()) break;
            s = parent;
        }
        return Math::Quat::Identity();
    };
    for (auto& [targetJoint, bone] : mapped) {
        bone.alignedBind = Math::Normalize(alignmentFor(bone.slot) * dstBindRot[static_cast<usize>(targetJoint)]);
    }

    // ---- Root motion ------------------------------------------------------
    // The hips carry the clip's translation, moved in model space (honouring
    // armature scale such as Mixamo's 0.01) and scaled by the hip-height ratio
    // so a shorter or taller character stays planted on the ground.
    int motionTarget = -1;
    for (const char* slot : {"pelvis", "root"}) {
        const auto it = targetJointOf.find(slot);
        if (it != targetJointOf.end() && mapped.contains(it->second)) {
            motionTarget = it->second;
            break;
        }
    }
    f32 heightRatio = 1.0f;
    if (motionTarget >= 0) {
        const int src = mapped[motionTarget].sourceJoint;
        const f32 srcHeight = PositionOf(srcBindMat[static_cast<usize>(src)]).y;
        const f32 dstHeight = PositionOf(dstBindMat[static_cast<usize>(motionTarget)]).y;
        if (std::abs(srcHeight) > 1e-4f && std::abs(dstHeight) > 1e-4f) heightRatio = dstHeight / srcHeight;
    }

    // Source track per joint.
    std::vector<const LumaAnimationTrack*> srcTrack(sourceSkeleton.joints.size(), nullptr);
    for (const LumaAnimationTrack& track : clip.tracks)
        if (track.jointIndex < sourceSkeleton.joints.size()) srcTrack[track.jointIndex] = &track;

    // Sample at the union of all key times, so an unmapped source ancestor's
    // motion is captured where it moves a mapped descendant.
    std::set<f64> timeSet{0.0};
    if (clip.durationSeconds > 0.0) timeSet.insert(clip.durationSeconds);
    for (const LumaAnimationTrack& track : clip.tracks) {
        for (const auto& k : track.rotations) timeSet.insert(k.timeSeconds);
        for (const auto& k : track.translations) timeSet.insert(k.timeSeconds);
    }

    out = LumaAnimationClipData{};
    out.version = clip.version;
    out.name = clip.name.empty() ? std::string("Retargeted") : clip.name + " (retargeted)";
    out.durationSeconds = clip.durationSeconds;
    out.skeletonAsset = clip.skeletonAsset;
    std::unordered_map<int, usize> trackOf;
    for (const auto& entry : mapped) {
        LumaAnimationTrack track;
        track.jointIndex = static_cast<u32>(entry.first);
        trackOf[entry.first] = out.tracks.size();
        out.tracks.push_back(std::move(track));
    }

    std::vector<Math::Quat> srcRot(sourceSkeleton.joints.size()), dstRot(targetSkeleton.joints.size());
    std::vector<Math::Mat4> srcMat(sourceSkeleton.joints.size()), dstMat(targetSkeleton.joints.size());

    for (const f64 t : timeSet) {
        // Source pose in model space.
        for (int j = 0; j < sourceCount; ++j) {
            const usize uj = static_cast<usize>(j);
            const LumaAnimationTrack* track = srcTrack[uj];
            const Math::Quat localRot = track ? SampleRot(track->rotations, t, srcBind[uj].rotation)
                                              : srcBind[uj].rotation;
            const Math::Vec3 localPos = track ? SampleVec(track->translations, t, srcBind[uj].translation)
                                              : srcBind[uj].translation;
            const Math::Mat4 local = Math::ComposeTRS(localPos, localRot, srcBind[uj].scale);
            const int parent = ParentOf(sourceSkeleton, j);
            srcMat[uj] = parent >= 0 ? srcMat[static_cast<usize>(parent)] * local : local;
            const Math::Quat parentRot = parent >= 0 ? srcRot[static_cast<usize>(parent)] : Math::Quat::Identity();
            srcRot[uj] = Math::Normalize(parentRot * localRot);
        }

        // Target pose: mapped bones follow the source's model-space motion from
        // the aligned rest; the rest keep their bind relative to their parent.
        for (int k = 0; k < targetCount; ++k) {
            const usize uk = static_cast<usize>(k);
            const int parent = ParentOf(targetSkeleton, k);
            const Math::Quat parentRot = parent >= 0 ? dstRot[static_cast<usize>(parent)] : Math::Quat::Identity();
            const Math::Mat4 parentMat = parent >= 0 ? dstMat[static_cast<usize>(parent)] : Math::Mat4::Identity();

            Math::Quat localRot = dstBind[uk].rotation;
            Math::Vec3 localPos = dstBind[uk].translation;
            if (const auto it = mapped.find(k); it != mapped.end()) {
                const usize src = static_cast<usize>(it->second.sourceJoint);
                const Math::Quat delta = srcRot[src] * Conj(srcBindRot[src]);
                localRot = Math::Normalize(Conj(parentRot) * (delta * it->second.alignedBind));
                LumaAnimationRotationKey rk;
                rk.timeSeconds = t;
                rk.value = localRot;
                out.tracks[trackOf[k]].rotations.push_back(rk);

                if (k == motionTarget) {
                    const Math::Vec3 srcOffset = PositionOf(srcMat[src]) - PositionOf(srcBindMat[src]);
                    const Math::Vec3 desired = PositionOf(dstBindMat[uk]) + srcOffset * heightRatio;
                    localPos = TransformPoint(Math::Inverse(parentMat), desired);
                    LumaAnimationVectorKey tk;
                    tk.timeSeconds = t;
                    tk.value = localPos;
                    out.tracks[trackOf[k]].translations.push_back(tk);
                }
            }
            dstMat[uk] = parentMat * Math::ComposeTRS(localPos, localRot, dstBind[uk].scale);
            dstRot[uk] = Math::Normalize(parentRot * localRot);
        }
    }
    return true;
}

}  // namespace Luma::Rig
