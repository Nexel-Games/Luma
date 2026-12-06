// Copyright (c) 2026 Brickstar Games. All rights reserved.
#pragma once

#include "LumaRig/Constraints/ConstraintTypes.hpp"
#include "LumaRig/Diagnostics/Logger.hpp"
#include "LumaRig/Skeleton/WorkingSkeleton.hpp"

#include <cstddef>
#include <vector>

namespace lrb::constraints
{

struct ConstraintEvaluationResult
{
    bool success = false;
    bool hasCycle = false;
    std::size_t evaluatedCount = 0;
    std::vector<ConstraintId> executionOrder;
};

/// Ordered, cycle-checked constraint evaluation stack.
class ConstraintStack
{
public:
    ConstraintStack() = default;

    ConstraintId AddConstraint(RigConstraint constraint);
    bool RemoveConstraint(ConstraintId id);
    void Clear();

    [[nodiscard]] bool IsEmpty() const noexcept { return m_constraints.empty(); }
    [[nodiscard]] std::size_t GetCount() const noexcept { return m_constraints.size(); }
    [[nodiscard]] const std::vector<RigConstraint>& GetConstraints() const noexcept { return m_constraints; }
    [[nodiscard]] std::vector<RigConstraint>& GetConstraintsMutable() noexcept { return m_constraints; }

    [[nodiscard]] const RigConstraint* FindConstraint(ConstraintId id) const noexcept;
    [[nodiscard]] RigConstraint* FindConstraintMutable(ConstraintId id) noexcept;

    [[nodiscard]] bool HasDependencyCycle(std::vector<ConstraintId>* outOrder = nullptr) const;

    ConstraintEvaluationResult Evaluate(
        skeleton::WorkingSkeleton& skeleton,
        diagnostics::Logger* logger = nullptr) const;

private:
    std::vector<RigConstraint> m_constraints;
    ConstraintId m_nextId = 1;
};

} // namespace lrb::constraints
