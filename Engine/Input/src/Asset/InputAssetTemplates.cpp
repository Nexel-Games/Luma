#include "Luma/Input/Asset/InputAssetTemplates.h"

namespace Luma::Input {

const char* ToString(InputTemplate tmpl) noexcept {
    switch (tmpl) {
        case InputTemplate::Empty: return "Empty";
        case InputTemplate::BasicPlayer: return "Basic Player";
        case InputTemplate::Vehicle: return "Vehicle";
        case InputTemplate::UI: return "UI";
        case InputTemplate::Combined: return "Combined";
        case InputTemplate::Count: break;
    }
    return "Empty";
}

namespace {

InputAction& NewAction(ActionMap& map, std::string name, ActionType type,
                       InputValueType valueType) {
    InputAction a;
    a.id = Guid::Generate();
    a.name = std::move(name);
    a.type = type;
    a.valueType = valueType;
    map.actions.push_back(std::move(a));
    return map.actions.back();
}

void AddDirect(InputAction& action, std::string label, std::string path,
               std::string groups = {}) {
    InputBinding b;
    b.id = Guid::Generate();
    b.name = std::move(label);
    b.kind = BindingKind::Direct;
    b.pathString = std::move(path);
    b.groups = std::move(groups);
    action.bindings.push_back(std::move(b));
}

// Appends a 2D-vector composite (composite binding + 4 directional parts).
void Add2DComposite(InputAction& action, std::string label, const char* up,
                    const char* down, const char* left, const char* right,
                    std::string groups = {}) {
    InputBinding composite;
    composite.id = Guid::Generate();
    composite.name = std::move(label);
    composite.kind = BindingKind::Composite;
    composite.compositeType = "2DVector";
    composite.groups = groups;
    const Guid parent = composite.id;
    action.bindings.push_back(std::move(composite));

    auto part = [&](const char* name, const char* path) {
        InputBinding p;
        p.id = Guid::Generate();
        p.kind = BindingKind::CompositePart;
        p.partName = name;
        p.pathString = path;
        p.parentId = parent;
        p.groups = groups;
        action.bindings.push_back(std::move(p));
    };
    part("up", up);
    part("down", down);
    part("left", left);
    part("right", right);
}

ActionMap& NewMap(InputActionAsset& asset, std::string name) {
    return asset.AddMap(std::move(name));
}

void FillPlayer(ActionMap& map) {
    const std::string kbm = "KBM";
    const std::string pad = "Gamepad";
    InputAction& move = NewAction(map, "Move", ActionType::Value, InputValueType::Vector2);
    Add2DComposite(move, "WASD", "<Keyboard>/w", "<Keyboard>/s", "<Keyboard>/a",
                   "<Keyboard>/d", kbm);
    AddDirect(move, "Left Stick", "<Gamepad>/leftStick", pad);

    InputAction& look = NewAction(map, "Look", ActionType::Value, InputValueType::Vector2);
    AddDirect(look, "Mouse Delta", "<Mouse>/delta", kbm);
    AddDirect(look, "Right Stick", "<Gamepad>/rightStick", pad);

    InputAction& jump = NewAction(map, "Jump", ActionType::Button, InputValueType::Bool);
    AddDirect(jump, "Space", "<Keyboard>/space", kbm);
    AddDirect(jump, "Gamepad South", "<Gamepad>/buttonSouth", pad);

    InputAction& sprint = NewAction(map, "Sprint", ActionType::Button, InputValueType::Bool);
    AddDirect(sprint, "Left Shift", "<Keyboard>/leftShift", kbm);
    AddDirect(sprint, "Left Shoulder", "<Gamepad>/leftShoulder", pad);

    InputAction& crouch = NewAction(map, "Crouch", ActionType::Button, InputValueType::Bool);
    AddDirect(crouch, "Left Ctrl", "<Keyboard>/leftCtrl", kbm);
    AddDirect(crouch, "Right Stick Press", "<Gamepad>/rightStickPress", pad);

    InputAction& interact = NewAction(map, "Interact", ActionType::Button, InputValueType::Bool);
    AddDirect(interact, "E", "<Keyboard>/e", kbm);
    AddDirect(interact, "Gamepad West", "<Gamepad>/buttonWest", pad);
}

void FillVehicle(ActionMap& map) {
    const std::string kbm = "KBM";
    const std::string pad = "Gamepad";
    InputAction& steer = NewAction(map, "Steering", ActionType::Value, InputValueType::Float);
    InputBinding axis;
    axis.id = Guid::Generate();
    axis.name = "A/D Axis";
    axis.kind = BindingKind::Composite;
    axis.compositeType = "1DAxis";
    axis.groups = kbm;
    const Guid parent = axis.id;
    map.actions.back().bindings.push_back(std::move(axis));
    {
        InputBinding neg;
        neg.id = Guid::Generate();
        neg.kind = BindingKind::CompositePart;
        neg.partName = "negative";
        neg.pathString = "<Keyboard>/a";
        neg.parentId = parent;
        neg.groups = kbm;
        steer.bindings.push_back(std::move(neg));
        InputBinding pos;
        pos.id = Guid::Generate();
        pos.kind = BindingKind::CompositePart;
        pos.partName = "positive";
        pos.pathString = "<Keyboard>/d";
        pos.parentId = parent;
        pos.groups = kbm;
        steer.bindings.push_back(std::move(pos));
    }
    AddDirect(steer, "Left Stick X", "<Gamepad>/leftStick", pad);

    InputAction& accel = NewAction(map, "Accelerate", ActionType::Value, InputValueType::Float);
    AddDirect(accel, "W", "<Keyboard>/w", kbm);
    AddDirect(accel, "Right Trigger", "<Gamepad>/rightTrigger", pad);

    InputAction& brake = NewAction(map, "Brake", ActionType::Value, InputValueType::Float);
    AddDirect(brake, "S", "<Keyboard>/s", kbm);
    AddDirect(brake, "Left Trigger", "<Gamepad>/leftTrigger", pad);

    InputAction& handbrake = NewAction(map, "Handbrake", ActionType::Button, InputValueType::Bool);
    AddDirect(handbrake, "Space", "<Keyboard>/space", kbm);
    AddDirect(handbrake, "Gamepad East", "<Gamepad>/buttonEast", pad);

    InputAction& exit = NewAction(map, "Exit", ActionType::Button, InputValueType::Bool);
    AddDirect(exit, "F", "<Keyboard>/f", kbm);
    AddDirect(exit, "Gamepad North", "<Gamepad>/buttonNorth", pad);
}

void FillUI(ActionMap& map) {
    const std::string kbm = "KBM";
    const std::string pad = "Gamepad";
    InputAction& nav = NewAction(map, "Navigate", ActionType::Value, InputValueType::Vector2);
    Add2DComposite(nav, "Arrows", "<Keyboard>/upArrow", "<Keyboard>/downArrow",
                   "<Keyboard>/leftArrow", "<Keyboard>/rightArrow", kbm);
    AddDirect(nav, "D-Pad", "<Gamepad>/leftStick", pad);

    InputAction& submit = NewAction(map, "Submit", ActionType::Button, InputValueType::Bool);
    AddDirect(submit, "Enter", "<Keyboard>/enter", kbm);
    AddDirect(submit, "Gamepad South", "<Gamepad>/buttonSouth", pad);

    InputAction& cancel = NewAction(map, "Cancel", ActionType::Button, InputValueType::Bool);
    AddDirect(cancel, "Escape", "<Keyboard>/escape", kbm);
    AddDirect(cancel, "Gamepad East", "<Gamepad>/buttonEast", pad);

    InputAction& point = NewAction(map, "Point", ActionType::PassThrough, InputValueType::Vector2);
    AddDirect(point, "Mouse Position", "<Mouse>/position", kbm);

    InputAction& click = NewAction(map, "Click", ActionType::Button, InputValueType::Bool);
    AddDirect(click, "Left Button", "<Mouse>/leftButton", kbm);

    InputAction& scroll = NewAction(map, "Scroll", ActionType::PassThrough, InputValueType::Vector2);
    AddDirect(scroll, "Mouse Scroll", "<Mouse>/scroll", kbm);
}

void FillGlobal(ActionMap& map) {
    InputAction& pause = NewAction(map, "Pause", ActionType::Button, InputValueType::Bool);
    AddDirect(pause, "Escape", "<Keyboard>/escape", "KBM");
    AddDirect(pause, "Start", "<Gamepad>/start", "Gamepad");
    InputAction& screenshot = NewAction(map, "Screenshot", ActionType::Button, InputValueType::Bool);
    AddDirect(screenshot, "F12", "<Keyboard>/f12", "KBM");
}

void AddDefaultSchemes(InputActionAsset& asset) {
    ControlScheme kbm;
    kbm.id = Guid::Generate();
    kbm.name = "Keyboard and Mouse";
    kbm.bindingGroup = "KBM";
    kbm.devices.push_back({DeviceType::Keyboard, "Keyboard", false});
    kbm.devices.push_back({DeviceType::Mouse, "Mouse", false});
    asset.schemes.push_back(std::move(kbm));

    ControlScheme pad;
    pad.id = Guid::Generate();
    pad.name = "Gamepad";
    pad.bindingGroup = "Gamepad";
    pad.devices.push_back({DeviceType::Gamepad, "Gamepad", false});
    asset.schemes.push_back(std::move(pad));
}

}  // namespace

InputActionAsset BuildTemplate(InputTemplate tmpl, std::string name) {
    InputActionAsset asset;
    asset.name = std::move(name);

    switch (tmpl) {
        case InputTemplate::Empty:
            break;
        case InputTemplate::BasicPlayer: {
            FillPlayer(NewMap(asset, "Player"));
            AddDefaultSchemes(asset);
            break;
        }
        case InputTemplate::Vehicle: {
            FillVehicle(NewMap(asset, "Vehicle"));
            AddDefaultSchemes(asset);
            break;
        }
        case InputTemplate::UI: {
            FillUI(NewMap(asset, "UI"));
            AddDefaultSchemes(asset);
            break;
        }
        case InputTemplate::Combined: {
            FillPlayer(NewMap(asset, "Player"));
            FillVehicle(NewMap(asset, "Vehicle"));
            FillUI(NewMap(asset, "UI"));
            FillGlobal(NewMap(asset, "Global"));
            AddDefaultSchemes(asset);
            break;
        }
        case InputTemplate::Count: break;
    }

    if (!asset.maps.empty()) asset.defaultActionMap = asset.maps.front().id;
    return asset;
}

}  // namespace Luma::Input
