#include <algorithm>

#include "Luma/Input/Interactions/Interaction.h"

// Built-in interactions (spec §18). Each implements real time-based runtime
// behavior; none is a label without logic (spec §18, §63). Timing uses the
// InputTime supplied each update, so results are frame-rate independent and
// deterministic under a ManualClock in tests.

namespace Luma::Input {

const char* ToString(ActionPhase phase) noexcept {
    switch (phase) {
        case ActionPhase::Disabled: return "Disabled";
        case ActionPhase::Waiting: return "Waiting";
        case ActionPhase::Started: return "Started";
        case ActionPhase::Performed: return "Performed";
        case ActionPhase::Canceled: return "Canceled";
        case ActionPhase::Count: break;
    }
    return "Waiting";
}

namespace {

bool Pressed(const InteractionInput& in) { return in.actuation >= in.pressPoint; }

// --- Press: fire on press, release, or both (spec §18) ---------------------
class PressInteraction final : public Interaction {
public:
    enum class Behavior { PressOnly, ReleaseOnly, PressAndRelease };
    explicit PressInteraction(Behavior b) : m_behavior(b) {}

    void Reset() override { m_wasPressed = false; m_phase = ActionPhase::Waiting; }

    InteractionOutcome Update(const InteractionInput& in) override {
        InteractionOutcome out;
        const bool pressed = Pressed(in);
        const bool pressEdge = pressed && !m_wasPressed;
        const bool releaseEdge = !pressed && m_wasPressed;
        m_wasPressed = pressed;

        if (pressEdge) {
            out.started = true;
            if (m_behavior == Behavior::PressOnly || m_behavior == Behavior::PressAndRelease) {
                out.performed = true;
                m_phase = ActionPhase::Performed;
            } else {
                m_phase = ActionPhase::Started;
            }
        } else if (releaseEdge) {
            if (m_behavior == Behavior::ReleaseOnly || m_behavior == Behavior::PressAndRelease) {
                out.performed = true;
                m_phase = ActionPhase::Performed;
            } else {
                out.canceled = true;
                m_phase = ActionPhase::Canceled;
            }
            m_phase = ActionPhase::Waiting;
        } else {
            // Steady state: hold Performed while pressed (press behaviors),
            // otherwise idle.
            if (pressed && m_phase == ActionPhase::Performed)
                m_phase = ActionPhase::Performed;
            else if (!pressed)
                m_phase = ActionPhase::Waiting;
        }
        out.phase = m_phase;
        return out;
    }
    const char* Type() const override { return "Press"; }

private:
    Behavior m_behavior;
    bool m_wasPressed = false;
    ActionPhase m_phase = ActionPhase::Waiting;
};

// --- Hold: perform after a sustained press (spec §18) ----------------------
class HoldInteraction final : public Interaction {
public:
    explicit HoldInteraction(InputTime duration) : m_duration(duration) {}

    void Reset() override { m_pressed = false; m_performed = false; m_phase = ActionPhase::Waiting; }

    InteractionOutcome Update(const InteractionInput& in) override {
        InteractionOutcome out;
        const bool pressed = Pressed(in);
        if (pressed && !m_pressed) {  // press edge
            m_pressed = true;
            m_performed = false;
            m_startTime = in.time;
            out.started = true;
            m_phase = ActionPhase::Started;
        } else if (!pressed && m_pressed) {  // release edge
            m_pressed = false;
            if (!m_performed) { out.canceled = true; m_phase = ActionPhase::Canceled; }
            m_phase = ActionPhase::Waiting;
        } else if (pressed && !m_performed) {
            if (in.time - m_startTime >= m_duration) {
                m_performed = true;
                out.performed = true;
                m_phase = ActionPhase::Performed;
            }
        }
        out.phase = m_phase;
        return out;
    }
    const char* Type() const override { return "Hold"; }

private:
    InputTime m_duration;
    bool m_pressed = false;
    bool m_performed = false;
    InputTime m_startTime = 0.0;
    ActionPhase m_phase = ActionPhase::Waiting;
};

// --- Tap: quick press + release within a window (spec §18) ------------------
class TapInteraction final : public Interaction {
public:
    explicit TapInteraction(InputTime maxDuration) : m_maxDuration(maxDuration) {}

    void Reset() override { m_pressed = false; m_phase = ActionPhase::Waiting; }

