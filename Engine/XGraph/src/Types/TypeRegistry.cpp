#include "Luma/XGraph/Types/TypeRegistry.h"

#include "Luma/XGraph/Types/TypeConversion.h"

namespace Luma::XGraph {

TypeRegistry::TypeRegistry() {
    RegisterBuiltinTypes();
}

void TypeRegistry::RegisterType(TypeDescriptor desc) {
    if (desc.id.empty()) return;
    bool existed = m_types.contains(desc.id);
    std::string id = desc.id;
    m_types[id] = std::move(desc);
    if (!existed) m_order.push_back(std::move(id));
}

const TypeDescriptor* TypeRegistry::FindType(std::string_view typeId) const {
    auto it = m_types.find(std::string(typeId));
    return it != m_types.end() ? &it->second : nullptr;
}

bool TypeRegistry::HasType(std::string_view typeId) const {
    return m_types.contains(std::string(typeId));
}

std::vector<const TypeDescriptor*> TypeRegistry::AllTypes() const {
    std::vector<const TypeDescriptor*> out;
    out.reserve(m_order.size());
    for (const auto& id : m_order) {
        if (auto it = m_types.find(id); it != m_types.end()) {
            out.push_back(&it->second);
        }
    }
    return out;
}

bool TypeRegistry::IsSubtypeOf(std::string_view childTypeId, std::string_view parentTypeId) const {
    if (childTypeId == parentTypeId) return true;
    if (parentTypeId == "Any") return true;
    std::string current(childTypeId);
    for (int depth = 0; depth < 16; ++depth) {
        const TypeDescriptor* desc = FindType(current);
        if (!desc || desc->parentTypeId.empty()) break;
        if (desc->parentTypeId == parentTypeId) return true;
        current = desc->parentTypeId;
    }
    return false;
}

bool TypeRegistry::IsNumericType(std::string_view typeId) const {
    if (typeId == "Number") return true;
    const TypeDescriptor* d = FindType(typeId);
    return d && d->isNumeric;
}

bool TypeRegistry::IsWildcardType(std::string_view typeId) const {
    if (typeId == "T" || typeId == "K" || typeId == "V" || typeId == "U" ||
        typeId == "Any" || typeId == "Dynamic" || typeId == "Number") {
        return true;
    }
    const TypeDescriptor* d = FindType(typeId);
    return d && d->isWildcard;
}

bool TypeRegistry::ArePinsCompatible(std::string_view outTypeId, ContainerKind outContainer,
                                     std::string_view inTypeId, ContainerKind inContainer,
                                     bool allowAutoConvert) const {
    // Exec must only connect to Exec
    if (outTypeId == "Exec" || inTypeId == "Exec") {
        return outTypeId == "Exec" && inTypeId == "Exec";
    }
    // Animation Pose must only connect to Pose
    if (outTypeId == "Pose" || inTypeId == "Pose") {
        return outTypeId == "Pose" && inTypeId == "Pose";
    }

    // Wildcards accept matching container kinds (or Any)
    if (IsWildcardType(inTypeId) || IsWildcardType(outTypeId)) {
        if (inTypeId == "Number" && !IsWildcardType(outTypeId) && !IsNumericType(outTypeId)) {
            return false;
        }
        if (outTypeId == "Number" && !IsWildcardType(inTypeId) && !IsNumericType(inTypeId)) {
            return false;
        }
        if (inContainer != ContainerKind::None && outContainer != ContainerKind::None &&
            inContainer != outContainer) {
            return false;
        }
        return true;
    }

    // A Get Action Value output is typed "ActionValue" but carries a concrete
    // Bool / Float / Vector2 / Vector3 at runtime (the input-query nodes emit the
    // value's natural shape), so let it drive any numeric, boolean or vector
    // input. The consuming node interprets the value — e.g. a Move Vector2 feeds
    // Add Movement Input's Direction — with no conversion needed.
    if (outTypeId == "ActionValue" && outContainer == ContainerKind::None &&
        inContainer == ContainerKind::None &&
        (inTypeId == "Bool" || IsNumericType(inTypeId) || inTypeId == "Vector2" ||
         inTypeId == "Vector3" || inTypeId == "Vector4")) {
        return true;
    }

    if (outContainer != inContainer) return false;
    if (outTypeId == inTypeId) return true;
    if (IsSubtypeOf(outTypeId, inTypeId)) return true;
    if (allowAutoConvert && TypeConversion::CanAutoConvert(outTypeId, inTypeId)) return true;
    return false;
}

ColorRGBA TypeRegistry::PinColorForType(std::string_view typeId) const {
    if (const auto* d = FindType(typeId)) return d->pinColor;
    if (typeId.ends_with("Ref")) return ColorRGBA::RGB(64, 168, 240);
    return ColorRGBA::RGB(180, 180, 180);
}

std::string TypeRegistry::IconForType(std::string_view typeId) const {
    if (const auto* d = FindType(typeId)) return d->iconId;
    return "xg/pin_data";
}

ParsedTypeSpec TypeRegistry::ParseTypeString(std::string_view rawType) {
    ParsedTypeSpec spec;
    std::string s(rawType);
    while (!s.empty() && s.front() == ' ') s.erase(s.begin());
    while (!s.empty() && s.back() == ' ') s.pop_back();
    if (s.empty() || s == "—") return spec;

    if (s.size() >= 3 && s.substr(s.size() - 3) == "[N]") {
        spec.isVariadic = true;
        s.resize(s.size() - 3);
    }
    if (!s.empty() && s.back() == '?') {
        spec.isOptional = true;
        s.pop_back();
    }

    auto parseTemplate = [&](std::string_view prefix, ContainerKind ck) -> bool {
        if (s.size() > prefix.size() + 2 && s.rfind(prefix, 0) == 0 && s[prefix.size()] == '<' && s.back() == '>') {
            std::string inner = s.substr(prefix.size() + 1, s.size() - prefix.size() - 2);
            spec.containerKind = ck;
            if (ck == ContainerKind::Map) {
                auto comma = inner.find(',');
                if (comma != std::string::npos) {
                    spec.keyTypeId = inner.substr(0, comma);
                    spec.baseTypeId = inner.substr(comma + 1);
                    while (!spec.keyTypeId.empty() && spec.keyTypeId.back() == ' ') spec.keyTypeId.pop_back();
                    while (!spec.baseTypeId.empty() && spec.baseTypeId.front() == ' ') spec.baseTypeId.erase(spec.baseTypeId.begin());
                } else {
                    spec.baseTypeId = inner;
                }
            } else {
                spec.baseTypeId = inner;
            }
            return true;
        }
        return false;
    };

    if (!parseTemplate("Array", ContainerKind::Array) &&
        !parseTemplate("Set", ContainerKind::Set) &&
        !parseTemplate("Map", ContainerKind::Map) &&
        !parseTemplate("Optional", ContainerKind::Optional)) {
        spec.baseTypeId = s;
    }

    if (spec.baseTypeId == "T" || spec.baseTypeId == "K" || spec.baseTypeId == "V" ||
        spec.baseTypeId == "U" || spec.baseTypeId == "Number" || spec.baseTypeId == "Any" ||
        spec.baseTypeId == "Dynamic") {
        spec.genericParam = spec.baseTypeId;
    }
    return spec;
}

TypeRegistry& TypeRegistry::Default() {
    static TypeRegistry instance;
    return instance;
}

void TypeRegistry::RegisterBuiltinTypes() {
    auto add = [&](std::string id, std::string cat, ColorRGBA col, std::string icon,
                   std::string parent = {}, bool num = false, bool isInt = false, bool isFlt = false,
                   bool isRef = false, bool isObj = false, bool isAsset = false,
                   bool isWild = false, std::string unit = {}) {
        TypeDescriptor d;
        d.id = id;
        d.displayName = id;
        d.category = std::move(cat);
        d.parentTypeId = std::move(parent);
        d.pinColor = col;
        d.iconId = std::move(icon);
        d.unitLabel = std::move(unit);
        d.isNumeric = num;
        d.isInteger = isInt;
        d.isFloating = isFlt;
        d.isReference = isRef;
        d.isObjectRef = isObj;
        d.isAssetRef = isAsset;
        d.isExec = (id == "Exec");
        d.isWildcard = isWild;
        RegisterType(std::move(d));
    };

    // Special
    add("Exec", "Special", ColorRGBA::RGB(245, 245, 245), "xg/pin_exec");
    add("Any", "Special", ColorRGBA::RGB(160, 160, 160), "xg/pin_wildcard", {}, false, false, false, false, false, false, true);
    add("Dynamic", "Special", ColorRGBA::RGB(160, 160, 160), "xg/pin_wildcard", {}, false, false, false, false, false, false, true);
    add("T", "Special", ColorRGBA::RGB(160, 160, 160), "xg/pin_wildcard", {}, false, false, false, false, false, false, true);
    add("K", "Special", ColorRGBA::RGB(160, 160, 160), "xg/pin_wildcard", {}, false, false, false, false, false, false, true);
    add("V", "Special", ColorRGBA::RGB(160, 160, 160), "xg/pin_wildcard", {}, false, false, false, false, false, false, true);
    add("U", "Special", ColorRGBA::RGB(160, 160, 160), "xg/pin_wildcard", {}, false, false, false, false, false, false, true);
    add("Number", "Special", ColorRGBA::RGB(142, 232, 160), "xg/pin_float", {}, true, false, false, false, false, false, true);
    add("Pose", "Animation", ColorRGBA::RGB(235, 195, 110), "xg/pin_pose");

    // Primitives
    add("Bool", "Primitive", ColorRGBA::RGB(196, 36, 36), "xg/pin_bool");
    add("Byte", "Primitive", ColorRGBA::RGB(38, 128, 118), "xg/pin_byte", {}, true, true);
    add("Int32", "Primitive", ColorRGBA::RGB(56, 212, 168), "xg/pin_int32", {}, true, true);
    add("Int64", "Primitive", ColorRGBA::RGB(116, 224, 178), "xg/pin_int64", {}, true, true);
    add("UInt64", "Primitive", ColorRGBA::RGB(116, 224, 178), "xg/pin_int64", {}, true, true);
    add("Float", "Primitive", ColorRGBA::RGB(142, 232, 92), "xg/pin_float", {}, true, false, true);
    add("Double", "Primitive", ColorRGBA::RGB(96, 214, 72), "xg/pin_double", {}, true, false, true);
    add("Seconds", "Primitive", ColorRGBA::RGB(142, 232, 92), "xg/pin_float", "Float", true, false, true, false, false, false, false, "s");
    add("Degrees", "Primitive", ColorRGBA::RGB(142, 232, 92), "xg/pin_float", "Float", true, false, true, false, false, false, false, "deg");
    add("Radians", "Primitive", ColorRGBA::RGB(142, 232, 92), "xg/pin_float", "Float", true, false, true, false, false, false, false, "rad");
    add("Hz", "Primitive", ColorRGBA::RGB(142, 232, 92), "xg/pin_float", "Float", true, false, true, false, false, false, false, "Hz");
    add("String", "Primitive", ColorRGBA::RGB(232, 74, 188), "xg/pin_string");
    add("Name", "Primitive", ColorRGBA::RGB(194, 122, 228), "xg/pin_name");
    add("Text", "Primitive", ColorRGBA::RGB(228, 128, 184), "xg/pin_text");
    add("Enum", "Primitive", ColorRGBA::RGB(42, 148, 134), "xg/pin_enum");

    // Math
    add("Vector2", "Math", ColorRGBA::RGB(232, 198, 48), "xg/pin_vector2");
    add("Vector3", "Math", ColorRGBA::RGB(242, 204, 42), "xg/pin_vector3");
    add("Vector4", "Math", ColorRGBA::RGB(236, 178, 52), "xg/pin_vector4");
    add("Rotator", "Math", ColorRGBA::RGB(154, 176, 238), "xg/pin_rotator");
    add("Quat", "Math", ColorRGBA::RGB(142, 166, 234), "xg/pin_quaternion");
    add("Transform", "Math", ColorRGBA::RGB(224, 114, 42), "xg/pin_transform");
    add("Mat4", "Math", ColorRGBA::RGB(224, 114, 42), "xg/pin_transform");
    add("Color", "Math", ColorRGBA::RGB(168, 224, 242), "xg/pin_color");
    add("LinearColor", "Math", ColorRGBA::RGB(184, 232, 248), "xg/pin_linear_color");
    add("Bounds3", "Math", ColorRGBA::RGB(218, 152, 74), "xg/pin_struct");
    add("RandomStream", "Math", ColorRGBA::RGB(108, 182, 232), "xg/pin_struct");

    // Object / Actor / Component hierarchy
    add("ObjectRef", "Object", ColorRGBA::RGB(56, 158, 238), "xg/pin_object", {}, false, false, false, true, true);
    add("ActorRef", "Object", ColorRGBA::RGB(56, 158, 238), "xg/pin_actor", "ObjectRef", false, false, false, true, true);
    add("PawnRef", "Object", ColorRGBA::RGB(56, 158, 238), "xg/pin_actor", "ActorRef", false, false, false, true, true);
    add("CharacterRef", "Object", ColorRGBA::RGB(56, 158, 238), "xg/pin_actor", "PawnRef", false, false, false, true, true);
    add("ControllerRef", "Object", ColorRGBA::RGB(56, 158, 238), "xg/pin_actor", "ActorRef", false, false, false, true, true);
    add("AIControllerRef", "Object", ColorRGBA::RGB(56, 158, 238), "xg/pin_actor", "ControllerRef", false, false, false, true, true);
    add("PlayerStateRef", "Object", ColorRGBA::RGB(56, 158, 238), "xg/pin_actor", "ActorRef", false, false, false, true, true);
    add("GameModeRef", "Object", ColorRGBA::RGB(56, 158, 238), "xg/pin_actor", "ActorRef", false, false, false, true, true);
    add("GameStateRef", "Object", ColorRGBA::RGB(56, 158, 238), "xg/pin_actor", "ActorRef", false, false, false, true, true);
    add("GameInstanceRef", "Object", ColorRGBA::RGB(56, 158, 238), "xg/pin_object", "ObjectRef", false, false, false, true, true);
    add("WorldRef", "Object", ColorRGBA::RGB(56, 158, 238), "xg/pin_object", "ObjectRef", false, false, false, true, true);
    add("LevelRef", "Object", ColorRGBA::RGB(56, 158, 238), "xg/pin_object", "ObjectRef", false, false, false, true, true);

    add("ComponentRef", "Object", ColorRGBA::RGB(72, 186, 242), "xg/pin_component", "ObjectRef", false, false, false, true, true);
    add("SceneComponentRef", "Object", ColorRGBA::RGB(72, 186, 242), "xg/pin_component", "ComponentRef", false, false, false, true, true);
    add("PrimitiveComponentRef", "Object", ColorRGBA::RGB(72, 186, 242), "xg/pin_component", "SceneComponentRef", false, false, false, true, true);
    add("MeshComponentRef", "Object", ColorRGBA::RGB(72, 186, 242), "xg/pin_component", "PrimitiveComponentRef", false, false, false, true, true);
    add("StaticMeshComponentRef", "Object", ColorRGBA::RGB(72, 186, 242), "xg/pin_component", "MeshComponentRef", false, false, false, true, true);
    add("SkeletalMeshComponentRef", "Object", ColorRGBA::RGB(72, 186, 242), "xg/pin_component", "MeshComponentRef", false, false, false, true, true);
    add("InstancedMeshComponentRef", "Object", ColorRGBA::RGB(72, 186, 242), "xg/pin_component", "MeshComponentRef", false, false, false, true, true);
    add("CameraComponentRef", "Object", ColorRGBA::RGB(72, 186, 242), "xg/pin_component", "SceneComponentRef", false, false, false, true, true);
    add("SpringArmComponentRef", "Object", ColorRGBA::RGB(72, 186, 242), "xg/pin_component", "SceneComponentRef", false, false, false, true, true);
    add("LightComponentRef", "Object", ColorRGBA::RGB(72, 186, 242), "xg/pin_component", "SceneComponentRef", false, false, false, true, true);
    add("PointLightComponentRef", "Object", ColorRGBA::RGB(72, 186, 242), "xg/pin_component", "LightComponentRef", false, false, false, true, true);
    add("SkyLightComponentRef", "Object", ColorRGBA::RGB(72, 186, 242), "xg/pin_component", "LightComponentRef", false, false, false, true, true);
    add("FogComponentRef", "Object", ColorRGBA::RGB(72, 186, 242), "xg/pin_component", "SceneComponentRef", false, false, false, true, true);
    add("AudioComponentRef", "Object", ColorRGBA::RGB(72, 186, 242), "xg/pin_component", "SceneComponentRef", false, false, false, true, true);
    add("MovementComponentRef", "Object", ColorRGBA::RGB(72, 186, 242), "xg/pin_component", "ComponentRef", false, false, false, true, true);
    add("PerceptionComponentRef", "Object", ColorRGBA::RGB(72, 186, 242), "xg/pin_component", "ComponentRef", false, false, false, true, true);
    add("SceneCaptureComponentRef", "Object", ColorRGBA::RGB(72, 186, 242), "xg/pin_component", "SceneComponentRef", false, false, false, true, true);
    add("PhysicsBodyRef", "Object", ColorRGBA::RGB(72, 186, 242), "xg/pin_component", "ComponentRef", false, false, false, true, true);
    add("VFXInstanceRef", "Object", ColorRGBA::RGB(72, 186, 242), "xg/pin_component", "ComponentRef", false, false, false, true, true);
    add("WidgetRef", "Object", ColorRGBA::RGB(72, 186, 242), "xg/pin_object", "ObjectRef", false, false, false, true, true);
    add("ButtonWidgetRef", "Object", ColorRGBA::RGB(72, 186, 242), "xg/pin_object", "WidgetRef", false, false, false, true, true);
    add("TextWidgetRef", "Object", ColorRGBA::RGB(72, 186, 242), "xg/pin_object", "WidgetRef", false, false, false, true, true);
    add("ImageWidgetRef", "Object", ColorRGBA::RGB(72, 186, 242), "xg/pin_object", "WidgetRef", false, false, false, true, true);
    add("ProgressBarRef", "Object", ColorRGBA::RGB(72, 186, 242), "xg/pin_object", "WidgetRef", false, false, false, true, true);

    // Assets / Classes / Interfaces / Delegates / Structs / Handles
    add("ClassRef", "Reference", ColorRGBA::RGB(132, 74, 212), "xg/pin_class", {}, false, false, false, true);
    add("InterfaceRef", "Reference", ColorRGBA::RGB(132, 74, 212), "xg/pin_interface", {}, false, false, false, true);
    add("AssetRef", "Asset", ColorRGBA::RGB(232, 148, 64), "xg/pin_asset", {}, false, false, false, true, false, true);
    add("SoftAssetRef", "Asset", ColorRGBA::RGB(232, 148, 64), "xg/pin_soft_ref", {}, false, false, false, true, false, true);
    add("TextureRef", "Asset", ColorRGBA::RGB(232, 148, 64), "xg/pin_texture", "AssetRef", false, false, false, true, false, true);
    add("MaterialRef", "Asset", ColorRGBA::RGB(232, 148, 64), "xg/pin_material", "AssetRef", false, false, false, true, false, true);
    add("MaterialInstanceRef", "Asset", ColorRGBA::RGB(232, 148, 64), "xg/pin_material", "MaterialRef", false, false, false, true, false, true);
    add("StaticMeshRef", "Asset", ColorRGBA::RGB(232, 148, 64), "xg/pin_asset", "AssetRef", false, false, false, true, false, true);
    add("SkeletalMeshRef", "Asset", ColorRGBA::RGB(232, 148, 64), "xg/pin_asset", "AssetRef", false, false, false, true, false, true);
    add("SoundRef", "Asset", ColorRGBA::RGB(232, 148, 64), "xg/pin_sound", "AssetRef", false, false, false, true, false, true);
    add("CurveRef", "Asset", ColorRGBA::RGB(232, 148, 64), "xg/pin_curve", "AssetRef", false, false, false, true, false, true);
    add("SplineRef", "Asset", ColorRGBA::RGB(232, 148, 64), "xg/pin_spline", "AssetRef", false, false, false, true, false, true);
    add("AnimationClipRef", "Asset", ColorRGBA::RGB(232, 148, 64), "xg/pin_asset", "AssetRef", false, false, false, true, false, true);
    add("MontageRef", "Asset", ColorRGBA::RGB(232, 148, 64), "xg/pin_asset", "AssetRef", false, false, false, true, false, true);
    add("InputActionRef", "Asset", ColorRGBA::RGB(232, 148, 64), "xg/pin_asset", "AssetRef", false, false, false, true, false, true);
    add("InputContextRef", "Asset", ColorRGBA::RGB(232, 148, 64), "xg/pin_asset", "AssetRef", false, false, false, true, false, true);
    add("VFXSystemRef", "Asset", ColorRGBA::RGB(232, 148, 64), "xg/pin_asset", "AssetRef", false, false, false, true, false, true);
    add("DelegateRef", "Special", ColorRGBA::RGB(224, 66, 86), "xg/pin_delegate");
    add("GameplayTag", "Struct", ColorRGBA::RGB(118, 178, 224), "xg/pin_tag");
    add("HitResult", "Struct", ColorRGBA::RGB(92, 134, 212), "xg/pin_struct");
    add("ActionValue", "Struct", ColorRGBA::RGB(92, 134, 212), "xg/pin_struct");
    add("Struct", "Struct", ColorRGBA::RGB(92, 134, 212), "xg/pin_struct");
    add("TimerHandle", "Handle", ColorRGBA::RGB(122, 168, 212), "xg/pin_handle");
    add("AudioHandle", "Handle", ColorRGBA::RGB(122, 168, 212), "xg/pin_handle");
    add("TaskHandle", "Handle", ColorRGBA::RGB(122, 168, 212), "xg/pin_handle");
    add("ConstraintHandle", "Handle", ColorRGBA::RGB(122, 168, 212), "xg/pin_handle");
}

}  // namespace Luma::XGraph
