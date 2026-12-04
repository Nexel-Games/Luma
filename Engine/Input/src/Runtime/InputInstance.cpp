#include "Luma/Input/Runtime/InputInstance.h"

#include <algorithm>

#include "Luma/Input/Composites/CompositeEvaluator.h"
#include "Luma/Input/Controls/ControlPath.h"
#include "Luma/Input/Devices/DeviceManager.h"
#include "Luma/Input/Devices/InputDevice.h"
#include "Luma/Input/Interactions/Interaction.h"
#include "Luma/Input/Processors/InputProcessor.h"

namespace Luma::Input {

namespace {
struct ControlRef {
    DeviceId device = DeviceId::Invalid;
    u32 control = 0;
    bool valid = false;
};
struct ResolvedPart {
    std::string name;
    std::string path;  // effective path (post-override)
    ControlRef ref;
};
struct BindingPlan {
    const InputBinding* binding = nullptr;
    BindingKind kind = BindingKind::Direct;
    std::string path;  // Direct effective path
    ControlRef direct;
    ProcessorFn procs;
    std::unique_ptr<CompositeEvaluator> composite;
    std::vector<ResolvedPart> parts;
    std::vector<std::unique_ptr<Interaction>> interactions;
};
}  // namespace

struct InputInstance::ActionState {
    const ActionMap* map = nullptr;
    const InputAction* action = nullptr;
    Guid mapId;
    Guid actionId;
    bool enabled = true;

    std::vector<BindingPlan> plans;
    ProcessorFn actionProcs;
    std::vector<std::unique_ptr<Interaction>> interactions;

    // Runtime state.
    InputValue value;
    InputValue previousValue;
    ActionPhase phase = ActionPhase::Waiting;
    ActionPhase previousPhase = ActionPhase::Waiting;
    InputTime startTime = 0.0;
    bool startedThisUpdate = false;
    bool performedThisUpdate = false;
    bool canceledThisUpdate = false;
    bool actuatedPrev = false;

