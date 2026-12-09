#include "Luma/Input/Runtime/RuntimeInput.h"

#include "Luma/Input/Asset/InputActionAsset.h"
#include "Luma/Input/Runtime/InputInstance.h"

namespace Luma::Input {

void RuntimeInput::Register(i32 playerIndex, InputInstance* instance,
                            const InputActionAsset* asset) {
    if (instance == nullptr || asset == nullptr) return;
    for (Entry& e : m_players) {
        if (e.playerIndex == playerIndex) {
            e.instance = instance;
            e.asset = asset;
            return;
        }
    }
    m_players.push_back({playerIndex, instance, asset});
}

void RuntimeInput::Clear() { m_players.clear(); }

bool RuntimeInput::HasPlayer(i32 playerIndex) const { return Find(playerIndex) != nullptr; }

const RuntimeInput::Entry* RuntimeInput::Find(i32 playerIndex) const {
    for (const Entry& e : m_players)
        if (e.playerIndex == playerIndex) return &e;
    return nullptr;
}

InputValue RuntimeInput::ReadValue(i32 playerIndex, std::string_view action) const {
    const Entry* e = Find(playerIndex);
    if (e == nullptr) return {};
    for (const ActionMap& map : e->asset->maps) {
        if (!e->instance->IsMapEnabled(map.name)) continue;
        if (e->asset->FindAction(map.name, action) != nullptr)
            return e->instance->ReadValue(map.name, action);
    }
    return {};
}

bool RuntimeInput::IsPressed(i32 playerIndex, std::string_view action) const {
    const Entry* e = Find(playerIndex);
    if (e == nullptr) return false;
    for (const ActionMap& map : e->asset->maps) {
        if (!e->instance->IsMapEnabled(map.name)) continue;
        if (e->asset->FindAction(map.name, action) != nullptr)
            return e->instance->IsPressed(map.name, action);
    }
    return false;
}

RuntimeInput& ActiveInput() {
    static RuntimeInput instance;
    return instance;
}

}  // namespace Luma::Input
