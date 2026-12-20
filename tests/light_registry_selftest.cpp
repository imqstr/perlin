#include "world/level/lighting/LightRegistry.hpp"

#include <cstdio>
#include <utility>

using namespace perlin;

static int failures = 0;
#define CHECK(c)                                                                                             \
    do {                                                                                                     \
        if (!(c)) {                                                                                          \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c);                                          \
            failures++;                                                                                      \
        }                                                                                                    \
    } while (0)

int main() {
    LightRegistry& registry = LightRegistry::Instance();
    const auto initial = registry.Generation();
    auto missing = LightRegistry::ReadBehaviorPack("");
    CHECK(!missing.available);
    CHECK(registry.Generation() == initial);
    registry.ApplyBehaviorPack(std::move(missing));
    CHECK(registry.Generation() == initial);
    LightRegistry::BehaviorPack empty;
    empty.available = true;
    registry.ApplyBehaviorPack(std::move(empty));
    CHECK(registry.Generation() == initial + 1);

    constexpr uint16_t kSlab = 7;
    constexpr uint16_t kTwin = 8;
    constexpr uint16_t kOpen = 9;

    int computations = 0;
    bool invalidateDuringCompute = false;
    registry.SetOcclusion([&](uint16_t id, FaceOcclusion& out) {
        ++computations;
        if (invalidateDuringCompute) {
            invalidateDuringCompute = false;
            registry.Invalidate();
        }
        if (id == kOpen)
            return false;
        out.bits[0][0] = ~0ull;
        return true;
    });

    // A result computed across an invalidation must not be cached over it.
    invalidateDuringCompute = true;
    const FaceOcclusion* first = registry.Occlusion(kSlab);
    CHECK(first != nullptr);
    CHECK(computations == 1);
    const FaceOcclusion* second = registry.Occlusion(kSlab);
    CHECK(computations == 2);
    CHECK(registry.Occlusion(kSlab) == second);
    CHECK(computations == 2);

    // Equal shapes share one stored entry, also after an invalidation.
    CHECK(registry.Occlusion(kTwin) == second);
    registry.Invalidate();
    CHECK(registry.Occlusion(kSlab) == second);
    CHECK(first == second);

    // A block without occlusion is cached as such.
    const int before = computations;
    CHECK(registry.Occlusion(kOpen) == nullptr);
    CHECK(registry.Occlusion(kOpen) == nullptr);
    CHECK(computations == before + 1);

    if (failures == 0)
        std::printf("light_registry_selftest: ok\n");
    return failures == 0 ? 0 : 1;
}
