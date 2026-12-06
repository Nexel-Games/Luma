#include "Luma/Input/Serialization/InputAssetSerializer.h"

#include <fstream>
#include <sstream>
#include <unordered_set>

#include "Luma/Serialization/Json.h"

namespace Luma::Input {

InputValueType InputValueTypeFromString(std::string_view s) noexcept {
    if (s == "Bool") return InputValueType::Bool;
    if (s == "Float") return InputValueType::Float;
    if (s == "Vector2") return InputValueType::Vector2;
    if (s == "Vector3") return InputValueType::Vector3;
    return InputValueType::None;
}

namespace {

// --- Write helpers ---------------------------------------------------------
SerialValue GuidField(const Guid& g) { return SerialValue(g.ToString()); }

SerialValue ParamsToSerial(const std::vector<FeatureParam>& params) {
    SerialValue out = SerialValue::MakeObject();
    for (const FeatureParam& p : params) {
        switch (p.kind) {
            case FeatureParam::Kind::Number: out[p.name] = p.number; break;
            case FeatureParam::Kind::Bool: out[p.name] = p.flag; break;
            case FeatureParam::Kind::String: out[p.name] = p.text; break;
        }
    }
    return out;
}

SerialValue FeatureToSerial(const InputFeature& f) {
    SerialValue out = SerialValue::MakeObject();
    out["type"] = f.type;
    out["params"] = ParamsToSerial(f.params);
    return out;
}

SerialValue FeatureListToSerial(const std::vector<InputFeature>& features) {
    SerialValue arr = SerialValue::MakeArray();
    for (const InputFeature& f : features) arr.PushBack(FeatureToSerial(f));
    return arr;
}

SerialValue BindingToSerial(const InputBinding& b) {
    SerialValue out = SerialValue::MakeObject();
    out["id"] = GuidField(b.id);
    out["name"] = b.name;
    out["kind"] = ToString(b.kind);
    if (!b.pathString.empty()) out["path"] = b.pathString;
    if (!b.compositeType.empty()) out["compositeType"] = b.compositeType;
    if (!b.compositeParams.empty()) out["compositeParams"] = ParamsToSerial(b.compositeParams);
    if (!b.partName.empty()) out["partName"] = b.partName;
    if (b.parentId.IsValid()) out["parentId"] = GuidField(b.parentId);
    if (!b.groups.empty()) out["groups"] = b.groups;
    out["enabled"] = b.enabled;
    if (!b.interactions.empty()) out["interactions"] = FeatureListToSerial(b.interactions);
    if (!b.processors.empty()) out["processors"] = FeatureListToSerial(b.processors);
    return out;
}

SerialValue ActionToSerial(const InputAction& a) {
    SerialValue out = SerialValue::MakeObject();
    out["id"] = GuidField(a.id);
    out["name"] = a.name;
    out["actionType"] = ToString(a.type);
    out["valueType"] = ToString(a.valueType);
    out["enabledByDefault"] = a.enabledByDefault;
    out["initialStateCheck"] = a.initialStateCheck;
    if (!a.interactions.empty()) out["interactions"] = FeatureListToSerial(a.interactions);
    if (!a.processors.empty()) out["processors"] = FeatureListToSerial(a.processors);
    SerialValue bindings = SerialValue::MakeArray();
    for (const InputBinding& b : a.bindings) bindings.PushBack(BindingToSerial(b));
    out["bindings"] = std::move(bindings);
    return out;
}

SerialValue MapToSerial(const ActionMap& m) {
    SerialValue out = SerialValue::MakeObject();
    out["id"] = GuidField(m.id);
    out["name"] = m.name;
    SerialValue actions = SerialValue::MakeArray();
    for (const InputAction& a : m.actions) actions.PushBack(ActionToSerial(a));
    out["actions"] = std::move(actions);
    return out;
}

SerialValue SchemeToSerial(const ControlScheme& s) {
    SerialValue out = SerialValue::MakeObject();
    out["id"] = GuidField(s.id);
    out["name"] = s.name;
    out["bindingGroup"] = s.bindingGroup;
    SerialValue devices = SerialValue::MakeArray();
    for (const SchemeDevice& d : s.devices) {
        SerialValue dv = SerialValue::MakeObject();
        dv["layout"] = d.layout.empty() ? std::string(DeviceLayoutName(d.type)) : d.layout;
        dv["optional"] = d.optional;
        devices.PushBack(std::move(dv));
    }
    out["devices"] = std::move(devices);
    return out;
}

// --- Read helpers ----------------------------------------------------------
std::string Str(const SerialValue& v, std::string_view key, std::string def = {}) {
    const SerialValue* f = v.Find(key);
    return (f && f->IsString()) ? f->AsString() : std::move(def);
}
bool Bool(const SerialValue& v, std::string_view key, bool def) {
    const SerialValue* f = v.Find(key);
    return (f && f->IsBool()) ? f->AsBool() : def;
}

// Reads a guid field; generates a fresh one (and flags) when missing/invalid so
// every element always has a usable stable id (spec §10 stable identifiers).
Guid ReadGuid(const SerialValue& v, std::string_view key, bool& generated) {
    const SerialValue* f = v.Find(key);
    if (f && f->IsString()) {
        Guid g = Guid::FromString(f->AsString());
        if (g.IsValid()) { generated = false; return g; }
    }
    generated = true;
    return Guid::Generate();
}

std::vector<FeatureParam> ParamsFromSerial(const SerialValue* obj) {
    std::vector<FeatureParam> out;
    if (obj && obj->IsObject()) {
        for (const auto& [name, val] : obj->Members()) {
            if (val.IsBool()) out.push_back(FeatureParam::Flag(name, val.AsBool()));
            else if (val.IsString()) out.push_back(FeatureParam::Str(name, val.AsString()));
            else if (val.IsNumber()) out.push_back(FeatureParam::Num(name, val.AsFloat()));
        }
    }
    return out;
}

InputFeature FeatureFromSerial(const SerialValue& v) {
    InputFeature f;
    f.type = Str(v, "type");
    f.params = ParamsFromSerial(v.Find("params"));
    return f;
}

std::vector<InputFeature> FeatureListFromSerial(const SerialValue* arr) {
    std::vector<InputFeature> out;
    if (arr && arr->IsArray())
        for (const SerialValue& e : arr->Elements())
            if (e.IsObject()) out.push_back(FeatureFromSerial(e));
    return out;
}

}  // namespace

SerialValue ToSerial(const InputActionAsset& asset) {
    SerialValue out = SerialValue::MakeObject();
    out["formatVersion"] = static_cast<i64>(kInputAssetFormatVersion);
    out["assetType"] = "InputActionAsset";
    out["name"] = asset.name;
    out["defaultActionMap"] = GuidField(asset.defaultActionMap);
    SerialValue maps = SerialValue::MakeArray();
    for (const ActionMap& m : asset.maps) maps.PushBack(MapToSerial(m));
    out["actionMaps"] = std::move(maps);
    SerialValue schemes = SerialValue::MakeArray();
    for (const ControlScheme& s : asset.schemes) schemes.PushBack(SchemeToSerial(s));
    out["controlSchemes"] = std::move(schemes);
    return out;
}

LoadResult FromSerial(const SerialValue& value) {
    LoadResult r;
    if (!value.IsObject()) {
        r.error = "Input asset root is not a JSON object (corrupted file)";
        return r;
    }

    // Version handling (spec §10 version compatibility).
    const SerialValue* ver = value.Find("formatVersion");
    if (!ver || !ver->IsNumber()) {
        r.warnings.push_back("missing formatVersion; assuming current");
    } else if (ver->AsInt() > static_cast<i64>(kInputAssetFormatVersion)) {
        r.warnings.push_back("asset formatVersion is newer than this build; "
                             "loading best-effort");
    }

    InputActionAsset& asset = r.asset;
    asset.name = Str(value, "name");

    // Track ids to detect duplicates (spec §10).
    std::unordered_set<Guid> seen;
    auto ensureUnique = [&](Guid& id, const char* what) {
        if (!seen.insert(id).second) {
            id = Guid::Generate();
            seen.insert(id);
            r.warnings.push_back(std::string("duplicate ") + what +
                                 " id; regenerated");
        }
    };

    const SerialValue* maps = value.Find("actionMaps");
    if (maps && maps->IsArray()) {
        for (const SerialValue& mv : maps->Elements()) {
            if (!mv.IsObject()) { r.warnings.push_back("skipped non-object action map"); continue; }
            ActionMap map;
            bool gen = false;
            map.id = ReadGuid(mv, "id", gen);
            if (gen) r.warnings.push_back("action map missing id; generated");
            ensureUnique(map.id, "action map");
            map.name = Str(mv, "name", "Map");

            const SerialValue* actions = mv.Find("actions");
            if (actions && actions->IsArray()) {
                for (const SerialValue& av : actions->Elements()) {
                    if (!av.IsObject()) continue;
                    InputAction action;
                    action.id = ReadGuid(av, "id", gen);
                    if (gen) r.warnings.push_back("action missing id; generated");
                    ensureUnique(action.id, "action");
                    action.name = Str(av, "name", "Action");
                    action.type = ActionTypeFromString(Str(av, "actionType", "Button"));
                    const std::string vt = Str(av, "valueType", "Bool");
                    action.valueType = InputValueTypeFromString(vt);
                    if (action.valueType == InputValueType::None) {
                        action.valueType = DefaultValueType(action.type);
                        r.warnings.push_back("action '" + action.name +
                                             "' had invalid valueType; defaulted");
                    }
                    action.enabledByDefault = Bool(av, "enabledByDefault", true);
                    action.initialStateCheck = Bool(av, "initialStateCheck", false);
                    action.interactions = FeatureListFromSerial(av.Find("interactions"));
                    action.processors = FeatureListFromSerial(av.Find("processors"));

                    const SerialValue* bindings = av.Find("bindings");
                    if (bindings && bindings->IsArray()) {
                        for (const SerialValue& bv : bindings->Elements()) {
                            if (!bv.IsObject()) continue;
                            InputBinding b;
                            b.id = ReadGuid(bv, "id", gen);
                            ensureUnique(b.id, "binding");
                            b.name = Str(bv, "name");
                            b.kind = BindingKindFromString(Str(bv, "kind", "Direct"));
                            b.pathString = Str(bv, "path");
                            b.compositeType = Str(bv, "compositeType");
                            b.compositeParams = ParamsFromSerial(bv.Find("compositeParams"));
                            b.partName = Str(bv, "partName");
                            bool pg = false;
                            const SerialValue* pid = bv.Find("parentId");
                            if (pid && pid->IsString())
                                b.parentId = ReadGuid(bv, "parentId", pg);
                            b.groups = Str(bv, "groups");
                            b.enabled = Bool(bv, "enabled", true);
                            b.interactions = FeatureListFromSerial(bv.Find("interactions"));
                            b.processors = FeatureListFromSerial(bv.Find("processors"));
                            if (b.kind != BindingKind::Composite && !b.pathString.empty() &&
                                !b.HasValidPath()) {
                                r.warnings.push_back("binding '" + b.name +
                                                     "' has an invalid control path: " +
                                                     b.pathString);
                            }
                            action.bindings.push_back(std::move(b));
                        }
                    }
                    map.actions.push_back(std::move(action));
                }
            }
            asset.maps.push_back(std::move(map));
        }
    }

    const SerialValue* schemes = value.Find("controlSchemes");
    if (schemes && schemes->IsArray()) {
        for (const SerialValue& sv : schemes->Elements()) {
            if (!sv.IsObject()) continue;
            ControlScheme scheme;
            bool gen = false;
            scheme.id = ReadGuid(sv, "id", gen);
            ensureUnique(scheme.id, "control scheme");
            scheme.name = Str(sv, "name", "Scheme");
            scheme.bindingGroup = Str(sv, "bindingGroup");
            const SerialValue* devs = sv.Find("devices");
            if (devs && devs->IsArray()) {
                for (const SerialValue& dv : devs->Elements()) {
                    if (!dv.IsObject()) continue;
                    SchemeDevice d;
                    d.layout = Str(dv, "layout");
                    d.type = DeviceTypeFromLayout(d.layout);
                    d.optional = Bool(dv, "optional", false);
                    scheme.devices.push_back(d);
                }
            }
            asset.schemes.push_back(std::move(scheme));
        }
    }

    // defaultActionMap resolves to an existing map, else the first.
    bool gen = false;
    asset.defaultActionMap = ReadGuid(value, "defaultActionMap", gen);
    if (!asset.FindMap(asset.defaultActionMap)) {
        auto fixes = asset.Normalize();
        for (auto& f : fixes) r.warnings.push_back(f);
    }

    r.ok = true;
    return r;
}

std::string SaveToJson(const InputActionAsset& asset) {
    return WriteJson(ToSerial(asset), /*pretty=*/true);
}

LoadResult LoadFromJson(std::string_view json) {
    LoadResult r;
    std::string err;
    std::optional<SerialValue> parsed = ParseJson(json, &err);
    if (!parsed) {
        r.error = "JSON parse error: " + err;
        return r;
    }
    return FromSerial(*parsed);
}

bool SaveToFile(const InputActionAsset& asset, const std::filesystem::path& path,
                std::string* error) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        if (error) *error = "cannot open for writing: " + path.string();
        return false;
    }
    const std::string json = SaveToJson(asset);
    out.write(json.data(), static_cast<std::streamsize>(json.size()));
    if (!out) {
        if (error) *error = "write failed: " + path.string();
        return false;
    }
    return true;
}

LoadResult LoadFromFile(const std::filesystem::path& path) {
    LoadResult r;
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        r.error = "cannot open: " + path.string();
        return r;
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    return LoadFromJson(ss.str());
}

}  // namespace Luma::Input
