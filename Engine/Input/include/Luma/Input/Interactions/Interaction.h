#pragma once

#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "Luma/Input/Bindings/InputFeature.h"
#include "Luma/Input/Core/InputTypes.h"
#include "Luma/Input/Evaluation/ActionPhase.h"

// Interactions decide how a control's actuation over time activates an action
// (spec §18). They are stateful and time-based (wall-clock, never frame counts)
// and drive the action phase machine. Each update the runtime feeds the current
// actuation and time; the interaction returns the current phase plus the edges
// that occurred this update. Custom interactions register without touching core
// code (spec §18).

namespace Luma::Input {

struct InteractionInput {
    f32 actuation = 0.0f;    // scalar magnitude of the (processed) value
    InputTime time = 0.0;    // current input time (seconds)
    f32 pressPoint = 0.5f;   // actuation threshold for "pressed"
};

struct InteractionOutcome {
    ActionPhase phase = ActionPhase::Waiting;
    bool started = false;    // entered Started this update
    bool performed = false;  // performed this update (edge)
    bool canceled = false;   // canceled this update (edge)
};

class Interaction {
public:
    virtual ~Interaction() = default;
    virtual void Reset() = 0;
    virtual InteractionOutcome Update(const InteractionInput& in) = 0;
    virtual const char* Type() const = 0;

    // Toggle and similar interactions expose a latched logical state the runtime
    // uses as the action's value. Default: not a latched interaction.
    virtual bool HasLatchedState() const { return false; }
    virtual bool LatchedState() const { return false; }
};

class InteractionRegistry {
public:
    using Factory = std::function<std::unique_ptr<Interaction>(const InputFeature&)>;

    bool Register(std::string type, Factory factory);
    bool Has(std::string_view type) const;
    std::vector<std::string> Types() const;

    // Builds an interaction instance; nullptr for an unknown type.
    std::unique_ptr<Interaction> Build(const InputFeature& feature) const;
    std::unique_ptr<Interaction> Build(std::string_view type) const;

private:
    std::unordered_map<std::string, Factory> m_factories;
};

InteractionRegistry& Interactions();
usize RegisterBuiltinInteractions(InteractionRegistry& registry);

}  // namespace Luma::Input
