// CRXSH cloth micro-benchmark (not a unit test): measures ms/frame for a cloth
// of a given resolution so optimizations can be judged against a real baseline.
//
//   LumaCRXSHClothBench [resolution=40] [frames=120]
//
// Prints total and per-frame simulation time. Used to compare before/after.

#include <Luma/CRXSH/Core/PhysicsWorld.hpp>

#include <chrono>
#include <cstdio>
#include <cstdlib>

using namespace Luma::CRXSH;

int main(int argc, char** argv) {
    const uint32_t res = argc > 1 ? static_cast<uint32_t>(std::atoi(argv[1])) : 40u;
    const int frames = argc > 2 ? std::atoi(argv[2]) : 120;

    PhysicsWorld world;

    Particles::ClothDesc desc;
    desc.resolutionX = res;
    desc.resolutionZ = res;
    desc.width = 3.0f;
    desc.height = 3.0f;
    desc.origin = {0.0f, 5.0f, 0.0f};
    desc.orientation = Particles::ClothOrientation::HorizontalXZ;
    desc.pinCornersOnly = true;
    desc.pinTopEdge = false;
    desc.selfCollision = true;
    desc.groundCollision = false;

    auto created = world.createCloth(desc);
    if (!created.isSuccess()) {
        std::printf("FAILED to create cloth\n");
        return 1;
    }

    const double dt = 1.0 / 60.0;

    // Warm up (let it start draping) and prime allocations.
    for (int i = 0; i < 20; ++i) world.step(static_cast<Real>(dt));

    const auto t0 = std::chrono::high_resolution_clock::now();
    for (int i = 0; i < frames; ++i) world.step(static_cast<Real>(dt));
    const auto t1 = std::chrono::high_resolution_clock::now();

    const double totalMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
    const double perFrame = totalMs / frames;
    std::printf("cloth res=%ux%u particles=%u : %d frames in %.2f ms = %.3f ms/frame (%.1f fps sim)\n",
                res, res, res * res, frames, totalMs, perFrame, 1000.0 / perFrame);
    return 0;
}
