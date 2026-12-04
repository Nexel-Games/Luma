#include "Luma/Input/Composites/CompositeEvaluator.h"

#include <algorithm>
#include <cmath>

namespace Luma::Input {

const InputValue* FindPart(const PartValues& parts, std::string_view name) {
    for (const PartValue& p : parts)
        if (p.name == name) return &p.value;
    return nullptr;
}

f32 PartScalar(const PartValues& parts, std::string_view name) {
    const InputValue* v = FindPart(parts, name);
    return v ? v->ReadFloat() : 0.0f;
}

namespace {

// --- 1D Axis: negative/positive -> signed scalar (spec §17) ----------------
class Axis1DComposite final : public CompositeEvaluator {
public:
    // whichSideWins: 0 = neither (0), 1 = positive, -1 = negative, when both held.
    explicit Axis1DComposite(int whichSideWins) : m_tie(whichSideWins) {}

    InputValue Evaluate(const PartValues& parts) const override {
        const f32 neg = PartScalar(parts, "negative");
        const f32 pos = PartScalar(parts, "positive");
        const bool nActive = neg > 0.0f, pActive = pos > 0.0f;
        if (nActive && pActive) {
            if (m_tie == 1) return InputValue::Float(pos);
            if (m_tie == -1) return InputValue::Float(-neg);
            return InputValue::Float(0.0f);
        }
        return InputValue::Float(pos - neg);
    }
    InputValueType OutputType() const override { return InputValueType::Float; }
    std::vector<std::string> PartNames() const override { return {"negative", "positive"}; }

private:
    int m_tie;
};

// --- 2D Vector: up/down/left/right -> Vector2 ------------------------------
class Vector2Composite final : public CompositeEvaluator {
public:
    enum class Mode { DigitalNormalized, Digital, Analog };
    explicit Vector2Composite(Mode mode) : m_mode(mode) {}

    InputValue Evaluate(const PartValues& parts) const override {
        const f32 up = PartScalar(parts, "up");
        const f32 down = PartScalar(parts, "down");
        const f32 left = PartScalar(parts, "left");
        const f32 right = PartScalar(parts, "right");
        Math::Vec2 v{right - left, up - down};
        if (m_mode == Mode::DigitalNormalized) {
            const f32 mag = std::sqrt(v.x * v.x + v.y * v.y);
            if (mag > 1.0f) v = {v.x / mag, v.y / mag};
        }
        return InputValue::Vec2(v);
    }
    InputValueType OutputType() const override { return InputValueType::Vector2; }
    std::vector<std::string> PartNames() const override {
        return {"up", "down", "left", "right"};
    }

private:
    Mode m_mode;
};

// --- 3D Vector: six directions -> Vector3 ----------------------------------
class Vector3Composite final : public CompositeEvaluator {
public:
    InputValue Evaluate(const PartValues& parts) const override {
        const f32 up = PartScalar(parts, "up");
        const f32 down = PartScalar(parts, "down");
        const f32 left = PartScalar(parts, "left");
        const f32 right = PartScalar(parts, "right");
        const f32 forward = PartScalar(parts, "forward");
        const f32 backward = PartScalar(parts, "backward");
        return InputValue::Vec3({right - left, up - down, forward - backward});
    }
    InputValueType OutputType() const override { return InputValueType::Vector3; }
    std::vector<std::string> PartNames() const override {
        return {"up", "down", "left", "right", "forward", "backward"};
    }
};

// --- Modifier composites: modifier(s) gate a binding (spec §17) ------------
class OneModifierComposite final : public CompositeEvaluator {
public:
    InputValue Evaluate(const PartValues& parts) const override {
        const bool mod = PartScalar(parts, "modifier") > 0.0f;
        const InputValue* binding = FindPart(parts, "binding");
        if (!mod || !binding) return InputValue::Float(0.0f);
        return *binding;
    }
    InputValueType OutputType() const override { return InputValueType::Float; }
    std::vector<std::string> PartNames() const override { return {"modifier", "binding"}; }
};

class TwoModifiersComposite final : public CompositeEvaluator {
public:
    InputValue Evaluate(const PartValues& parts) const override {
        const bool m1 = PartScalar(parts, "modifier1") > 0.0f;
        const bool m2 = PartScalar(parts, "modifier2") > 0.0f;
        const InputValue* binding = FindPart(parts, "binding");
        if (!m1 || !m2 || !binding) return InputValue::Float(0.0f);
        return *binding;
    }
    InputValueType OutputType() const override { return InputValueType::Float; }
    std::vector<std::string> PartNames() const override {
        return {"modifier1", "modifier2", "binding"};
    }
};

}  // namespace

bool CompositeRegistry::Register(std::string type, Factory factory) {
    if (type.empty() || !factory) return false;
    m_factories[std::move(type)] = std::move(factory);
    return true;
}

bool CompositeRegistry::Has(std::string_view type) const {
    return m_factories.find(std::string(type)) != m_factories.end();
}

std::vector<std::string> CompositeRegistry::Types() const {
    std::vector<std::string> out;
    out.reserve(m_factories.size());
    for (const auto& [t, _] : m_factories) out.push_back(t);
    std::sort(out.begin(), out.end());
    return out;
}

std::unique_ptr<CompositeEvaluator> CompositeRegistry::Build(
    std::string_view type, const std::vector<FeatureParam>& params) const {
    auto it = m_factories.find(std::string(type));
    if (it == m_factories.end()) return nullptr;
    return it->second(params);
}

usize RegisterBuiltinComposites(CompositeRegistry& registry) {
    usize n = 0;
    auto add = [&](std::string type, CompositeRegistry::Factory f) {
        if (registry.Register(std::move(type), std::move(f))) ++n;
    };

    auto paramString = [](const std::vector<FeatureParam>& params,
                          std::string_view key, std::string def) {
        for (const FeatureParam& p : params)
            if (p.name == key && p.kind == FeatureParam::Kind::String) return p.text;
        return def;
    };

    add("1DAxis", [paramString](const std::vector<FeatureParam>& params) {
        const std::string tie = paramString(params, "whichSideWins", "neither");
        const int t = tie == "positive" ? 1 : tie == "negative" ? -1 : 0;
        return std::make_unique<Axis1DComposite>(t);
    });
    add("2DVector", [paramString](const std::vector<FeatureParam>& params) {
        const std::string mode = paramString(params, "mode", "digitalNormalized");
        Vector2Composite::Mode m = Vector2Composite::Mode::DigitalNormalized;
        if (mode == "digital") m = Vector2Composite::Mode::Digital;
        else if (mode == "analog") m = Vector2Composite::Mode::Analog;
        return std::make_unique<Vector2Composite>(m);
    });
    add("3DVector", [](const std::vector<FeatureParam>&) {
        return std::make_unique<Vector3Composite>();
    });
    add("OneModifier", [](const std::vector<FeatureParam>&) {
        return std::make_unique<OneModifierComposite>();
    });
    add("TwoModifiers", [](const std::vector<FeatureParam>&) {
        return std::make_unique<TwoModifiersComposite>();
    });
    return n;
}

CompositeRegistry& Composites() {
    static CompositeRegistry registry = [] {
        CompositeRegistry r;
        RegisterBuiltinComposites(r);
        return r;
    }();
    return registry;
}

}  // namespace Luma::Input
