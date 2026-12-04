#pragma once

#include <string>
#include <vector>

#include "Luma/Core/Types.h"

namespace Luma::Input {

class InputInstance;

// An input context names a set of Action Maps to activate together and whether
// it blocks lower contexts (spec §24). The stack lets a transient context (a
// pause menu) override gameplay controls and restore them on pop. Activation is
// stack-deterministic (never dependent on arbitrary container order — spec §24);
// `priority` is carried for conflict resolution, not activation order.

struct InputContext {
    std::string name;
    std::vector<std::string> maps;   // Action Map names to enable
    bool exclusive = false;          // blocks contexts below it on the stack
    i32 priority = 0;                // for conflict resolution (spec §24, §32)
};

class InputContextStack {
public:
    void Push(InputContext context);
    bool Pop();                       // removes the top; false if empty
    void Replace(InputContext context);  // replaces top (pushes if empty)
    void Clear();

    usize Size() const noexcept { return m_stack.size(); }
    bool Empty() const noexcept { return m_stack.empty(); }
    const InputContext* Top() const;

    // Effective active map names: collected from the top down, stopping after
    // the first exclusive context (it blocks everything beneath it). Additive
    // contexts above an exclusive one still contribute (spec §24 — a Global map
    // can stay active above gameplay). De-duplicated, order preserved.
    std::vector<std::string> EffectiveMaps() const;

    // Applies EffectiveMaps() to the instance (disables all, enables each).
    void Apply(InputInstance& instance) const;

private:
    std::vector<InputContext> m_stack;  // back() == top
};

}  // namespace Luma::Input
