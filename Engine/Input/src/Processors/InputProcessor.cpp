#include "Luma/Input/Processors/InputProcessor.h"

#include <algorithm>
#include <cmath>

namespace Luma::Input {

bool ProcessorRegistry::Register(std::string name, Factory factory) {
    if (name.empty() || !factory) return false;
    m_factories[std::move(name)] = std::move(factory);
    return true;
}

bool ProcessorRegistry::Has(std::string_view name) const {
    return m_factories.find(std::string(name)) != m_factories.end();
}

std::vector<std::string> ProcessorRegistry::Names() const {
    std::vector<std::string> out;
    out.reserve(m_factories.size());
    for (const auto& [name, _] : m_factories) out.push_back(name);
    std::sort(out.begin(), out.end());
    return out;
}

ProcessorFn ProcessorRegistry::Build(const InputFeature& feature) const {
    auto it = m_factories.find(feature.type);
    if (it == m_factories.end())
        return [](InputValue v) { return v; };  // identity for unknown
    return it->second(feature);
}

ProcessorFn ProcessorRegistry::BuildChain(
    const std::vector<InputFeature>& features) const {
    std::vector<ProcessorFn> chain;
    chain.reserve(features.size());
    for (const InputFeature& f : features) chain.push_back(Build(f));
    if (chain.empty()) return [](InputValue v) { return v; };
    return [chain = std::move(chain)](InputValue v) {
        for (const ProcessorFn& fn : chain) v = fn(v);
        return v;
    };
}

namespace {

// Applies a component-wise float op, preserving the value's type.
template <typename Op>
InputValue MapComponents(const InputValue& v, Op op) {
    switch (v.Type()) {
        case InputValueType::Bool:
        case InputValueType::Float:
            return InputValue::Float(op(v.X()));
        case InputValueType::Vector2:
            return InputValue::Vec2({op(v.X()), op(v.Y())});
        case InputValueType::Vector3:
            return InputValue::Vec3({op(v.X()), op(v.Y()), op(v.Z())});
        default:
            return v;
    }
}

// Axis dead zone on a scalar: below `min` -> 0, above `max` -> sign; in between
// rescale to 0..1 keeping sign (spec §19 dead zones).
f32 AxisDeadZone(f32 x, f32 lo, f32 hi) {
    const f32 a = std::fabs(x);
    if (a < lo) return 0.0f;
    if (a > hi) return x < 0 ? -1.0f : 1.0f;
    const f32 scaled = (a - lo) / (hi - lo);
    return (x < 0 ? -scaled : scaled);
}

}  // namespace

usize RegisterBuiltinProcessors(ProcessorRegistry& registry) {
    usize n = 0;
    auto add = [&](std::string name, ProcessorRegistry::Factory f) {
        if (registry.Register(std::move(name), std::move(f))) ++n;
    };

    // Scale / Sensitivity: multiply every component by a factor.
    auto scaleFactory = [](const InputFeature& f) {
        const f32 factor = static_cast<f32>(f.GetNumber("factor", 1.0));
        return ProcessorFn([factor](InputValue v) {
            return MapComponents(v, [factor](f32 x) { return x * factor; });
        });
    };
    add("Scale", scaleFactory);
    add("Sensitivity", scaleFactory);

    // Invert: negate selected components (default X only for a 1D axis; for
    // vectors, honor x/y/z flags, defaulting all true when none specified).
    add("Invert", [](const InputFeature& f) {
        const bool hasAny = f.Find("x") || f.Find("y") || f.Find("z");
        const bool ix = hasAny ? f.GetFlag("x", false) : true;
        const bool iy = f.GetFlag("y", !hasAny ? true : false);
        const bool iz = f.GetFlag("z", !hasAny ? true : false);
        return ProcessorFn([ix, iy, iz](InputValue v) {
            switch (v.Type()) {
                case InputValueType::Bool:
                case InputValueType::Float:
                    return InputValue::Float(ix ? -v.X() : v.X());
                case InputValueType::Vector2:
                    return InputValue::Vec2({ix ? -v.X() : v.X(), iy ? -v.Y() : v.Y()});
                case InputValueType::Vector3:
                    return InputValue::Vec3({ix ? -v.X() : v.X(), iy ? -v.Y() : v.Y(),
                                             iz ? -v.Z() : v.Z()});
                default: return v;
            }
        });
    });

    // Clamp each component to [min,max].
    add("Clamp", [](const InputFeature& f) {
        const f32 lo = static_cast<f32>(f.GetNumber("min", -1.0));
        const f32 hi = static_cast<f32>(f.GetNumber("max", 1.0));
        return ProcessorFn([lo, hi](InputValue v) {
            return MapComponents(v, [lo, hi](f32 x) { return std::clamp(x, lo, hi); });
        });
    });

    // Normalize a vector to unit length when its magnitude exceeds 1 (keeps
    // sub-unit analog values intact; prevents faster-than-max diagonals).
    add("Normalize", [](const InputFeature&) {
        return ProcessorFn([](InputValue v) {
            const f32 mag = v.Magnitude();
            if (mag <= 1.0f || mag == 0.0f) return v;
            return MapComponents(v, [mag](f32 x) { return x / mag; });
        });
    });

    // Axis dead zone (scalar/each component).
    add("AxisDeadZone", [](const InputFeature& f) {
        const f32 lo = static_cast<f32>(f.GetNumber("min", 0.125));
        const f32 hi = static_cast<f32>(f.GetNumber("max", 0.925));
        return ProcessorFn([lo, hi](InputValue v) {
            return MapComponents(v, [lo, hi](f32 x) { return AxisDeadZone(x, lo, hi); });
        });
    });

    // Stick (radial) dead zone on a 2D vector: magnitude-based (spec §19).
    add("StickDeadZone", [](const InputFeature& f) {
        const f32 lo = static_cast<f32>(f.GetNumber("min", 0.125));
        const f32 hi = static_cast<f32>(f.GetNumber("max", 0.925));
        return ProcessorFn([lo, hi](InputValue v) {
            if (v.Type() != InputValueType::Vector2 && v.Type() != InputValueType::Vector3)
                return InputValue::Float(AxisDeadZone(v.X(), lo, hi));
            const f32 mag = v.Magnitude();
            if (mag < lo)
                return v.Type() == InputValueType::Vector3
                           ? InputValue::Vec3({0, 0, 0})
                           : InputValue::Vec2({0, 0});
            const f32 target = (mag > hi) ? 1.0f : (mag - lo) / (hi - lo);
            const f32 scale = target / mag;
            return MapComponents(v, [scale](f32 x) { return x * scale; });
        });
    });

    // Exponential response curve: sign(x) * |x|^exponent (spec §19).
    add("Exponent", [](const InputFeature& f) {
        const f32 e = static_cast<f32>(f.GetNumber("exponent", 2.0));
        return ProcessorFn([e](InputValue v) {
            return MapComponents(v, [e](f32 x) {
                const f32 a = std::pow(std::fabs(x), e);
                return x < 0 ? -a : a;
            });
        });
    });

    // Quantize to a step (spec §19 "Quantization where appropriate").
    add("Quantize", [](const InputFeature& f) {
        const f32 step = static_cast<f32>(f.GetNumber("step", 0.1));
        return ProcessorFn([step](InputValue v) {
            if (step <= 0.0f) return v;
            return MapComponents(v, [step](f32 x) { return std::round(x / step) * step; });
        });
    });

    // Axis swizzle: reorder components per an order string like "YXZ".
    add("Swizzle", [](const InputFeature& f) {
        const std::string order = f.GetString("order", "XYZ");
        return ProcessorFn([order](InputValue v) {
            auto comp = [&](char c) -> f32 {
                switch (c) {
                    case 'X': case 'x': return v.X();
                    case 'Y': case 'y': return v.Y();
                    case 'Z': case 'z': return v.Z();
                    default: return 0.0f;
                }
            };
            const f32 x = order.size() > 0 ? comp(order[0]) : v.X();
            const f32 y = order.size() > 1 ? comp(order[1]) : v.Y();
            const f32 z = order.size() > 2 ? comp(order[2]) : v.Z();
            if (v.Type() == InputValueType::Vector3) return InputValue::Vec3({x, y, z});
            return InputValue::Vec2({x, y});
        });
    });

    return n;
}

ProcessorRegistry& Processors() {
    static ProcessorRegistry registry = [] {
        ProcessorRegistry r;
        RegisterBuiltinProcessors(r);
        return r;
    }();
    return registry;
}

}  // namespace Luma::Input
