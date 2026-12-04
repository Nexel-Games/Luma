#pragma once

#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "Luma/Input/Bindings/InputFeature.h"
#include "Luma/Input/Core/InputValue.h"

// Input processors transform a value in a typed, deterministic, ordered chain
// (spec §19). The built-in processors here are stateless: a processor is a pure
// InputValue -> InputValue function built from an InputFeature's parameters.
// Stateful filtering (Smoothing) is owned by the runtime instance (spec §19)
// and added in Milestone D, not here. New processor types register without
// touching the asset or serializer (spec §19 custom registration).

namespace Luma::Input {

using ProcessorFn = std::function<InputValue(InputValue)>;

class ProcessorRegistry {
public:
    using Factory = std::function<ProcessorFn(const InputFeature&)>;

    // Registers a processor type. Re-registering a name replaces it (so a
    // project can override a built-in). Returns false on an empty name.
    bool Register(std::string name, Factory factory);

    bool Has(std::string_view name) const;
    std::vector<std::string> Names() const;

    // Builds a single processor; an unknown type yields the identity function
    // so an unsupported processor never corrupts the value (it is reported as a
    // load warning elsewhere, spec §10).
    ProcessorFn Build(const InputFeature& feature) const;

    // Builds an ordered chain: the output of each processor feeds the next
    // (deterministic order = list order, spec §19).
    ProcessorFn BuildChain(const std::vector<InputFeature>& features) const;

private:
    std::unordered_map<std::string, Factory> m_factories;
};

// Process-wide registry, populated with the built-in processors on first use.
ProcessorRegistry& Processors();

// Registers the built-in stateless processors into `registry`. Idempotent.
// Returns the number registered.
usize RegisterBuiltinProcessors(ProcessorRegistry& registry);

}  // namespace Luma::Input
