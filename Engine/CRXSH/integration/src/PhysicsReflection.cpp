#include "Luma/CRXSH/Engine/PhysicsReflection.h"

// Pulls in SerialTraits<Math::Vec3> (JSON [x,y,z]) used by the box collider.
#include "Luma/Scene/ComponentReflection.h"

namespace Luma {

template <>
const TypeInfo<RigidBodyComponent>& GetTypeInfo<RigidBodyComponent>() {
    static const TypeInfo<RigidBodyComponent> info = [] {
        TypeBuilder<RigidBodyComponent> b("RigidBody");
        b.Property("motionType", &RigidBodyComponent::motionType)
            .Category("Rigid Body")
            .Enum({"Static", "Dynamic", "Kinematic"});
        b.Property("mass", &RigidBodyComponent::mass).Category("Rigid Body").Range(0.0, 100000.0);
        b.Property("linearDamping", &RigidBodyComponent::linearDamping)
            .Category("Rigid Body")
            .Range(0.0, 10.0);
        b.Property("angularDamping", &RigidBodyComponent::angularDamping)
            .Category("Rigid Body")
            .Range(0.0, 10.0);
        b.Property("gravityEnabled", &RigidBodyComponent::gravityEnabled).Category("Rigid Body");
        return b.Build();
    }();
    return info;
}

template <>
const TypeInfo<BoxColliderComponent>& GetTypeInfo<BoxColliderComponent>() {
    static const TypeInfo<BoxColliderComponent> info = [] {
        TypeBuilder<BoxColliderComponent> b("BoxCollider");
        b.Property("halfExtents", &BoxColliderComponent::halfExtents).Category("Box Collider");
        b.Property("friction", &BoxColliderComponent::friction).Category("Box Collider").Range(0.0, 2.0);
        b.Property("restitution", &BoxColliderComponent::restitution)
            .Category("Box Collider")
            .Range(0.0, 1.0);
        b.Property("isTrigger", &BoxColliderComponent::isTrigger).Category("Box Collider");
        b.Property("layer", &BoxColliderComponent::layer).Category("Box Collider");
        b.Property("collidesWith", &BoxColliderComponent::collidesWith).Category("Box Collider");
        return b.Build();
    }();
    return info;
}

template <>
const TypeInfo<SphereColliderComponent>& GetTypeInfo<SphereColliderComponent>() {
    static const TypeInfo<SphereColliderComponent> info = [] {
        TypeBuilder<SphereColliderComponent> b("SphereCollider");
        b.Property("radius", &SphereColliderComponent::radius)
            .Category("Sphere Collider")
            .Range(0.001, 10000.0);
        b.Property("friction", &SphereColliderComponent::friction)
            .Category("Sphere Collider")
            .Range(0.0, 2.0);
        b.Property("restitution", &SphereColliderComponent::restitution)
            .Category("Sphere Collider")
            .Range(0.0, 1.0);
        b.Property("isTrigger", &SphereColliderComponent::isTrigger).Category("Sphere Collider");
        b.Property("layer", &SphereColliderComponent::layer).Category("Sphere Collider");
        b.Property("collidesWith", &SphereColliderComponent::collidesWith).Category("Sphere Collider");
        return b.Build();
    }();
    return info;
}

template <>
const TypeInfo<CapsuleColliderComponent>& GetTypeInfo<CapsuleColliderComponent>() {
    static const TypeInfo<CapsuleColliderComponent> info = [] {
        TypeBuilder<CapsuleColliderComponent> b("CapsuleCollider");
        b.Property("radius", &CapsuleColliderComponent::radius)
            .Category("Capsule Collider")
            .Range(0.001, 10000.0);
        b.Property("halfHeight", &CapsuleColliderComponent::halfHeight)
            .Category("Capsule Collider")
            .Range(0.0, 10000.0);
        b.Property("friction", &CapsuleColliderComponent::friction)
            .Category("Capsule Collider")
            .Range(0.0, 2.0);
        b.Property("restitution", &CapsuleColliderComponent::restitution)
            .Category("Capsule Collider")
            .Range(0.0, 1.0);
        b.Property("isTrigger", &CapsuleColliderComponent::isTrigger).Category("Capsule Collider");
        b.Property("layer", &CapsuleColliderComponent::layer).Category("Capsule Collider");
        b.Property("collidesWith", &CapsuleColliderComponent::collidesWith).Category("Capsule Collider");
        return b.Build();
    }();
    return info;
}

template <>
const TypeInfo<MeshColliderComponent>& GetTypeInfo<MeshColliderComponent>() {
    static const TypeInfo<MeshColliderComponent> info = [] {
        TypeBuilder<MeshColliderComponent> b("MeshCollider");
        b.Property("kind", &MeshColliderComponent::kind)
            .Category("Mesh Collider")
            .Enum({"Convex Hull", "Triangle Mesh"});
        b.Property("mesh", &MeshColliderComponent::mesh).Category("Mesh Collider");
        b.Property("friction", &MeshColliderComponent::friction).Category("Mesh Collider").Range(0.0, 2.0);
        b.Property("restitution", &MeshColliderComponent::restitution)
            .Category("Mesh Collider")
            .Range(0.0, 1.0);
        b.Property("isTrigger", &MeshColliderComponent::isTrigger).Category("Mesh Collider");
        b.Property("layer", &MeshColliderComponent::layer).Category("Mesh Collider");
        b.Property("collidesWith", &MeshColliderComponent::collidesWith).Category("Mesh Collider");
        return b.Build();
    }();
    return info;
}

template <>
const TypeInfo<TerrainColliderComponent>& GetTypeInfo<TerrainColliderComponent>() {
    static const TypeInfo<TerrainColliderComponent> info = [] {
        TypeBuilder<TerrainColliderComponent> b("TerrainCollider");
        b.Property("enabled", &TerrainColliderComponent::enabled)
            .Category("Terrain Collider")
            .Tooltip("Objects collide with the landscape's surface (built from its heightmap when play starts).");
        b.Property("friction", &TerrainColliderComponent::friction).Category("Terrain Collider").Range(0.0, 2.0);
        b.Property("restitution", &TerrainColliderComponent::restitution).Category("Terrain Collider").Range(0.0, 1.0);
        b.Property("layer", &TerrainColliderComponent::layer).Category("Terrain Collider");
        b.Property("collidesWith", &TerrainColliderComponent::collidesWith).Category("Terrain Collider");
        return b.Build();
    }();
    return info;
}

template <>
const TypeInfo<JointComponent>& GetTypeInfo<JointComponent>() {
    static const TypeInfo<JointComponent> info = [] {
        TypeBuilder<JointComponent> b("Joint");
        b.Property("kind", &JointComponent::kind)
            .Category("Joint")
            .Enum({"Distance", "BallSocket", "Hinge", "Slider"});
        b.Property("connectedEntity", &JointComponent::connectedEntity).Category("Joint");
        b.Property("localAnchor", &JointComponent::localAnchor).Category("Joint");
        b.Property("connectedAnchor", &JointComponent::connectedAnchor).Category("Joint");
        b.Property("axis", &JointComponent::axis).Category("Joint");
        b.Property("distance", &JointComponent::distance).Category("Distance").Range(0.0, 10000.0);
        b.Property("stiffness", &JointComponent::stiffness).Category("Distance").Range(0.0, 10000.0);
        b.Property("damping", &JointComponent::damping).Category("Distance").Range(0.0, 1000.0);
        b.Property("enableLimit", &JointComponent::enableLimit).Category("Limits");
        b.Property("lowerLimit", &JointComponent::lowerLimit).Category("Limits");
        b.Property("upperLimit", &JointComponent::upperLimit).Category("Limits");
        b.Property("enableMotor", &JointComponent::enableMotor).Category("Motor");
        b.Property("motorTargetVelocity", &JointComponent::motorTargetVelocity).Category("Motor");
        b.Property("maxMotorForce", &JointComponent::maxMotorForce).Category("Motor").Range(0.0, 1e6);
        return b.Build();
    }();
    return info;
}

template <>
const TypeInfo<PhysicsCharacterControllerComponent>&
GetTypeInfo<PhysicsCharacterControllerComponent>() {
    static const TypeInfo<PhysicsCharacterControllerComponent> info = [] {
        TypeBuilder<PhysicsCharacterControllerComponent> b("PhysicsCharacterController");
        const char* cat = "Character Controller";
        b.Property("height", &PhysicsCharacterControllerComponent::height).Category(cat).Range(0.1, 100.0);
        b.Property("radius", &PhysicsCharacterControllerComponent::radius).Category(cat).Range(0.05, 100.0);
        b.Property("stepOffset", &PhysicsCharacterControllerComponent::stepOffset).Category(cat).Range(0.0, 10.0);
        b.Property("slopeLimitDeg", &PhysicsCharacterControllerComponent::slopeLimitDeg).Category(cat).Range(0.0, 89.0);
        b.Property("walkSpeed", &PhysicsCharacterControllerComponent::walkSpeed).Category(cat).Range(0.0, 100.0);
        b.Property("jumpSpeed", &PhysicsCharacterControllerComponent::jumpSpeed).Category(cat).Range(0.0, 100.0);
        b.Property("airControl", &PhysicsCharacterControllerComponent::airControl).Category(cat).Range(0.0, 1.0);
        b.Property("skinWidth", &PhysicsCharacterControllerComponent::skinWidth).Category(cat).Range(0.0, 1.0);
        return b.Build();
    }();
    return info;
}

template <>
const TypeInfo<VehicleComponent>& GetTypeInfo<VehicleComponent>() {
    static const TypeInfo<VehicleComponent> info = [] {
        TypeBuilder<VehicleComponent> b("Vehicle");
        const char* chassis = "Chassis";
        const char* wheels = "Wheels";
        const char* drive = "Drivetrain";
        b.Property("trackWidth", &VehicleComponent::trackWidth).Category(chassis).Range(0.1, 10.0);
        b.Property("wheelBase", &VehicleComponent::wheelBase).Category(chassis).Range(0.1, 20.0);
        b.Property("wheelMountHeight", &VehicleComponent::wheelMountHeight).Category(chassis).Range(0.0, 5.0);
        b.Property("wheelRadius", &VehicleComponent::wheelRadius).Category(wheels).Range(0.05, 5.0);
        b.Property("suspensionRestLength", &VehicleComponent::suspensionRestLength).Category(wheels).Range(0.0, 5.0);
        b.Property("suspensionStiffness", &VehicleComponent::suspensionStiffness).Category(wheels).Range(0.0, 1e6);
        b.Property("suspensionDamping", &VehicleComponent::suspensionDamping).Category(wheels).Range(0.0, 1e6);
        b.Property("frictionSlip", &VehicleComponent::frictionSlip).Category(wheels).Range(0.0, 10.0);
        b.Property("sideFrictionStiffness", &VehicleComponent::sideFrictionStiffness).Category(wheels).Range(0.0, 1e6);
        b.Property("maxDriveTorque", &VehicleComponent::maxDriveTorque).Category(drive).Range(0.0, 1e6);
        b.Property("maxBrakeTorque", &VehicleComponent::maxBrakeTorque).Category(drive).Range(0.0, 1e6);
        b.Property("maxSteerAngleDeg", &VehicleComponent::maxSteerAngleDeg).Category(drive).Range(0.0, 75.0);
        return b.Build();
    }();
    return info;
}

template <>
const TypeInfo<ClothComponent>& GetTypeInfo<ClothComponent>() {
    static const TypeInfo<ClothComponent> info = [] {
        TypeBuilder<ClothComponent> b("Cloth");
        const char* grid = "Cloth";
        const char* mat = "Material";
        b.Property("resolutionX", &ClothComponent::resolutionX).Category(grid).Range(2, 128);
        b.Property("resolutionZ", &ClothComponent::resolutionZ).Category(grid).Range(2, 128);
        b.Property("width", &ClothComponent::width).Category(grid).Range(0.01, 1000.0);
        b.Property("height", &ClothComponent::height).Category(grid).Range(0.01, 1000.0);
        b.Property("orientation", &ClothComponent::orientation).Category(grid).Enum({"Horizontal (XZ)", "Vertical (XY)"});
        b.Property("totalMass", &ClothComponent::totalMass).Category(mat).Range(0.001, 1e6);
        b.Property("bendingCompliance", &ClothComponent::bendingCompliance).Category(mat).Range(0.0, 10.0);
        b.Property("damping", &ClothComponent::damping).Category(mat).Range(0.0, 1.0);
        b.Property("airDrag", &ClothComponent::airDrag).Category(mat).Range(0.0, 5.0);
        b.Property("solverIterations", &ClothComponent::solverIterations).Category(mat).Range(1, 64);
        b.Property("pinTopEdge", &ClothComponent::pinTopEdge).Category("Pinning");
        b.Property("pinCornersOnly", &ClothComponent::pinCornersOnly).Category("Pinning");
        b.Property("groundCollision", &ClothComponent::groundCollision).Category("Collision");
        b.Property("groundY", &ClothComponent::groundY).Category("Collision");
        b.Property("collideWithRigidBodies", &ClothComponent::collideWithRigidBodies).Category("Collision");
        return b.Build();
    }();
    return info;
}

template <>
const TypeInfo<SoftBodyComponent>& GetTypeInfo<SoftBodyComponent>() {
    static const TypeInfo<SoftBodyComponent> info = [] {
        TypeBuilder<SoftBodyComponent> b("SoftBody");
        const char* shape = "Soft Body";
        const char* mat = "Material";
        const char* col = "Collision";
        b.Property("halfExtents", &SoftBodyComponent::halfExtents).Category(shape);
        b.Property("resolutionX", &SoftBodyComponent::resolutionX).Category(shape).Range(2, 32);
        b.Property("resolutionY", &SoftBodyComponent::resolutionY).Category(shape).Range(2, 32);
        b.Property("resolutionZ", &SoftBodyComponent::resolutionZ).Category(shape).Range(2, 32);
        b.Property("totalMass", &SoftBodyComponent::totalMass).Category(mat).Range(0.001, 1e6);
        b.Property("stiffness", &SoftBodyComponent::stiffness).Category(mat).Range(0.0, 1.0);
        b.Property("edgeCompliance", &SoftBodyComponent::edgeCompliance).Category(mat).Range(0.0, 1.0);
        b.Property("volumePreservation", &SoftBodyComponent::volumePreservation).Category(mat).Range(0.0, 1.0);
        b.Property("volumeCompliance", &SoftBodyComponent::volumeCompliance).Category(mat).Range(0.0, 1.0);
        b.Property("damping", &SoftBodyComponent::damping).Category(mat).Range(0.0, 1.0);
        b.Property("solverIterations", &SoftBodyComponent::solverIterations).Category(mat).Range(1, 64);
        b.Property("groundCollision", &SoftBodyComponent::groundCollision).Category(col);
        b.Property("groundY", &SoftBodyComponent::groundY).Category(col);
        b.Property("collideWithRigidBodies", &SoftBodyComponent::collideWithRigidBodies).Category(col);
        return b.Build();
    }();
    return info;
}

}  // namespace Luma
