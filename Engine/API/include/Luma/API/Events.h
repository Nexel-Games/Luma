#pragma once

#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Luma/API/Context.h"
#include "Luma/API/Result.h"
#include "Luma/API/Types.h"

// Event API — a language-independent event registration and dispatch contract.
// Subsystems declare their event types with a payload type; gameplay subscribes
// and dispatches by event id. Subscriptions are RAII (a token unsubscribes on
// destruction) and can be released en masse when a scene is destroyed or the
// runtime shuts down. This is a reusable contract: future systems register
// their real events here (no fabricated physics/collision events are invented).

namespace Luma::API::EventApi {

using EventId = u64;

// Stable id for an event name (FNV-1a hash).
EventId Id(std::string_view name);

struct EventInfo {
    EventId id = 0;
    std::string name;
    ApiType payloadType = ApiType::Void;
    std::string description;
};

using Callback = std::function<void(ApiContext&, const ApiValue&)>;

class EventBus;

// RAII subscription. Move-only; unsubscribes when destroyed.
class Subscription {
public:
    Subscription() = default;
    Subscription(EventBus* bus, EventId event, u64 token)
        : m_bus(bus), m_event(event), m_token(token) {}
    Subscription(const Subscription&) = delete;
    Subscription& operator=(const Subscription&) = delete;
    Subscription(Subscription&& o) noexcept { *this = std::move(o); }
    Subscription& operator=(Subscription&& o) noexcept;
    ~Subscription();

    bool Active() const noexcept { return m_bus != nullptr && m_token != 0; }
    void Release();  // unsubscribe early

private:
    EventBus* m_bus = nullptr;
    EventId m_event = 0;
    u64 m_token = 0;
};

class EventBus {
public:
    // Declare an event type. Fails if the name is empty or already registered
    // with a different payload type.
    VoidResult Register(EventInfo info);
    const EventInfo* Find(EventId id) const;
    std::vector<EventInfo> Registered() const;

    // Subscribe to an event. `sceneId` (0 = any) scopes the subscription so it
    // can be dropped when that scene is destroyed. The event must be registered.
    Result<Subscription> Subscribe(EventId id, Callback cb, u64 sceneId = 0);

    // Dispatch to every live subscriber. The event must be registered and the
    // payload must match its declared type (Void accepts anything).
    VoidResult Dispatch(ApiContext& ctx, EventId id, const ApiValue& payload = {});

    usize SubscriberCount(EventId id) const;

    // Release every subscription belonging to a scene (scene destruction).
    usize ReleaseScene(u64 sceneId);
    // Release everything (runtime shutdown / plugin unload).
    void Clear();

    void Unsubscribe(EventId id, u64 token);  // used by Subscription

private:
    struct Sub {
        u64 token = 0;
        u64 sceneId = 0;
        Callback cb;
    };
    struct Entry {
        EventInfo info;
        std::vector<Sub> subs;
    };
    Entry* FindEntry(EventId id);
    const Entry* FindEntry(EventId id) const;

    std::vector<Entry> m_events;
    u64 m_nextToken = 1;
};

// The process-wide event bus.
EventBus& Bus();

}  // namespace Luma::API::EventApi
