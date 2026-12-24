#include "client/systems/renderer/gpu/pack/PackShadowPolicy.hpp"
#include <cstdio>

using namespace perlin::gpu;

int main() {
    for (int limit : {0, 64, 512, 1024, 4096, 8192}) {
        for (int interval = 0; interval <= 5; ++interval) {
            for (bool cache : {false, true}) {
                const auto data = ChoosePackShadowPolicy(4096, limit, interval, cache, true);
                if (data.resolution != 4096 || data.interval != 1 || data.cache || !data.programmable)
                    return 1;
                const auto plain = ChoosePackShadowPolicy(4096, limit, interval, cache, false);
                const int expected = limit >= 128 && limit < 4096 ? limit : 4096;
                if (plain.resolution != expected || plain.interval != std::clamp(interval, 1, 4) ||
                    plain.cache != cache || plain.programmable)
                    return 1;
            }
        }
    }
    std::puts("programmable and ordinary shadow policies passed");
}
