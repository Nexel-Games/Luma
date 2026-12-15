# CRXSH tests.
#
#  * LumaCRXSHTests — engine-native focused kernel tests (Catch2), built and
#    run by default with the rest of the Luma test flow.
#  * The original Luma Physics SDK unit suite is preserved under unit/ and can
#    be built opt-in with -DLUMA_CRXSH_BUILD_SDK_TESTS=ON (pulls GoogleTest via
#    FetchContent, so it needs network and is off by default).

luma_require_catch2()
if(TARGET Catch2::Catch2WithMain)
    add_executable(LumaCRXSHTests CrxshKernelTests.cpp CrxshTriangleMeshTests.cpp)
    target_link_libraries(LumaCRXSHTests PRIVATE Luma::CRXSH Catch2::Catch2WithMain)
    set_target_properties(LumaCRXSHTests PROPERTIES FOLDER "Tests")
    add_test(NAME LumaCRXSHTests COMMAND LumaCRXSHTests)

    # Integration tests (ECS <-> kernel bridge, Play lifecycle, registration).
    add_executable(LumaCRXSHIntegrationTests CrxshIntegrationTests.cpp PhysicsDebugDrawTests.cpp
        PhysicsFluidCollidersTests.cpp)
    target_link_libraries(LumaCRXSHIntegrationTests
        PRIVATE Luma::CRXSHEngine Luma::Scene Luma::Terrain Catch2::Catch2WithMain)
    set_target_properties(LumaCRXSHIntegrationTests PROPERTIES FOLDER "Tests")
    add_test(NAME LumaCRXSHIntegrationTests COMMAND LumaCRXSHIntegrationTests)

    # Unified Engine API surface for physics.
    add_executable(LumaCRXSHApiTests CrxshApiTests.cpp)
    target_link_libraries(LumaCRXSHApiTests
        PRIVATE Luma::CRXSHEngine Luma::EngineAPI Luma::Scene Catch2::Catch2WithMain)
    set_target_properties(LumaCRXSHApiTests PROPERTIES FOLDER "Tests")
    add_test(NAME LumaCRXSHApiTests COMMAND LumaCRXSHApiTests)
endif()

# Cloth performance benchmark (runnable exe, not a ctest).
add_executable(LumaCRXSHClothBench CrxshClothBench.cpp)
target_link_libraries(LumaCRXSHClothBench PRIVATE Luma::CRXSH)
set_target_properties(LumaCRXSHClothBench PROPERTIES FOLDER "Tests")

option(LUMA_CRXSH_BUILD_SDK_TESTS
    "Build the preserved original Luma Physics SDK unit suite (GoogleTest)" OFF)

if(LUMA_CRXSH_BUILD_SDK_TESTS)
    include(FetchContent)
    FetchContent_Declare(
        googletest
        URL https://github.com/google/googletest/archive/refs/tags/v1.15.2.zip
    )
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(googletest)

    add_executable(LumaCRXSHSdkTests
        unit/test_math.cpp
        unit/test_world.cpp
        unit/test_collision.cpp
        unit/test_dynamics.cpp
        unit/test_phase4.cpp
        unit/test_phase5.cpp
        unit/test_phase6.cpp
        unit/test_water.cpp
        unit/test_phase7.cpp
        unit/test_phase8.cpp
        unit/test_phase9.cpp
        unit/test_phase10.cpp
        unit/test_phase11.cpp)
    target_link_libraries(LumaCRXSHSdkTests PRIVATE Luma::CRXSH GTest::gtest_main)
    set_target_properties(LumaCRXSHSdkTests PROPERTIES FOLDER "Tests")
    include(GoogleTest)
    gtest_discover_tests(LumaCRXSHSdkTests)
endif()