    InteractionOutcome Update(const InteractionInput& in) override {
        InteractionOutcome out;
        const bool pressed = Pressed(in);
        if (pressed && !m_pressed) {
            m_pressed = true;
            m_startTime = in.time;
            out.started = true;
            m_phase = ActionPhase::Started;
        } else if (!pressed && m_pressed) {
            m_pressed = false;
            if (in.time - m_startTime <= m_maxDuration) {
                out.performed = true;
                m_phase = ActionPhase::Performed;
            } else {
                out.canceled = true;
                m_phase = ActionPhase::Canceled;
            }
            m_phase = ActionPhase::Waiting;
        } else if (pressed && m_phase == ActionPhase::Started &&
                   in.time - m_startTime > m_maxDuration) {
            // Held too long to be a tap.
            m_pressed = true;
            out.canceled = true;
            m_phase = ActionPhase::Canceled;
        }
        out.phase = m_phase;
        return out;
    }
    const char* Type() const override { return "Tap"; }

private:
    InputTime m_maxDuration;
    bool m_pressed = false;
    InputTime m_startTime = 0.0;
    ActionPhase m_phase = ActionPhase::Waiting;
};

// --- Slow Tap: press held at least minDuration, then released (spec §18) ----
class SlowTapInteraction final : public Interaction {
public:
    explicit SlowTapInteraction(InputTime minDuration) : m_minDuration(minDuration) {}

    void Reset() override { m_pressed = false; m_phase = ActionPhase::Waiting; }

    InteractionOutcome Update(const InteractionInput& in) override {
        InteractionOutcome out;
        const bool pressed = Pressed(in);
        if (pressed && !m_pressed) {
            m_pressed = true;
            m_startTime = in.time;
            out.started = true;
            m_phase = ActionPhase::Started;
        } else if (!pressed && m_pressed) {
            m_pressed = false;
            if (in.time - m_startTime >= m_minDuration) {
                out.performed = true;
                m_phase = ActionPhase::Performed;
            } else {
                out.canceled = true;
                m_phase = ActionPhase::Canceled;
            }
            m_phase = ActionPhase::Waiting;
        }
        out.phase = m_phase;
        return out;
    }
    const char* Type() const override { return "SlowTap"; }

private:
    InputTime m_minDuration;
    bool m_pressed = false;
    InputTime m_startTime = 0.0;
    ActionPhase m_phase = ActionPhase::Waiting;
};

// --- Multi Tap: N taps within timing windows (spec §18) ---------------------
class MultiTapInteraction final : public Interaction {
public:
    MultiTapInteraction(int tapCount, InputTime maxTapDuration, InputTime maxTapInterval)
        : m_tapCount(std::max(1, tapCount)),
          m_maxTapDuration(maxTapDuration),
          m_maxTapInterval(maxTapInterval) {}

    void Reset() override {
        m_pressed = false; m_taps = 0; m_phase = ActionPhase::Waiting;
    }

    InteractionOutcome Update(const InteractionInput& in) override {
        InteractionOutcome out;
        const bool pressed = Pressed(in);

        // Between-tap interval timeout.
        if (!pressed && m_taps > 0 &&
            in.time - m_lastReleaseTime > m_maxTapInterval) {
            m_taps = 0;
            out.canceled = true;
            m_phase = ActionPhase::Waiting;
            out.phase = m_phase;
            return out;
        }

        if (pressed && !m_pressed) {  // press edge
            m_pressed = true;
            m_pressTime = in.time;
            if (m_taps == 0) { out.started = true; m_phase = ActionPhase::Started; }
        } else if (!pressed && m_pressed) {  // release edge
            m_pressed = false;
            if (in.time - m_pressTime <= m_maxTapDuration) {
                ++m_taps;
                m_lastReleaseTime = in.time;
                if (m_taps >= m_tapCount) {
                    out.performed = true;
                    m_phase = ActionPhase::Performed;
                    m_taps = 0;
                    m_phase = ActionPhase::Waiting;
                }
            } else {
                m_taps = 0;
                out.canceled = true;
                m_phase = ActionPhase::Waiting;
            }
        }
        out.phase = m_phase;
        return out;
    }
    const char* Type() const override { return "MultiTap"; }

private:
    int m_tapCount;
    InputTime m_maxTapDuration;
    InputTime m_maxTapInterval;
    bool m_pressed = false;
    int m_taps = 0;
    InputTime m_pressTime = 0.0;
    InputTime m_lastReleaseTime = 0.0;
    ActionPhase m_phase = ActionPhase::Waiting;
};

// --- Toggle: flip a latched state on each press (spec §18) ------------------
class ToggleInteraction final : public Interaction {
public:
    void Reset() override { m_wasPressed = false; m_state = false; m_phase = ActionPhase::Waiting; }

