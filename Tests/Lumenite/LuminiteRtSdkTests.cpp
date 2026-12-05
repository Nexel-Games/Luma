// Task 0: proves the vendored NVIDIA RT SDKs (NRD denoiser + RTXDI ReSTIR) are
// present and that their include + link paths resolve into the build. These are
// the foundation for the Luminite real-time path-tracing pipeline.
#include <catch2/catch_test_macros.hpp>

#if defined(LUMA_WITH_RT_SDKS)
#include <NRD.h>
#include <Rtxdi/RtxdiParameters.h>
#include <Rtxdi/RtxdiUtils.h>

TEST_CASE("NRD denoiser SDK is vendored and links", "[luminite][rtsdk]") {
    static_assert(NRD_VERSION_MAJOR == 4, "Expected vendored NRD v4.x");
    // Calling into the library proves the static lib linked, not just the header.
    const nrd::LibraryDesc& desc = nrd::GetLibraryDesc();
    REQUIRE(static_cast<int>(desc.versionMajor) == NRD_VERSION_MAJOR);
}

TEST_CASE("RTXDI ReSTIR runtime is vendored and links", "[luminite][rtsdk]") {
    static_assert(RTXDI_RESERVOIR_BLOCK_SIZE == 16, "Expected RTXDI reservoir block size");
    // JenkinsHash is a free function in the Rtxdi runtime lib: calling it proves
    // the lib linked, and it must be deterministic.
    const uint32_t h = rtxdi::JenkinsHash(0x9e3779b9u);
    REQUIRE(h == rtxdi::JenkinsHash(0x9e3779b9u));
}
#else
TEST_CASE("Luminite RT SDKs disabled at configure time", "[luminite][rtsdk]") {
    WARN("LUMA_ENABLE_RT_SDKS was OFF; NRD/RTXDI link test skipped.");
    SUCCEED();
}
#endif
