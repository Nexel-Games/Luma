#include "Luma/API/Events.h"

#include <mutex>

namespace Luma::API::EventApi {
namespace {
std::mutex g_mutex;

u64 Fnv1a(std::string_view s) {
    u64 hash = 1469598103934665603ull;
    for (char c : s) {
        hash ^= static_cast<u64>(static_cast<unsigned char>(c));
        hash *= 1099511628211ull;
    }
    return hash;
}
}  // namespace

EventId Id(std::string_view name) { return Fnv1a(name); }

// --- Subscription ---------------------------------------------------------------

Subscription& Subscription::operator=(Subscription&& o) noexcept {
    if (this != &o) {
        Release();
        m_bus = o.m_bus;
        m_event = o.m_event;
        m_token = o.m_token;
        o.m_bus = nullptr;
        o.m_event = 0;
        o.m_token = 0;
    }
    return *this;
}

Subscription::~Subscription() { Release(); }

void Subscription::Release() {
    if (m_bus != nullptr && m_token != 0) {
        m_bus->Unsubscribe(m_event, m_token);
    }
    m_bus = nullptr;
    m_event = 0;
    m_token = 0;
}

// --- EventBus -------------------------------------------------------------------

EventBus::Entry* EventBus::FindEntry(EventId id) {
    for (Entry& e : m_events) {
        if (e.info.id == id) return &e;
    }
    return nullptr;
}

const EventBus::Entry* EventBus::FindEntry(EventId id) const {
    for (const Entry& e : m_events) {
        if (e.info.id == id) return &e;
    }
    return nullptr;
}

VoidResult EventBus::Register(EventInfo info) {
    if (info.name.empty()) {
        return VoidResult::Fail(Status::InvalidParameter, "An event needs a name");
    }
    if (info.id == 0) info.id = Id(info.name);
    std::lock_guard<std::mutex> lock(g_mutex);
    if (Entry* existing = FindEntry(info.id)) {
        if (existing->info.payloadType != info.payloadType) {
            return VoidResult::Fail(Status::AlreadyExists,
                                    "Event '" + info.name + "' already registered with a different "
                                                            "payload type");
        }
        return {};  // idempotent re-registration of the same event
    }
    m_events.push_back(Entry{std::move(info), {}});
    return {};
}

const EventInfo* EventBus::Find(EventId id) const {
    std::lock_guard<std::mutex> lock(g_mutex);
    const Entry* e = FindEntry(id);
    return e ? &e->info : nullptr;
}

std::vector<EventInfo> EventBus::Registered() const {
    std::lock_guard<std::mutex> lock(g_mutex);
    std::vector<EventInfo> out;
    out.reserve(m_events.size());
    for (const Entry& e : m_events) out.push_back(e.info);
    return out;
}

Result<Subscription> EventBus::Subscribe(EventId id, Callback cb, u64 sceneId) {
    if (!cb) {
        return Result<Subscription>::Fail(Status::InvalidParameter, "Subscription needs a callback");
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    Entry* e = FindEntry(id);
    if (e == nullptr) {
        return Result<Subscription>::Fail(Status::NotFound, "No event registered with that id");
    }
    const u64 token = m_nextToken++;
    e->subs.push_back(Sub{token, sceneId, std::move(cb)});
    return Subscription{this, id, token};
}

VoidResult EventBus::Dispatch(ApiContext& ctx, EventId id, const ApiValue& payload) {
    std::vector<Callback> toCall;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        Entry* e = FindEntry(id);
        if (e == nullptr) {
            return VoidResult::Fail(Status::NotFound, "No event registered with that id");
        }
        if (e->info.payloadType != ApiType::Void && payload.Type() != ApiType::Void &&
            payload.Type() != e->info.payloadType) {
            return VoidResult::Fail(Status::InvalidParameter,
                                    "Event '" + e->info.name + "' payload type mismatch");
        }
        toCall.reserve(e->subs.size());
        for (const Sub& s : e->subs) toCall.push_back(s.cb);
    }
    // Invoke outside the lock so a callback may (un)subscribe safely.
    for (Callback& cb : toCall) cb(ctx, payload);
    return {};
}

usize EventBus::SubscriberCount(EventId id) const {
    std::lock_guard<std::mutex> lock(g_mutex);
    const Entry* e = FindEntry(id);
    return e ? e->subs.size() : 0;
}

usize EventBus::ReleaseScene(u64 sceneId) {
    std::lock_guard<std::mutex> lock(g_mutex);
    usize removed = 0;
    for (Entry& e : m_events) {
        for (auto it = e.subs.begin(); it != e.subs.end();) {
            if (it->sceneId == sceneId) {
                it = e.subs.erase(it);
                ++removed;
            } else {
                ++it;
            }
        }
    }
    return removed;
}

void EventBus::Clear() {
    std::lock_guard<std::mutex> lock(g_mutex);
    for (Entry& e : m_events) e.subs.clear();
}

void EventBus::Unsubscribe(EventId id, u64 token) {
    std::lock_guard<std::mutex> lock(g_mutex);
    Entry* e = FindEntry(id);
    if (e == nullptr) return;
    for (auto it = e->subs.begin(); it != e->subs.end(); ++it) {
        if (it->token == token) {
            e->subs.erase(it);
            return;
        }
    }
}

EventBus& Bus() {
    static EventBus bus;
    return bus;
}

}  // namespace Luma::API::EventApi
