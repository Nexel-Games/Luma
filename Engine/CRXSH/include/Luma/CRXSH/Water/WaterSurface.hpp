#pragma once

#include <Luma/CRXSH/Math/Constants.hpp>
#include <Luma/CRXSH/Math/Vec3.hpp>

namespace Luma::CRXSH::Water {

class IWaterSurface {
public:
    virtual ~IWaterSurface() = default;

    // Water surface height (Y coordinate) at the specified world (X, Z) location
    [[nodiscard]] virtual Real sampleHeight(const Math::Vec3& worldPos, Real time) const noexcept = 0;

    // Water surface outward normal at the specified world location
    [[nodiscard]] virtual Math::Vec3 sampleNormal(const Math::Vec3& worldPos, Real time) const noexcept = 0;

    // Horizontal / orbital water flow velocity at the specified world location
    [[nodiscard]] virtual Math::Vec3 sampleVelocity(const Math::Vec3& worldPos, Real time) const noexcept = 0;
};

} // namespace Luma::CRXSH::Water
