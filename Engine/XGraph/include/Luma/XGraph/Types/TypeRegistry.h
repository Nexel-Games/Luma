#pragma once

#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "Luma/XGraph/Core/XGraphTypes.h"

namespace Luma::XGraph {

struct TypeDescriptor {
    std::string id;                // e.g. "Bool", "Int32", "Vector3", "ActorRef"
    std::string displayName;
    std::string category;          // "Primitive", "Math", "Object", "Asset", "Handle", "Special"
    std::string parentTypeId;      // e.g. "CharacterRef" -> "PawnRef" -> "ActorRef" -> "ObjectRef"
    ColorRGBA pinColor = ColorRGBA::RGB(180, 180, 180);
    std::string iconId;            // e.g. "xg/pin_bool"
    std::string unitLabel;         // e.g. "s", "deg", "rad", "Hz"
    bool isNumeric = false;
    bool isInteger = false;
    bool isFloating = false;
    bool isReference = false;
    bool isObjectRef = false;
    bool isAssetRef = false;
    bool isClassRef = false;
    bool isExec = false;
    bool isWildcard = false;
};

struct ParsedTypeSpec {
    std::string baseTypeId = "Any";
    ContainerKind containerKind = ContainerKind::None;
    std::string keyTypeId;         // for Map<K,V>
    std::string genericParam;      // "T", "K", "V", "U", "Any", "Number"
    bool isOptional = false;       // trailing '?' or Optional<T>
    bool isVariadic = false;       // trailing '[N]'
};

class TypeRegistry {
public:
    TypeRegistry();

    void RegisterType(TypeDescriptor desc);
    const TypeDescriptor* FindType(std::string_view typeId) const;
    bool HasType(std::string_view typeId) const;
    std::vector<const TypeDescriptor*> AllTypes() const;

    // Inheritance & compatibility
    bool IsSubtypeOf(std::string_view childTypeId, std::string_view parentTypeId) const;
    bool IsNumericType(std::string_view typeId) const;
    bool IsWildcardType(std::string_view typeId) const;
    bool ArePinsCompatible(std::string_view outTypeId, ContainerKind outContainer,
                           std::string_view inTypeId, ContainerKind inContainer,
                           bool allowAutoConvert = true) const;

    ColorRGBA PinColorForType(std::string_view typeId) const;
    std::string IconForType(std::string_view typeId) const;

    // Parses registry signature types such as "Array<ActorRef>?", "Map<K,V>", "Then[N]".
    static ParsedTypeSpec ParseTypeString(std::string_view rawType);

    // Process-wide default type registry populated with all built-in Luma types.
    static TypeRegistry& Default();

private:
    void RegisterBuiltinTypes();

    std::unordered_map<std::string, TypeDescriptor> m_types;
    std::vector<std::string> m_order;
};

}  // namespace Luma::XGraph