    InteractionOutcome Update(const InteractionInput& in) override {
        InteractionOutcome out;
        const bool pressed = Pressed(in);
        if (pressed && !m_wasPressed) {
            m_state = !m_state;
            out.started = true;
            out.performed = true;
            m_phase = m_state ? ActionPhase::Performed : ActionPhase::Canceled;
        }
        m_wasPressed = pressed;
        out.phase = m_phase;
        return out;
    }
    const char* Type() const override { return "Toggle"; }
    bool HasLatchedState() const override { return true; }
    bool LatchedState() const override { return m_state; }

private:
    bool m_wasPressed = false;
    bool m_state = false;
    ActionPhase m_phase = ActionPhase::Waiting;
};

// --- Repeat: performs repeatedly while held (spec §18) ----------------------
class RepeatInteraction final : public Interaction {
public:
    RepeatInteraction(InputTime initialDelay, InputTime interval)
        : m_initialDelay(initialDelay), m_interval(std::max(0.0001, interval)) {}

    void Reset() override { m_pressed = false; m_phase = ActionPhase::Waiting; }

    InteractionOutcome Update(const InteractionInput& in) override {
        InteractionOutcome out;
        const bool pressed = Pressed(in);
        if (pressed && !m_pressed) {  // press edge: first fire
            m_pressed = true;
            out.started = true;
            out.performed = true;
            m_nextFire = in.time + m_initialDelay;
            m_phase = ActionPhase::Performed;
        } else if (!pressed && m_pressed) {  // release
            m_pressed = false;
            out.canceled = true;
            m_phase = ActionPhase::Waiting;
        } else if (pressed) {
            if (in.time >= m_nextFire) {
                out.performed = true;
                m_phase = ActionPhase::Performed;
                m_nextFire += m_interval;
            }
        }
        out.phase = m_phase;
        return out;
    }
    const char* Type() const override { return "Repeat"; }

private:
    InputTime m_initialDelay;
    InputTime m_interval;
    bool m_pressed = false;
    InputTime m_nextFire = 0.0;
    ActionPhase m_phase = ActionPhase::Waiting;
};

}  // namespace

bool InteractionRegistry::Register(std::string type, Factory factory) {
    if (type.empty() || !factory) return false;
    m_factories[std::move(type)] = std::move(factory);
    return true;
}

bool InteractionRegistry::Has(std::string_view type) const {
    return m_factories.find(std::string(type)) != m_factories.end();
}

std::vector<std::string> InteractionRegistry::Types() const {
    std::vector<std::string> out;
    out.reserve(m_factories.size());
    for (const auto& [t, _] : m_factories) out.push_back(t);
    std::sort(out.begin(), out.end());
    return out;
}

std::unique_ptr<Interaction> InteractionRegistry::Build(const InputFeature& feature) const {
    auto it = m_factories.find(feature.type);
    if (it == m_factories.end()) return nullptr;
    return it->second(feature);
}

std::unique_ptr<Interaction> InteractionRegistry::Build(std::string_view type) const {
    InputFeature f;
    f.type = std::string(type);
    return Build(f);
}

usize RegisterBuiltinInteractions(InteractionRegistry& registry) {
    usize n = 0;
    auto add = [&](std::string type, InteractionRegistry::Factory f) {
        if (registry.Register(std::move(type), std::move(f))) ++n;
    };

    add("Press", [](const InputFeature& f) {
        const std::string b = f.GetString("behavior", "press");
        PressInteraction::Behavior behavior = PressInteraction::Behavior::PressOnly;
        if (b == "release") behavior = PressInteraction::Behavior::ReleaseOnly;
        else if (b == "pressAndRelease") behavior = PressInteraction::Behavior::PressAndRelease;
        return std::make_unique<PressInteraction>(behavior);
    });
    add("Hold", [](const InputFeature& f) {
        return std::make_unique<HoldInteraction>(f.GetNumber("duration", 0.4));
    });
    add("Tap", [](const InputFeature& f) {
        return std::make_unique<TapInteraction>(f.GetNumber("duration", 0.2));
    });
    add("SlowTap", [](const InputFeature& f) {
        return std::make_unique<SlowTapInteraction>(f.GetNumber("duration", 0.5));
    });
    add("MultiTap", [](const InputFeature& f) {
        return std::make_unique<MultiTapInteraction>(
            static_cast<int>(f.GetNumber("tapCount", 2)),
            f.GetNumber("maxTapDuration", 0.2), f.GetNumber("maxTapInterval", 0.2));
    });
    add("Toggle", [](const InputFeature&) { return std::make_unique<ToggleInteraction>(); });
    add("Repeat", [](const InputFeature& f) {
        return std::make_unique<RepeatInteraction>(f.GetNumber("initialDelay", 0.4),
                                                   f.GetNumber("interval", 0.1));
    });
    return n;
}

InteractionRegistry& Interactions() {
    static InteractionRegistry registry = [] {
        InteractionRegistry r;
        RegisterBuiltinInteractions(r);
        return r;
    }();
    return registry;
}

}  // namespace Luma::Input
