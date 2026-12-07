#pragma once

#include <functional>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

#include "Luma/Core/Types.h"
#include "Luma/Serialization/SerialValue.h"

// Lightweight compile-time-registered reflection. A type describes its fields
// once via a TypeBuilder; the engine can then generically serialize/deserialize
// instances (SerializeObject/DeserializeObject) and, later, drive a data-driven
// Inspector from the same metadata (category, tooltip, range, read-only).
//
// Registration for a type T is provided by specializing GetTypeInfo<T>() to
// return a built-once TypeInfo<T>. Field types are converted through
// SerialTraits<F>; arithmetic types, bool, enums and std::string work out of the
// box, and other types (e.g. math vectors) are supported by specializing
// SerialTraits for them near their definition.

namespace Luma {

// --- Field <-> SerialValue conversion (customization point) ---
template <class F, class = void>
struct SerialTraits {
    static SerialValue Write(const F& v) {
        if constexpr (std::is_same_v<F, bool>) {
            return SerialValue{v};
        } else if constexpr (std::is_enum_v<F>) {
            return SerialValue{static_cast<i64>(
                static_cast<std::underlying_type_t<F>>(v))};
        } else if constexpr (std::is_integral_v<F>) {
            return SerialValue{static_cast<i64>(v)};
        } else if constexpr (std::is_floating_point_v<F>) {
            return SerialValue{static_cast<f64>(v)};
        } else if constexpr (std::is_same_v<F, std::string>) {
            return SerialValue{v};
        } else {
            static_assert(sizeof(F) == 0,
                          "No SerialTraits<F> for this field type; specialize it.");
            return {};
        }
    }
    static void Read(const SerialValue& s, F& v) {
        if constexpr (std::is_same_v<F, bool>) {
            v = s.AsBool(v);
        } else if constexpr (std::is_enum_v<F>) {
            v = static_cast<F>(s.AsInt(
                static_cast<i64>(static_cast<std::underlying_type_t<F>>(v))));
        } else if constexpr (std::is_integral_v<F>) {
            v = static_cast<F>(s.AsInt(static_cast<i64>(v)));
        } else if constexpr (std::is_floating_point_v<F>) {
            v = static_cast<F>(s.AsFloat(static_cast<f64>(v)));
        } else if constexpr (std::is_same_v<F, std::string>) {
            v = s.AsString(v);
        } else {
            static_assert(sizeof(F) == 0,
                          "No SerialTraits<F> for this field type; specialize it.");
        }
    }
};

// Editor/serialization metadata attached to a property.
struct PropertyMeta {
    std::string displayName;               // UI label; empty = derived from the name
    std::string category;
    std::string tooltip;
    bool hasRange = false;
    f64 rangeMin = 0.0;
    f64 rangeMax = 0.0;
    bool readOnly = false;
    bool hidden = false;                   // saved, but not shown in the Inspector
    bool color = false;                    // a Vec3 holding a linear 0..1 RGB color
    std::vector<std::string> enumNames;    // integer/enum values 0..N-1, shown as a combo
};

// "degreesPerSecond" -> "Degrees Per Second", "ssaoRadius" -> "Ssao Radius",
// "castShadows" -> "Cast Shadows". Used when a property has no displayName.
std::string PrettyPropertyName(std::string_view name);

// Type-erased view of a reflected type: its name and each property's name and
// metadata, without the typed accessors. Runtime systems that only see a type
// through a registry (the component registry, the Inspector's reflection-driven
// drawer) use this; values travel as SerialValue through the owner's read/write.
class TypeInfoBase {
public:
    TypeInfoBase() = default;
    TypeInfoBase(const TypeInfoBase&) = default;
    TypeInfoBase(TypeInfoBase&&) noexcept = default;
    TypeInfoBase& operator=(const TypeInfoBase&) = default;
    TypeInfoBase& operator=(TypeInfoBase&&) noexcept = default;
    virtual ~TypeInfoBase() = default;

    const std::string& Name() const { return m_name; }
    virtual usize PropertyCount() const = 0;
    virtual const std::string& PropertyName(usize index) const = 0;
    virtual const PropertyMeta& PropertyMetaAt(usize index) const = 0;

