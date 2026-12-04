#pragma once

#include <functional>
#include <memory>
#include <vector>

#include "Luma/Input/Core/InputTypes.h"
#include "Luma/Input/Runtime/InputInstance.h"

namespace Luma::Input {

class DeviceManager;

// Local multi-user input (spec §26). Owns one independent InputInstance per
// player slot, each paired to its own devices, so multiple local players share
// one Input Action Asset without sharing runtime state (spec §22). No
// networking — purely local (spec §26). Join/leave notifications let a game
// react to players connecting.

class PlayerManager {
public:
    using Callback = std::function<void(int playerIndex, bool joined)>;

    PlayerManager(const InputActionAsset& asset, DeviceManager& devices,
                  InputSettings settings = {});

    // Adds a player paired to `devices` (empty = reads all devices). Returns the
    // new player's index and notifies subscribers.
    int AddPlayer(const std::vector<DeviceId>& devices = {});
    void RemovePlayer(int playerIndex);

    InputInstance* Player(int playerIndex);
    const InputInstance* Player(int playerIndex) const;
    usize PlayerCount() const noexcept { return m_players.size(); }

    // Updates every player's instance at time `now`.
    void UpdateAll(InputTime now);

    u64 Subscribe(Callback callback);
    void Unsubscribe(u64 token);

private:
    void Notify(int index, bool joined);

    const InputActionAsset* m_asset;
    DeviceManager* m_devices;
    InputSettings m_settings;

    struct Slot {
        int index;
        std::unique_ptr<InputInstance> instance;
    };
    std::vector<Slot> m_players;
    int m_nextIndex = 0;

    struct Subscriber { u64 token; Callback cb; };
    std::vector<Subscriber> m_subscribers;
    u64 m_nextToken = 1;
};

}  // namespace Luma::Input
