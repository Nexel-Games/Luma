#include "Luma/XGraph/Core/XGraphNode.h"

namespace Luma::XGraph {

PinInstance* NodeInstance::FindInput(PinId id) noexcept {
    for (auto& p : inputs) {
        if (p.pinId == id) return &p;
    }
    return nullptr;
}

const PinInstance* NodeInstance::FindInput(PinId id) const noexcept {
    for (const auto& p : inputs) {
        if (p.pinId == id) return &p;
    }
    return nullptr;
}

PinInstance* NodeInstance::FindOutput(PinId id) noexcept {
    for (auto& p : outputs) {
        if (p.pinId == id) return &p;
    }
    return nullptr;
}

const PinInstance* NodeInstance::FindOutput(PinId id) const noexcept {
    for (const auto& p : outputs) {
        if (p.pinId == id) return &p;
    }
    return nullptr;
}

PinInstance* NodeInstance::FindPin(PinId id) noexcept {
    if (auto* p = FindInput(id)) return p;
    return FindOutput(id);
}

const PinInstance* NodeInstance::FindPin(PinId id) const noexcept {
    if (const auto* p = FindInput(id)) return p;
    return FindOutput(id);
}

PinInstance* NodeInstance::FindPinByName(std::string_view name, PinDirection dir) noexcept {
    auto& list = (dir == PinDirection::Input) ? inputs : outputs;
    for (auto& p : list) {
        if (p.name == name) return &p;
    }
    return nullptr;
}

const PinInstance* NodeInstance::FindPinByName(std::string_view name, PinDirection dir) const noexcept {
    const auto& list = (dir == PinDirection::Input) ? inputs : outputs;
    for (const auto& p : list) {
        if (p.name == name) return &p;
    }
    return nullptr;
}

const SerialValue* NodeInstance::GetProperty(std::string_view id) const noexcept {
    auto it = properties.find(std::string(id));
    if (it == properties.end()) return nullptr;
    return &it->second;
}

void NodeInstance::SetProperty(std::string id, SerialValue value) {
    properties[std::move(id)] = std::move(value);
}

}  // namespace Luma::XGraph
