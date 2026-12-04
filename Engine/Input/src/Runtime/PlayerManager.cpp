#include "Luma/Input/Runtime/PlayerManager.h"

#include <algorithm>

namespace Luma::Input {

PlayerManager::PlayerManager(const InputActionAsset& asset, DeviceManager& devices,
                             InputSettings settings)
    : m_asset(&asset), m_devices(&devices), m_settings(settings) {}

int PlayerManager::AddPlayer(const std::vector<DeviceId>& devices) {
    Slot slot;
    slot.index = m_nextIndex++;
    slot.instance = std::make_unique<InputInstance>(*m_asset, *m_devices, m_settings);
    for (DeviceId d : devices) slot.instance->AssignDevice(d);
    const int index = slot.index;
    m_players.push_back(std::move(slot));
    Notify(index, true);
    return index;
}

void PlayerManager::RemovePlayer(int playerIndex) {
    auto it = std::find_if(m_players.begin(), m_players.end(),
                           [&](const Slot& s) { return s.index == playerIndex; });
    if (it == m_players.end()) return;
    m_players.erase(it);
    Notify(playerIndex, false);
}

InputInstance* PlayerManager::Player(int playerIndex) {
    for (Slot& s : m_players)
        if (s.index == playerIndex) return s.instance.get();
    return nullptr;
}

const InputInstance* PlayerManager::Player(int playerIndex) const {
    for (const Slot& s : m_players)
        if (s.index == playerIndex) return s.instance.get();
    return nullptr;
}

void PlayerManager::UpdateAll(InputTime now) {
    for (Slot& s : m_players) s.instance->Update(now);
}

u64 PlayerManager::Subscribe(Callback callback) {
    const u64 token = m_nextToken++;
    m_subscribers.push_back({token, std::move(callback)});
    return token;
}

void PlayerManager::Unsubscribe(u64 token) {
    m_subscribers.erase(
        std::remove_if(m_subscribers.begin(), m_subscribers.end(),
                       [&](const Subscriber& s) { return s.token == token; }),
        m_subscribers.end());
}

void PlayerManager::Notify(int index, bool joined) {
    auto subs = m_subscribers;
    for (const Subscriber& s : subs) s.cb(index, joined);
}

}  // namespace Luma::Input
