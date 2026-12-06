#include <gtest/gtest.h>
#include <Luma/CRXSH/Math/Constants.hpp>
#include <Luma/CRXSH/Math/Vec2.hpp>
#include <Luma/CRXSH/Math/Vec3.hpp>
#include <Luma/CRXSH/Math/Vec4.hpp>
#include <Luma/CRXSH/Math/Quat.hpp>
#include <Luma/CRXSH/Math/Mat3.hpp>
#include <Luma/CRXSH/Math/Transform.hpp>
#include <Luma/CRXSH/Math/AABB.hpp>

using namespace Luma::CRXSH;
using namespace Luma::CRXSH::Math;

TEST(MathVec3Test, BasicOperations) {
    Vec3 a{1.0f, 2.0f, 3.0f};
    Vec3 b{4.0f, 5.0f, 6.0f};

    Vec3 sum = a + b;
    EXPECT_FLOAT_EQ(sum.x, 5.0f);
    EXPECT_FLOAT_EQ(sum.y, 7.0f);
    EXPECT_FLOAT_EQ(sum.z, 9.0f);

    Vec3 diff = b - a;
    EXPECT_FLOAT_EQ(diff.x, 3.0f);
    EXPECT_FLOAT_EQ(diff.y, 3.0f);
    EXPECT_FLOAT_EQ(diff.z, 3.0f);

    Real dotProd = a.dot(b);
    EXPECT_FLOAT_EQ(dotProd, 1.0f * 4.0f + 2.0f * 5.0f + 3.0f * 6.0f);

    Vec3 crossProd = Vec3::unitX().cross(Vec3::unitY());
    EXPECT_FLOAT_EQ(crossProd.x, 0.0f);
    EXPECT_FLOAT_EQ(crossProd.y, 0.0f);
    EXPECT_FLOAT_EQ(crossProd.z, 1.0f);
}

TEST(MathVec3Test, SafeNormalizeAndDegenerate) {
    Vec3 zeroVec = Vec3::zero();
    Vec3 normalizedZero = zeroVec.safeNormalize(Vec3::unitY());
    EXPECT_FLOAT_EQ(normalizedZero.x, 0.0f);
    EXPECT_FLOAT_EQ(normalizedZero.y, 1.0f);
    EXPECT_FLOAT_EQ(normalizedZero.z, 0.0f);

    Vec3 v{3.0f, 0.0f, 4.0f};
    Vec3 normV = v.safeNormalize();
    EXPECT_FLOAT_EQ(normV.length(), 1.0f);
    EXPECT_FLOAT_EQ(normV.x, 0.6f);
    EXPECT_FLOAT_EQ(normV.z, 0.8f);
}

TEST(MathQuatTest, IdentityAndRotation) {
    Quat id = Quat::identity();
    Vec3 v{1.0f, 2.0f, 3.0f};
    Vec3 rotated = id.rotate(v);
    EXPECT_NEAR(rotated.x, v.x, 1e-5f);
    EXPECT_NEAR(rotated.y, v.y, 1e-5f);
    EXPECT_NEAR(rotated.z, v.z, 1e-5f);

    // 90 degrees around Y axis
    Quat rotY90 = Quat::fromAxisAngle(Vec3::unitY(), HalfPi);
    Vec3 rotatedX = rotY90.rotate(Vec3::unitX());
    // Unit X rotated 90 deg around Y in right-handed system goes to -Z
    EXPECT_NEAR(rotatedX.x, 0.0f, 1e-5f);
    EXPECT_NEAR(rotatedX.y, 0.0f, 1e-5f);
    EXPECT_NEAR(rotatedX.z, -1.0f, 1e-5f);
}

TEST(MathMat3Test, TransposeAndDeterminant) {
    Mat3 id = Mat3::identity();
    EXPECT_FLOAT_EQ(id.determinant(), 1.0f);

    Mat3 m{
        Vec3{1.0f, 2.0f, 3.0f},
        Vec3{0.0f, 1.0f, 4.0f},
        Vec3{5.0f, 6.0f, 0.0f}
    };
    EXPECT_FLOAT_EQ(m.determinant(), 1.0f);

    Mat3 inv = m.safeInvert();
    Mat3 prod = m * inv;
    EXPECT_NEAR(prod.rows[0].x, 1.0f, 1e-4f);
    EXPECT_NEAR(prod.rows[1].y, 1.0f, 1e-4f);
    EXPECT_NEAR(prod.rows[2].z, 1.0f, 1e-4f);

    // Degenerate singular matrix safe inversion
    Mat3 singular = Mat3::zero();
    Mat3 fallback = singular.safeInvert(Mat3::identity());
    EXPECT_FLOAT_EQ(fallback.rows[0].x, 1.0f);
}

TEST(MathTransformTest, PointAndVectorTransform) {
    Transform t{Vec3{10.0f, 0.0f, 0.0f}, Quat::identity()};
    Vec3 pt{1.0f, 2.0f, 3.0f};

    Vec3 transformedPt = t.transformPoint(pt);
    EXPECT_FLOAT_EQ(transformedPt.x, 11.0f);
    EXPECT_FLOAT_EQ(transformedPt.y, 2.0f);
    EXPECT_FLOAT_EQ(transformedPt.z, 3.0f);

    Vec3 transformedVec = t.transformVector(pt);
    EXPECT_FLOAT_EQ(transformedVec.x, 1.0f);
    EXPECT_FLOAT_EQ(transformedVec.y, 2.0f);
    EXPECT_FLOAT_EQ(transformedVec.z, 3.0f);

    Transform invT = t.inverse();
    Vec3 backPt = invT.transformPoint(transformedPt);
    EXPECT_NEAR(backPt.x, pt.x, 1e-5f);
    EXPECT_NEAR(backPt.y, pt.y, 1e-5f);
    EXPECT_NEAR(backPt.z, pt.z, 1e-5f);
}

TEST(MathAABBTest, IntersectsAndContains) {
    AABB box1{Vec3{0.0f, 0.0f, 0.0f}, Vec3{2.0f, 2.0f, 2.0f}};
    AABB box2{Vec3{1.0f, 1.0f, 1.0f}, Vec3{3.0f, 3.0f, 3.0f}};
    AABB box3{Vec3{5.0f, 5.0f, 5.0f}, Vec3{6.0f, 6.0f, 6.0f}};

    EXPECT_TRUE(box1.intersects(box2));
    EXPECT_FALSE(box1.intersects(box3));

    EXPECT_TRUE(box1.contains(Vec3{1.0f, 1.0f, 1.0f}));
    EXPECT_FALSE(box1.contains(Vec3{3.0f, 1.0f, 1.0f}));
}
