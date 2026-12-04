#include <catch2/catch_test_macros.hpp>

#include "Vulkan/PostProcess/Ssao.h"

using namespace Luma;

TEST_CASE("CombineAmbientOcclusion is identity when SSAO is disabled", "[rendering][postfx]") {
    // With SSAO off, the ambient term must be returned unmodulated (default path).
    REQUIRE(CombineAmbientOcclusion(1.0f, 0.5f, /*ssaoEnabled=*/false) == 1.0f);
    REQUIRE(CombineAmbientOcclusion(1.0f, 0.5f, /*ssaoEnabled=*/true) == 0.5f);
    // Combines with material AO multiplicatively.
    REQUIRE(CombineAmbientOcclusion(0.5f, 0.5f, /*ssaoEnabled=*/true) == 0.25f);
}
