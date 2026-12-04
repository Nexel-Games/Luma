#include "Luma/Input/Devices/DeviceManager.h"

namespace Luma::Input {

DeviceId DeviceManager::Register(std::unique_ptr<InputDevice> device) {
    if (!device) return DeviceId::Invalid;
    const DeviceId id = static_cast<DeviceId>(m_nextId++);
    device->AssignId(id);
    device->SetConnected(true);
    m_devices.push_back(Entry{std::move(device)});
    Notify(id, DeviceChange::Registered);
    Notify(id, DeviceChange::Connected);
    return id;
}

void DeviceManager::Remove(DeviceId id) {
    for (auto it = m_devices.begin(); it != m_devices.end(); ++it) {
        if (it->device->Id() != id) continue;
        if (it->device->IsConnected()) Notify(id, DeviceChange::Disconnected);
        // Erase before the final notify so a subscriber cannot observe a
        // half-removed device, and cannot resolve a dangling pointer.
        m_devices.erase(it);
        Notify(id, DeviceChange::Removed);
        return;
    }
}

void DeviceManager::SetConnected(DeviceId id, bool connected, InputTime time) {
    InputDevice* device = Find(id);
    if (!device || device->IsConnected() == connected) return;
    device->SetConnected(connected);
    if (!connected) {
        // Clear state so no action is left stuck on a vanished control
        // (spec §6). The layout (and thus saved bindings) is preserved.
        device->ResetState(time);
        Notify(id, DeviceChange::Disconnected);
    } else {
        Notify(id, DeviceChange::Connected);
    }
}

InputDevice* DeviceManager::Find(DeviceId id) noexcept {
    for (Entry& e : m_devices)
        if (e.device->Id() == id) return e.device.get();
    return nullptr;
}

const InputDevice* DeviceManager::Find(DeviceId id) const noexcept {
    for (const Entry& e : m_devices)
        if (e.device->Id() == id) return e.device.get();
    return nullptr;
}

InputDevice* DeviceManager::First(DeviceType type) noexcept {
    for (Entry& e : m_devices)
        if (e.device->Type() == type && e.device->IsConnected())
            return e.device.get();
    return nullptr;
}

std::vector<InputDevice*> DeviceManager::Devices() {
    std::vector<InputDevice*> out;
    out.reserve(m_devices.size());
    for (Entry& e : m_devices) out.push_back(e.device.get());
    return out;
}

std::vector<const InputDevice*> DeviceManager::Devices() const {
    std::vector<const InputDevice*> out;
    out.reserve(m_devices.size());
    for (const Entry& e : m_devices) out.push_back(e.device.get());
    return out;
}

std::vector<InputDevice*> DeviceManager::ConnectedDevices() {
    std::vector<InputDevice*> out;
    for (Entry& e : m_devices)
        if (e.device->IsConnected()) out.push_back(e.device.get());
    return out;
}

void DeviceManager::BeginFrame() noexcept {
    for (Entry& e : m_devices)
        if (e.device->IsConnected()) e.device->BeginFrame();
}

u64 DeviceManager::Subscribe(Callback callback) {
    const u64 token = m_nextToken++;
    m_subscribers.push_back(Subscriber{token, std::move(callback)});
    return token;
}

void DeviceManager::Unsubscribe(u64 token) {
    for (auto it = m_subscribers.begin(); it != m_subscribers.end(); ++it) {
        if (it->token == token) {
            m_subscribers.erase(it);
            return;
        }
    }
}

void DeviceManager::Notify(DeviceId id, DeviceChange change) {
    // Copy the callback list so a subscriber that unsubscribes (or registers a
    // device) during dispatch cannot invalidate the iteration.
    auto subscribers = m_subscribers;
    for (const Subscriber& s : subscribers) s.callback(id, change);
}

}  // namespace Luma::Input