    Guid activeBinding;
    DeviceId activeDevice = DeviceId::Invalid;
    u32 activeControl = 0;
    std::string activeInteraction;
};

namespace {

// Builds the processor chain for a feature list (empty -> identity).
ProcessorFn BuildProcs(const std::vector<InputFeature>& features) {
    return Processors().BuildChain(features);
}

std::vector<std::unique_ptr<Interaction>> BuildInteractions(
    const std::vector<InputFeature>& features) {
    std::vector<std::unique_ptr<Interaction>> out;
    for (const InputFeature& f : features)
        if (auto it = Interactions().Build(f)) out.push_back(std::move(it));
    return out;
}

}  // namespace

InputInstance::InputInstance(const InputActionAsset& asset, DeviceManager& devices,
                             InputSettings settings)
    : m_asset(&asset), m_devices(&devices), m_settings(settings) {
    // Build one ActionState per action, with binding plans and processors.
    for (const ActionMap& map : asset.maps) {
        for (const InputAction& action : map.actions) {
            auto st = std::make_unique<ActionState>();
            st->map = &map;
            st->action = &action;
            st->mapId = map.id;
            st->actionId = action.id;
            st->enabled = action.enabledByDefault;
            st->actionProcs = BuildProcs(action.processors);
            st->interactions = BuildInteractions(action.interactions);

            // Walk the flat binding list: a Composite consumes following parts.
            for (const InputBinding& b : action.bindings) {
                if (b.kind == BindingKind::CompositePart) continue;  // attached below
                BindingPlan plan;
                plan.binding = &b;
                plan.kind = b.kind;
                plan.procs = BuildProcs(b.processors);
                plan.interactions = BuildInteractions(b.interactions);
                if (b.kind == BindingKind::Composite) {
                    plan.composite = Composites().Build(b.compositeType, b.compositeParams);
                    for (const InputBinding& part : action.bindings) {
                        if (part.kind == BindingKind::CompositePart && part.parentId == b.id) {
                            ResolvedPart rp;
                            rp.name = part.partName;
                            rp.path = part.pathString;
                            plan.parts.push_back(std::move(rp));
                            // Remember the part binding id for override lookup by
                            // storing it in the path resolution step via binding.
                        }
                    }
                } else {
                    plan.path = b.pathString;
                }
                st->plans.push_back(std::move(plan));
            }

            m_byActionId[action.id] = st.get();
            m_actions.push_back(std::move(st));
        }
    }

    // Re-resolve controls whenever the device set changes (spec §6).
    m_deviceSub = m_devices->Subscribe(
        [this](DeviceId, DeviceChange) { ResolveBindings(); });
    ResolveBindings();
}

InputInstance::~InputInstance() {
    if (m_devices) m_devices->Unsubscribe(m_deviceSub);
}

namespace {
// Resolves a control path to a live control among allowed/connected devices.
ControlRef Resolve(DeviceManager& devices, const std::vector<DeviceId>& assigned,
                   std::string_view pathString) {
    ControlRef ref;
    const ControlPath path = ControlPath::Parse(pathString);
    if (!path.IsValid()) return ref;
    const auto allowed = [&](DeviceId id) {
        return assigned.empty() ||
               std::find(assigned.begin(), assigned.end(), id) != assigned.end();
    };
    for (InputDevice* d : devices.ConnectedDevices()) {
        if (!allowed(d->Id())) continue;
        if (!path.MatchesDevice(d->Type())) continue;
        const i32 index = d->FindControl(path.Control());
        if (index >= 0) {
            ref.device = d->Id();
            ref.control = static_cast<u32>(index);
            ref.valid = true;
            return ref;
        }
    }
    return ref;
}
}  // namespace

void InputInstance::ResolveBindings() {
    for (auto& st : m_actions) {
        for (BindingPlan& plan : st->plans) {
            if (plan.kind == BindingKind::Direct) {
                std::string path = plan.binding->pathString;
                auto ov = m_overrides.find(plan.binding->id);
                if (ov != m_overrides.end()) path = ov->second;
                plan.path = path;
                plan.direct = Resolve(*m_devices, m_assigned, path);
            } else if (plan.kind == BindingKind::Composite) {
                // Re-resolve each part (parts keep their own binding id for
                // override; look them up in the action's binding list).
                for (ResolvedPart& rp : plan.parts) {
                    std::string path = rp.path;
                    // Find the part binding to apply any override by its id.
                    for (const InputBinding& b : st->action->bindings) {
                        if (b.kind == BindingKind::CompositePart &&
                            b.parentId == plan.binding->id && b.partName == rp.name) {
                            auto ov = m_overrides.find(b.id);
                            if (ov != m_overrides.end()) path = ov->second;
                            else path = b.pathString;
                            break;
                        }
                    }
                    rp.path = path;
                    rp.ref = Resolve(*m_devices, m_assigned, path);
                }
            }
        }
    }
}

InputInstance::ActionState* InputInstance::Find(std::string_view map,
                                                std::string_view action) const {
    for (const auto& st : m_actions)
        if (st->map->name == map && st->action->name == action) return st.get();
    return nullptr;
}

// ------------------------------------------------------------- map activation
bool InputInstance::EnableMap(const Guid& mapId) {
    if (!m_asset->FindMap(mapId)) return false;
    if (std::find(m_activeMaps.begin(), m_activeMaps.end(), mapId) == m_activeMaps.end())
        m_activeMaps.push_back(mapId);
    return true;
}
bool InputInstance::EnableMap(std::string_view name) {
    const ActionMap* m = m_asset->FindMap(name);
    return m ? EnableMap(m->id) : false;
}
bool InputInstance::DisableMap(const Guid& mapId) {
    auto it = std::find(m_activeMaps.begin(), m_activeMaps.end(), mapId);
    if (it == m_activeMaps.end()) return false;
    m_activeMaps.erase(it);
    return true;
}
bool InputInstance::DisableMap(std::string_view name) {
    const ActionMap* m = m_asset->FindMap(name);
    return m ? DisableMap(m->id) : false;
}
bool InputInstance::SwitchMap(std::string_view name) {
    const ActionMap* m = m_asset->FindMap(name);
    if (!m) return false;
    m_activeMaps.clear();
    m_activeMaps.push_back(m->id);
    return true;
}
void InputInstance::DisableAllMaps() { m_activeMaps.clear(); }
bool InputInstance::IsMapEnabled(const Guid& mapId) const {
    return std::find(m_activeMaps.begin(), m_activeMaps.end(), mapId) != m_activeMaps.end();
}
bool InputInstance::IsMapEnabled(std::string_view name) const {
    const ActionMap* m = m_asset->FindMap(name);
    return m && IsMapEnabled(m->id);
}
std::vector<Guid> InputInstance::ActiveMaps() const { return m_activeMaps; }

// ------------------------------------------------------------------- devices
void InputInstance::AssignDevice(DeviceId id) {
    if (std::find(m_assigned.begin(), m_assigned.end(), id) == m_assigned.end())
        m_assigned.push_back(id);
    ResolveBindings();
}
void InputInstance::UnassignDevice(DeviceId id) {
    m_assigned.erase(std::remove(m_assigned.begin(), m_assigned.end(), id), m_assigned.end());
    ResolveBindings();
}
void InputInstance::ClearAssignedDevices() {
    m_assigned.clear();
    ResolveBindings();
}

// ------------------------------------------------------------------ overrides
void InputInstance::ApplyBindingOverride(const Guid& bindingId, std::string controlPath) {
    m_overrides[bindingId] = std::move(controlPath);
    ResolveBindings();
}
void InputInstance::RemoveBindingOverride(const Guid& bindingId) {
    m_overrides.erase(bindingId);
    ResolveBindings();
}
void InputInstance::ResetAllOverrides() {
    m_overrides.clear();
    ResolveBindings();
}
bool InputInstance::HasOverride(const Guid& bindingId) const {
    return m_overrides.find(bindingId) != m_overrides.end();
}
void InputInstance::LoadOverrides(std::unordered_map<Guid, std::string> overrides) {
    m_overrides = std::move(overrides);
    ResolveBindings();
}

// -------------------------------------------------------------------- update
namespace {
// Reads a control's current value from the device manager.
InputValue ReadControl(DeviceManager& devices, const ControlRef& ref) {
    if (!ref.valid) return {};
    InputDevice* d = devices.Find(ref.device);
    return d ? d->Read(ref.control) : InputValue{};
}
}  // namespace

void InputInstance::Update(InputTime now) {
    m_now = now;
    m_pendingEvents.clear();

    for (auto& st : m_actions) {
        st->previousValue = st->value;
        st->previousPhase = st->phase;
        st->startedThisUpdate = st->performedThisUpdate = st->canceledThisUpdate = false;

        const bool mapActive = IsMapEnabled(st->mapId);
        if (!mapActive || !st->enabled) {
            // Cancel an action that was active in a now-inactive map (spec §23).
            if (st->phase == ActionPhase::Started || st->phase == ActionPhase::Performed) {
                st->canceledThisUpdate = true;
                for (auto& it : st->interactions) it->Reset();
                for (auto& p : st->plans)
                    for (auto& it : p.interactions) it->Reset();
            }
            st->phase = ActionPhase::Disabled;
            st->value = InputValue::Bool(false);
            st->activeDevice = DeviceId::Invalid;
            continue;
        }

        // --- Evaluate every binding plan; arbitrate by actuation ------------
        InputValue best;
        f32 bestActuation = -1.0f;
        BindingPlan* bestPlan = nullptr;
        for (BindingPlan& plan : st->plans) {
            InputValue v;
            if (plan.kind == BindingKind::Direct) {
                v = plan.procs(ReadControl(*m_devices, plan.direct));
            } else if (plan.kind == BindingKind::Composite && plan.composite) {
                PartValues parts;
                parts.reserve(plan.parts.size());
                for (const ResolvedPart& rp : plan.parts)
                    parts.push_back({rp.name, ReadControl(*m_devices, rp.ref)});
                v = plan.procs(plan.composite->Evaluate(parts));
            }
            const f32 actuation = v.Magnitude();
            if (actuation > bestActuation) {
                bestActuation = actuation;
                best = v;
                bestPlan = &plan;
            }
        }

        // --- Action-level processors ----------------------------------------
        InputValue processed = st->actionProcs(best);
        const f32 actuation = processed.Magnitude();

        // --- Drive the phase via interactions or the default behavior -------
        const f32 pressPoint = m_settings.buttonPressPoint;
        std::vector<std::unique_ptr<Interaction>>* interactions = nullptr;
        if (bestPlan && !bestPlan->interactions.empty())
            interactions = &bestPlan->interactions;
        else if (!st->interactions.empty())
            interactions = &st->interactions;

        // Initial-state check (spec §23): when a map becomes active, a discrete
        // (Button) control that is already held must not immediately activate.
        // Continuous (Value/PassThrough) actions read their held value normally.
        const bool becomingActive = (st->previousPhase == ActionPhase::Disabled);
        if (becomingActive && !st->action->initialStateCheck &&
            st->action->type == ActionType::Button && actuation >= pressPoint) {
            st->actuatedPrev = true;
            if (interactions)
                for (auto& it : *interactions) {
                    it->Reset();
                    it->Update({actuation, now, pressPoint});  // prime "held", discard
                }
            st->phase = ActionPhase::Waiting;
            st->value = InputValue::Bool(false);
            st->previousValue = InputValue::Bool(false);
            if (bestPlan && bestActuation > 0.0f) st->activeBinding = bestPlan->binding->id;
            continue;  // no activation from the carried-over hold
        }

        ActionPhase newPhase = st->phase;
        bool started = false, performed = false, canceled = false;
        bool latchedValue = false;
        bool haveLatched = false;
        std::string interactionType;

        if (interactions) {
            InteractionInput in;
            in.actuation = actuation;
            in.time = now;
            in.pressPoint = pressPoint;
            ActionPhase combined = ActionPhase::Waiting;
            for (auto& it : *interactions) {
                InteractionOutcome o = it->Update(in);
                started |= o.started;
                performed |= o.performed;
                canceled |= o.canceled;
                if (static_cast<u8>(o.phase) > static_cast<u8>(combined)) {
                    combined = o.phase;
                    interactionType = it->Type();
                }
                if (it->HasLatchedState()) { haveLatched = true; latchedValue = it->LatchedState(); }
            }
            newPhase = combined;
        } else {
            // Default behavior by action type (spec §13).
            if (st->action->type == ActionType::Button) {
                const bool pressed = actuation >= pressPoint;
                if (pressed && !st->actuatedPrev) { started = performed = true; newPhase = ActionPhase::Performed; }
                else if (!pressed && st->actuatedPrev) { canceled = true; newPhase = ActionPhase::Waiting; }
                else newPhase = pressed ? ActionPhase::Performed : ActionPhase::Waiting;
                st->actuatedPrev = pressed;
            } else if (st->action->type == ActionType::Value) {
                const bool active = actuation > m_settings.valueActuation;
                if (active && !st->actuatedPrev) { started = true; newPhase = ActionPhase::Started; }
                if (active) { performed = true; newPhase = ActionPhase::Performed; }
                else if (!active && st->actuatedPrev) { canceled = true; newPhase = ActionPhase::Waiting; }
                st->actuatedPrev = active;
            } else {  // PassThrough
                const bool changed = !(processed == st->previousValue);
                if (changed) { performed = true; newPhase = ActionPhase::Performed; }
                else newPhase = ActionPhase::Waiting;
            }
        }

        // --- Commit value ---------------------------------------------------
        if (st->action->valueType == InputValueType::Bool) {
            const bool on = haveLatched ? latchedValue
                                        : (newPhase == ActionPhase::Performed ||
                                           (interactions == nullptr && actuation >= pressPoint));
            st->value = InputValue::Bool(on);
        } else {
            st->value = processed;
        }

        // --- Phase bookkeeping, start time, active control ------------------
        if ((st->previousPhase == ActionPhase::Waiting ||
             st->previousPhase == ActionPhase::Disabled) &&
            (newPhase == ActionPhase::Started || newPhase == ActionPhase::Performed)) {
            st->startTime = now;
        }
        st->phase = newPhase;
        st->startedThisUpdate = started;
        st->performedThisUpdate = performed;
        st->canceledThisUpdate = canceled;
        st->activeInteraction = interactionType;
        if (bestPlan && bestActuation > 0.0f) {
            st->activeBinding = bestPlan->binding->id;
            if (bestPlan->kind == BindingKind::Direct) {
                st->activeDevice = bestPlan->direct.device;
                st->activeControl = bestPlan->direct.control;
            } else if (!bestPlan->parts.empty()) {
                st->activeDevice = bestPlan->parts.front().ref.device;
            }
        }

        // --- Queue events for edges -----------------------------------------
        auto emit = [&](ActionPhase phase) {
            ActionEvent e;
            e.instance = this;
            e.mapId = st->mapId;
            e.actionId = st->actionId;
            e.mapName = st->map->name;
            e.actionName = st->action->name;
            e.phase = phase;
            e.value = st->value;
            e.bindingId = st->activeBinding;
            e.device = st->activeDevice;
            e.control = st->activeControl;
            e.time = now;
            e.interaction = interactionType;
            m_pendingEvents.push_back(std::move(e));
        };
        if (started) emit(ActionPhase::Started);
        if (performed) emit(ActionPhase::Performed);
        if (canceled) emit(ActionPhase::Canceled);
    }

    DispatchEvents();
}

void InputInstance::DispatchEvents() {
    if (m_pendingEvents.empty() || m_subscribers.empty()) return;
    auto subs = m_subscribers;  // copy: a callback may (un)subscribe
    for (const ActionEvent& e : m_pendingEvents)
        for (const Subscriber& s : subs) s.cb(e);
}

// --------------------------------------------------------------------- polling
InputValue InputInstance::ReadValue(std::string_view map, std::string_view action) const {
    ActionState* st = Find(map, action);
    return st ? st->value : InputValue{};
}
bool InputInstance::ReadBool(std::string_view map, std::string_view action) const {
    return ReadValue(map, action).ReadBool(m_settings.buttonPressPoint);
}
f32 InputInstance::ReadFloat(std::string_view map, std::string_view action) const {
    return ReadValue(map, action).ReadFloat();
}
Math::Vec2 InputInstance::ReadVector2(std::string_view map, std::string_view action) const {
    return ReadValue(map, action).ReadVector2();
}
Math::Vec3 InputInstance::ReadVector3(std::string_view map, std::string_view action) const {
    return ReadValue(map, action).ReadVector3();
}
bool InputInstance::IsActionEnabled(std::string_view map, std::string_view action) const {
    ActionState* st = Find(map, action);
    return st && st->enabled && IsMapEnabled(st->mapId);
}
bool InputInstance::IsPressed(std::string_view map, std::string_view action) const {
    ActionState* st = Find(map, action);
    return st && st->value.ReadBool(m_settings.buttonPressPoint);
}
bool InputInstance::WasPressedThisUpdate(std::string_view map, std::string_view action) const {
    ActionState* st = Find(map, action);
    if (!st) return false;
    return st->value.ReadBool(m_settings.buttonPressPoint) &&
           !st->previousValue.ReadBool(m_settings.buttonPressPoint);
}
bool InputInstance::WasReleasedThisUpdate(std::string_view map, std::string_view action) const {
    ActionState* st = Find(map, action);
    if (!st) return false;
    return !st->value.ReadBool(m_settings.buttonPressPoint) &&
           st->previousValue.ReadBool(m_settings.buttonPressPoint);
}
bool InputInstance::WasPerformedThisUpdate(std::string_view map, std::string_view action) const {
    ActionState* st = Find(map, action);
    return st && st->performedThisUpdate;
}
ActionPhase InputInstance::GetPhase(std::string_view map, std::string_view action) const {
    ActionState* st = Find(map, action);
    return st ? st->phase : ActionPhase::Disabled;
}
InputTime InputInstance::GetDuration(std::string_view map, std::string_view action) const {
    ActionState* st = Find(map, action);
    if (!st || st->phase == ActionPhase::Waiting || st->phase == ActionPhase::Disabled)
        return 0.0;
    return m_now - st->startTime;
}
DeviceId InputInstance::GetTriggeringDevice(std::string_view map, std::string_view action) const {
    ActionState* st = Find(map, action);
    return st ? st->activeDevice : DeviceId::Invalid;
}
bool InputInstance::SetActionEnabled(std::string_view map, std::string_view action, bool enabled) {
    ActionState* st = Find(map, action);
    if (!st) return false;
    st->enabled = enabled;
    return true;
}

// ---------------------------------------------------------------------- events
u64 InputInstance::Subscribe(ActionCallback callback) {
    const u64 token = m_nextToken++;
    m_subscribers.push_back({token, std::move(callback)});
    return token;
}
void InputInstance::Unsubscribe(u64 token) {
    m_subscribers.erase(
        std::remove_if(m_subscribers.begin(), m_subscribers.end(),
                       [&](const Subscriber& s) { return s.token == token; }),
        m_subscribers.end());
}

}  // namespace Luma::Input
