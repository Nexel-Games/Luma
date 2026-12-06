#include "Luma/Input/Rebinding/BindingOverrides.h"

#include "Luma/Serialization/Json.h"

namespace Luma::Input {

SerialValue SaveBindingOverrides(const BindingOverrideMap& overrides) {
    SerialValue out = SerialValue::MakeObject();
    out["version"] = static_cast<i64>(kBindingOverridesVersion);
    SerialValue arr = SerialValue::MakeArray();
    for (const auto& [binding, path] : overrides) {
        SerialValue entry = SerialValue::MakeObject();
        entry["binding"] = binding.ToString();
        entry["path"] = path;
        arr.PushBack(std::move(entry));
    }
    out["overrides"] = std::move(arr);
    return out;
}

BindingOverrideMap LoadBindingOverrides(const SerialValue& value) {
    BindingOverrideMap out;
    const SerialValue* arr = value.Find("overrides");
    if (!arr || !arr->IsArray()) return out;
    for (const SerialValue& e : arr->Elements()) {
        if (!e.IsObject()) continue;
        const SerialValue* b = e.Find("binding");
        const SerialValue* p = e.Find("path");
        if (!b || !b->IsString() || !p || !p->IsString()) continue;
        const Guid id = Guid::FromString(b->AsString());
        if (!id.IsValid()) continue;  // malformed id: skip (spec §33 validation)
        out[id] = p->AsString();
    }
    return out;
}

std::string SaveBindingOverridesJson(const BindingOverrideMap& overrides) {
    return WriteJson(SaveBindingOverrides(overrides), /*pretty=*/true);
}

BindingOverrideMap LoadBindingOverridesJson(std::string_view json) {
    std::optional<SerialValue> parsed = ParseJson(json);
    if (!parsed) return {};
    return LoadBindingOverrides(*parsed);
}

}  // namespace Luma::Input
