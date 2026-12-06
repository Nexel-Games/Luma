#include "Luma/Settings/InputSettings.h"

#include <algorithm>
#include <cctype>

#include "Luma/Settings/SerialHelpers.h"

namespace Luma::Settings {

using namespace detail;

namespace {

std::vector<std::string> BuildKnownKeys() {
    std::vector<std::string> k;
    k.emplace_back("");  // None (unbound)
    for (char c = 'A'; c <= 'Z'; ++c) k.emplace_back(1, c);
    for (char c = '0'; c <= '9'; ++c) k.emplace_back(1, c);
    const char* const named[] = {
        "Space", "Enter", "Escape", "Tab", "Backspace", "Delete",
        "Left", "Right", "Up", "Down",
        "LeftShift", "RightShift", "LeftControl", "RightControl", "LeftAlt", "RightAlt",
        "F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10", "F11", "F12",
        "MouseLeft", "MouseRight", "MouseMiddle", "MouseButton4", "MouseButton5",
    };
    for (const char* n : named) k.emplace_back(n);
    return k;
}

std::string Trim(std::string s) {
    const auto notSpace = [](unsigned char c) { return !std::isspace(c); };
    s.erase(s.begin(), std::find_if(s.begin(), s.end(), notSpace));
    s.erase(std::find_if(s.rbegin(), s.rend(), notSpace).base(), s.end());
    return s;
}

}  // namespace

const std::vector<std::string>& KnownKeyTokens() {
    static const std::vector<std::string> k = BuildKnownKeys();
    return k;
}

bool IsKnownKeyToken(std::string_view token) {
    const auto& keys = KnownKeyTokens();
    return std::find(keys.begin(), keys.end(), token) != keys.end();
}

InputSettings::InputSettings() {
    actions = {
        {"Jump", "Space", ""},
        {"Fire", "MouseLeft", ""},
        {"AltFire", "MouseRight", ""},
        {"Interact", "E", ""},
        {"Sprint", "LeftShift", ""},
        {"Crouch", "LeftControl", ""},
        {"Reload", "R", ""},
        {"Menu", "Escape", ""},
    };
    axes = {
        {"MoveForward", "W", "S", 1.0f},
        {"MoveRight", "D", "A", 1.0f},
        {"MoveUp", "Space", "LeftControl", 1.0f},
    };
}

void Sanitize(InputSettings& s) {
    std::vector<InputAction> actions;
    for (InputAction& a : s.actions) {
        a.name = Trim(std::move(a.name));
        if (a.name.empty()) continue;
        if (std::any_of(actions.begin(), actions.end(),
                        [&](const InputAction& x) { return x.name == a.name; })) {
            continue;  // first binding of a name wins
        }
        actions.push_back(std::move(a));
    }
    s.actions = std::move(actions);

    std::vector<InputAxis> axes;
    for (InputAxis& a : s.axes) {
        a.name = Trim(std::move(a.name));
        if (a.name.empty()) continue;
        a.scale = ClampFinite(a.scale, -1000.0f, 1000.0f, 1.0f);
        if (std::any_of(axes.begin(), axes.end(),
                        [&](const InputAxis& x) { return x.name == a.name; })) {
            continue;
        }
        axes.push_back(std::move(a));
    }
    s.axes = std::move(axes);
}

SerialValue SaveInput(const InputSettings& s) {
    SerialValue out = SerialValue::MakeObject();
    SerialValue actions = SerialValue::MakeArray();
    for (const InputAction& a : s.actions) {
        SerialValue o = SerialValue::MakeObject();
        o["name"] = a.name;
        o["primary"] = a.primary;
        o["secondary"] = a.secondary;
        actions.PushBack(std::move(o));
    }
    out["actions"] = std::move(actions);
    SerialValue axes = SerialValue::MakeArray();
    for (const InputAxis& a : s.axes) {
        SerialValue o = SerialValue::MakeObject();
        o["name"] = a.name;
        o["positive"] = a.positive;
        o["negative"] = a.negative;
        o["scale"] = static_cast<f64>(a.scale);
        axes.PushBack(std::move(o));
    }
    out["axes"] = std::move(axes);
    return out;
}

InputSettings LoadInput(const SerialValue& section) {
    InputSettings s;
    const bool hasActions = section.IsObject() && section.Find("actions");
    const bool hasAxes = section.IsObject() && section.Find("axes");
    if (hasActions) {
        s.actions.clear();
        if (const SerialValue* arr = section.Find("actions"); arr->IsArray()) {
            for (const SerialValue& o : arr->Elements()) {
                InputAction a;
                a.name = ReadString(o, "name", "");
                a.primary = ReadString(o, "primary", "");
                a.secondary = ReadString(o, "secondary", "");
                s.actions.push_back(std::move(a));
            }
        }
    }
    if (hasAxes) {
        s.axes.clear();
        if (const SerialValue* arr = section.Find("axes"); arr->IsArray()) {
            for (const SerialValue& o : arr->Elements()) {
                InputAxis a;
                a.name = ReadString(o, "name", "");
                a.positive = ReadString(o, "positive", "");
                a.negative = ReadString(o, "negative", "");
                a.scale = ReadFloat(o, "scale", 1.0f);
                s.axes.push_back(std::move(a));
            }
        }
    }
    Sanitize(s);
    return s;
}

}  // namespace Luma::Settings
