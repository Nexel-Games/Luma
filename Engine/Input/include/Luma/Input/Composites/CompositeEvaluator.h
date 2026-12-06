#pragma once

#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "Luma/Input/Bindings/InputFeature.h"
#include "Luma/Input/Core/InputValue.h"

// Composite bindings combine several part controls into one value (spec §17).
// An evaluator reads the current value of each named part and produces the
// composite's output. Composite types are extensible through the registry
// (spec §17 "registration mechanism"). The runtime (Milestone D) resolves part
// control paths to devices and supplies PartValues each update.

namespace Luma::Input {

// Part name -> current (already processed) value, e.g. {"up":1,"left":0,...}.
struct PartValue {
    std::string name;
    InputValue value;
};
using PartValues = std::vector<PartValue>;

const InputValue* FindPart(const PartValues& parts, std::string_view name);
f32 PartScalar(const PartValues& parts, std::string_view name);

class CompositeEvaluator {
public:
    virtual ~CompositeEvaluator() = default;
    virtual InputValue Evaluate(const PartValues& parts) const = 0;
    virtual InputValueType OutputType() const = 0;
    // Part slot names this composite consumes (for the editor + validation).
    virtual std::vector<std::string> PartNames() const = 0;
};

class CompositeRegistry {
public:
    // Factory receives the composite's option params (InputBinding::compositeParams).
    using Factory =
        std::function<std::unique_ptr<CompositeEvaluator>(const std::vector<FeatureParam>&)>;

    bool Register(std::string type, Factory factory);
    bool Has(std::string_view type) const;
    std::vector<std::string> Types() const;

    // Builds an evaluator for a composite type; nullptr for an unknown type.
    std::unique_ptr<CompositeEvaluator> Build(
        std::string_view type, const std::vector<FeatureParam>& params = {}) const;

private:
    std::unordered_map<std::string, Factory> m_factories;
};

CompositeRegistry& Composites();
usize RegisterBuiltinComposites(CompositeRegistry& registry);

}  // namespace Luma::Input
