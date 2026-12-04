// Implementations for the authoring data model (ActionType, InputFeature,
// InputBinding, InputAction, ActionMap, ControlScheme, InputActionAsset).
// Grouped in one translation unit because each is small and they share no
// per-file state; keeps the module file count proportional to the concepts.

#include "Luma/Input/Actions/ActionTypes.h"
#include "Luma/Input/Actions/InputAction.h"
#include "Luma/Input/ActionMaps/ActionMap.h"
#include "Luma/Input/Asset/InputActionAsset.h"
#include "Luma/Input/Bindings/InputBinding.h"
#include "Luma/Input/Bindings/InputFeature.h"
#include "Luma/Input/ControlSchemes/ControlScheme.h"

#include <algorithm>

namespace Luma::Input {

// ----------------------------------------------------------------- ActionType
const char* ToString(ActionType type) noexcept {
    switch (type) {
        case ActionType::Button: return "Button";
        case ActionType::Value: return "Value";
        case ActionType::PassThrough: return "PassThrough";
        case ActionType::Count: break;
    }
    return "Button";
}

ActionType ActionTypeFromString(std::string_view s) noexcept {
    if (s == "Value") return ActionType::Value;
    if (s == "PassThrough") return ActionType::PassThrough;
    return ActionType::Button;
}

// --------------------------------------------------------------- BindingKind
const char* ToString(BindingKind kind) noexcept {
    switch (kind) {
        case BindingKind::Direct: return "Direct";
        case BindingKind::Composite: return "Composite";
        case BindingKind::CompositePart: return "CompositePart";
        case BindingKind::Count: break;
    }
    return "Direct";
}

BindingKind BindingKindFromString(std::string_view s) noexcept {
    if (s == "Composite") return BindingKind::Composite;
    if (s == "CompositePart") return BindingKind::CompositePart;
    return BindingKind::Direct;
}

// -------------------------------------------------------------- InputFeature
const FeatureParam* InputFeature::Find(std::string_view name) const {
    for (const FeatureParam& p : params)
        if (p.name == name) return &p;
    return nullptr;
}

f64 InputFeature::GetNumber(std::string_view name, f64 def) const {
    const FeatureParam* p = Find(name);
    return p ? p->number : def;
}

bool InputFeature::GetFlag(std::string_view name, bool def) const {
    const FeatureParam* p = Find(name);
    return p ? p->flag : def;
}

std::string InputFeature::GetString(std::string_view name, std::string def) const {
    const FeatureParam* p = Find(name);
    return p ? p->text : std::move(def);
}

void InputFeature::SetNumber(std::string name, f64 v) {
    for (FeatureParam& p : params)
        if (p.name == name) { p.kind = FeatureParam::Kind::Number; p.number = v; return; }
    params.push_back(FeatureParam::Num(std::move(name), v));
}

void InputFeature::SetFlag(std::string name, bool v) {
    for (FeatureParam& p : params)
        if (p.name == name) { p.kind = FeatureParam::Kind::Bool; p.flag = v; return; }
    params.push_back(FeatureParam::Flag(std::move(name), v));
}

void InputFeature::SetString(std::string name, std::string v) {
    for (FeatureParam& p : params)
        if (p.name == name) { p.kind = FeatureParam::Kind::String; p.text = std::move(v); return; }
    params.push_back(FeatureParam::Str(std::move(name), std::move(v)));
}

// --------------------------------------------------------------- InputAction
InputBinding* InputAction::FindBinding(const Guid& bindingId) noexcept {
    for (InputBinding& b : bindings)
        if (b.id == bindingId) return &b;
    return nullptr;
}
const InputBinding* InputAction::FindBinding(const Guid& bindingId) const noexcept {
    for (const InputBinding& b : bindings)
        if (b.id == bindingId) return &b;
    return nullptr;
}

InputValueType DefaultValueType(ActionType type) noexcept {
    switch (type) {
        case ActionType::Button: return InputValueType::Bool;
        case ActionType::Value: return InputValueType::Float;
        case ActionType::PassThrough: return InputValueType::Float;
        case ActionType::Count: break;
    }
    return InputValueType::Bool;
}

bool IsBindingValueCompatible(InputValueType actionValue, ControlType controlType) noexcept {
    const InputValueType natural = NaturalValueType(controlType);
    if (actionValue == natural) return true;
    // A button/key can drive a Bool or a Float action (0/1); any scalar can feed
    // a Bool (threshold). Vector controls need a matching vector action or an
    // explicit processor — never silently reinterpreted (spec §14).
    switch (actionValue) {
        case InputValueType::Bool:
            return natural == InputValueType::Bool || natural == InputValueType::Float;
        case InputValueType::Float:
            return natural == InputValueType::Bool || natural == InputValueType::Float;
        case InputValueType::Vector2:
            return natural == InputValueType::Vector2;
        case InputValueType::Vector3:
            return natural == InputValueType::Vector3 || natural == InputValueType::Vector2;
        default: return false;
    }
}

// ------------------------------------------------------------------ ActionMap
InputAction* ActionMap::FindAction(std::string_view actionName) noexcept {
    for (InputAction& a : actions)
        if (a.name == actionName) return &a;
    return nullptr;
}
const InputAction* ActionMap::FindAction(std::string_view actionName) const noexcept {
    for (const InputAction& a : actions)
        if (a.name == actionName) return &a;
    return nullptr;
}
InputAction* ActionMap::FindAction(const Guid& actionId) noexcept {
    for (InputAction& a : actions)
        if (a.id == actionId) return &a;
    return nullptr;
}
const InputAction* ActionMap::FindAction(const Guid& actionId) const noexcept {
    for (const InputAction& a : actions)
        if (a.id == actionId) return &a;
    return nullptr;
}

// --------------------------------------------------------------- ControlScheme
bool ControlScheme::IsSatisfiedBy(const std::vector<DeviceType>& available) const {
    for (const SchemeDevice& d : devices) {
        if (d.optional) continue;
        if (std::find(available.begin(), available.end(), d.type) == available.end())
            return false;
    }
    return true;
}

usize ControlScheme::RequiredDeviceCount() const {
    usize n = 0;
    for (const SchemeDevice& d : devices)
        if (!d.optional) ++n;
    return n;
}

const ControlScheme* SelectControlScheme(const std::vector<ControlScheme>& schemes,
                                         const std::vector<DeviceType>& available) {
    const ControlScheme* best = nullptr;
    for (const ControlScheme& s : schemes) {
        if (!s.IsSatisfiedBy(available)) continue;
        if (!best || s.RequiredDeviceCount() > best->RequiredDeviceCount())
            best = &s;
    }
    return best;
}

// ------------------------------------------------------------ InputActionAsset
ActionMap* InputActionAsset::FindMap(std::string_view mapName) noexcept {
    for (ActionMap& m : maps)
        if (m.name == mapName) return &m;
    return nullptr;
}
const ActionMap* InputActionAsset::FindMap(std::string_view mapName) const noexcept {
    for (const ActionMap& m : maps)
        if (m.name == mapName) return &m;
    return nullptr;
}
ActionMap* InputActionAsset::FindMap(const Guid& mapId) noexcept {
    for (ActionMap& m : maps)
        if (m.id == mapId) return &m;
    return nullptr;
}
const ActionMap* InputActionAsset::FindMap(const Guid& mapId) const noexcept {
    for (const ActionMap& m : maps)
        if (m.id == mapId) return &m;
    return nullptr;
}

InputAction* InputActionAsset::FindAction(std::string_view mapName,
                                          std::string_view actionName) noexcept {
    ActionMap* m = FindMap(mapName);
    return m ? m->FindAction(actionName) : nullptr;
}
const InputAction* InputActionAsset::FindAction(std::string_view mapName,
                                                std::string_view actionName) const noexcept {
    const ActionMap* m = FindMap(mapName);
    return m ? m->FindAction(actionName) : nullptr;
}

ControlScheme* InputActionAsset::FindScheme(std::string_view schemeName) noexcept {
    for (ControlScheme& s : schemes)
        if (s.name == schemeName) return &s;
    return nullptr;
}

usize InputActionAsset::ActionCount() const noexcept {
    usize n = 0;
    for (const ActionMap& m : maps) n += m.actions.size();
    return n;
}

namespace {
// Produces a name not already used among `existing`, by appending " N".
std::string UniqueName(const std::string& base,
                       const std::vector<std::string>& existing) {
    auto taken = [&](const std::string& n) {
        return std::find(existing.begin(), existing.end(), n) != existing.end();
    };
    if (!taken(base)) return base;
    for (int i = 1; i < 100000; ++i) {
        std::string candidate = base + " " + std::to_string(i);
        if (!taken(candidate)) return candidate;
    }
    return base;
}
}  // namespace

ActionMap& InputActionAsset::AddMap(std::string mapName) {
    std::vector<std::string> names;
    names.reserve(maps.size());
    for (const ActionMap& m : maps) names.push_back(m.name);

    ActionMap map;
    map.id = Guid::Generate();
    map.name = UniqueName(mapName.empty() ? "New Map" : mapName, names);
    maps.push_back(std::move(map));
    if (!defaultActionMap.IsValid()) defaultActionMap = maps.back().id;
    return maps.back();
}

InputAction* InputActionAsset::AddAction(const Guid& mapId, std::string actionName,
                                         ActionType type, InputValueType valueType) {
    ActionMap* m = FindMap(mapId);
    if (!m) return nullptr;
    std::vector<std::string> names;
    names.reserve(m->actions.size());
    for (const InputAction& a : m->actions) names.push_back(a.name);

    InputAction action;
    action.id = Guid::Generate();
    action.name = UniqueName(actionName.empty() ? "New Action" : actionName, names);
    action.type = type;
    action.valueType = valueType;
    m->actions.push_back(std::move(action));
    return &m->actions.back();
}

std::vector<std::string> InputActionAsset::Normalize() {
    std::vector<std::string> fixes;
    if (!maps.empty() && !FindMap(defaultActionMap)) {
        defaultActionMap = maps.front().id;
        fixes.push_back("defaultActionMap did not reference an existing map; "
                        "reset to the first map");
    }
    return fixes;
}

}  // namespace Luma::Input