    // Index of the property called `name`, or PropertyCount() if there is none.
    usize FindProperty(std::string_view name) const {
        const usize n = PropertyCount();
        for (usize i = 0; i < n; ++i) {
            if (PropertyName(i) == name) return i;
        }
        return n;
    }

    // Populated by TypeBuilder<T>.
    std::string m_name;
};

template <class T>
class TypeInfo final : public TypeInfoBase {
public:
    struct Property {
        std::string name;
        PropertyMeta meta;
        std::function<SerialValue(const T&)> get;
        std::function<void(T&, const SerialValue&)> set;
    };

    const std::vector<Property>& Properties() const { return m_props; }

    usize PropertyCount() const override { return m_props.size(); }
    const std::string& PropertyName(usize index) const override { return m_props[index].name; }
    const PropertyMeta& PropertyMetaAt(usize index) const override {
        return m_props[index].meta;
    }

    // Populated by TypeBuilder<T>.
    std::vector<Property> m_props;
};

template <class T>
class TypeBuilder {
public:
    explicit TypeBuilder(std::string typeName) {
        m_info.m_name = std::move(typeName);
    }

    template <class F>
    TypeBuilder& Property(std::string name, F T::*member) {
        typename TypeInfo<T>::Property p;
        p.name = std::move(name);
        p.get = [member](const T& obj) {
            return SerialTraits<F>::Write(obj.*member);
        };
        p.set = [member](T& obj, const SerialValue& s) {
            SerialTraits<F>::Read(s, obj.*member);
        };
        m_info.m_props.push_back(std::move(p));
        return *this;
    }

    // Fluent metadata applied to the most recently added property.
    TypeBuilder& Category(std::string c) {
        if (!m_info.m_props.empty()) m_info.m_props.back().meta.category = std::move(c);
        return *this;
    }
    TypeBuilder& Tooltip(std::string t) {
        if (!m_info.m_props.empty()) m_info.m_props.back().meta.tooltip = std::move(t);
        return *this;
    }
    TypeBuilder& Range(f64 lo, f64 hi) {
        if (!m_info.m_props.empty()) {
            auto& meta = m_info.m_props.back().meta;
            meta.hasRange = true;
            meta.rangeMin = lo;
            meta.rangeMax = hi;
        }
        return *this;
    }
    TypeBuilder& ReadOnly() {
        if (!m_info.m_props.empty()) m_info.m_props.back().meta.readOnly = true;
        return *this;
    }
    // Saved with the object but never shown as an Inspector row (internal or
    // legacy data, or data edited by a custom drawer / viewport tool).
    TypeBuilder& Hidden() {
        if (!m_info.m_props.empty()) m_info.m_props.back().meta.hidden = true;
        return *this;
    }
    TypeBuilder& DisplayName(std::string n) {
        if (!m_info.m_props.empty()) m_info.m_props.back().meta.displayName = std::move(n);
        return *this;
    }
    TypeBuilder& Color() {
        if (!m_info.m_props.empty()) m_info.m_props.back().meta.color = true;
        return *this;
    }
    TypeBuilder& Enum(std::vector<std::string> names) {
        if (!m_info.m_props.empty()) m_info.m_props.back().meta.enumNames = std::move(names);
        return *this;
    }

    TypeInfo<T> Build() { return std::move(m_info); }

private:
    TypeInfo<T> m_info;
};

// Specialize this per reflected type to return a built-once descriptor.
template <class T>
const TypeInfo<T>& GetTypeInfo();

// Generic serialize: every reflected property -> an object member (by name).
template <class T>
SerialValue SerializeObject(const T& obj) {
    SerialValue out = SerialValue::MakeObject();
    for (const auto& prop : GetTypeInfo<T>().Properties()) {
        out[prop.name] = prop.get(obj);
    }
    return out;
}

// Generic deserialize: present members overwrite fields; missing ones keep the
// instance's existing (default) value, so older files load forward-compatibly.
template <class T>
void DeserializeObject(const SerialValue& in, T& obj) {
    for (const auto& prop : GetTypeInfo<T>().Properties()) {
        if (const SerialValue* field = in.Find(prop.name)) {
            prop.set(obj, *field);
        }
    }
}

}  // namespace Luma
