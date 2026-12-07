#pragma once

#include <Luma/CRXSH/Common/Config.hpp>
#include <Luma/CRXSH/Collision/Shapes.hpp>
#include <Luma/CRXSH/Collision/ContactManifold.hpp>

namespace Luma::CRXSH::Collision {

class LUMA_API Narrowphase {
public:
    static bool testSphereSphere(
        const SphereShape& sA, const Math::Transform& tA,
        const SphereShape& sB, const Math::Transform& tB,
        ContactManifold& outManifold);

    static bool testSpherePlane(
        const SphereShape& sA, const Math::Transform& tA,
        const PlaneShape& pB, const Math::Transform& tB,
        ContactManifold& outManifold);

    static bool testSphereBox(
        const SphereShape& sA, const Math::Transform& tA,
        const BoxShape& bB, const Math::Transform& tB,
        ContactManifold& outManifold);

    static bool testBoxPlane(
        const BoxShape& bA, const Math::Transform& tA,
        const PlaneShape& pB, const Math::Transform& tB,
        ContactManifold& outManifold);

    static bool testBoxBox(
        const BoxShape& bA, const Math::Transform& tA,
        const BoxShape& bB, const Math::Transform& tB,
        ContactManifold& outManifold);

    static bool testCapsuleCapsule(
        const CapsuleShape& cA, const Math::Transform& tA,
        const CapsuleShape& cB, const Math::Transform& tB,
        ContactManifold& outManifold);

    static bool testCapsulePlane(
        const CapsuleShape& cA, const Math::Transform& tA,
        const PlaneShape& pB, const Math::Transform& tB,
        ContactManifold& outManifold);

    static bool testCapsuleSphere(
        const CapsuleShape& cA, const Math::Transform& tA,
        const SphereShape& sB, const Math::Transform& tB,
        ContactManifold& outManifold);

    // Shape A against a heightfield B (terrain). Normals point from A into
    // the terrain; up to the 4 deepest contacts.
    static bool testSphereHeightfield(
        const SphereShape& sA, const Math::Transform& tA,
        const HeightfieldShape& hB, const Math::Transform& tB,
        ContactManifold& outManifold);

    static bool testBoxHeightfield(
        const BoxShape& bA, const Math::Transform& tA,
        const HeightfieldShape& hB, const Math::Transform& tB,
        ContactManifold& outManifold);

    static bool testCapsuleHeightfield(
        const CapsuleShape& cA, const Math::Transform& tA,
        const HeightfieldShape& hB, const Math::Transform& tB,
        ContactManifold& outManifold);

    static bool testCollision(
        const ColliderDesc& colA, const Math::Transform& tA,
        const ColliderDesc& colB, const Math::Transform& tB,
        ContactManifold& outManifold);
};

} // namespace Luma::CRXSH::Collision
