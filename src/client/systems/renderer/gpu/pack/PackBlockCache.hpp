#pragma once
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <memory>

namespace perlin::gpu {
    struct PackBlock {
        int id = -1;
        bool fluid = false;
    };

    // The palette is rebuilt only under exclusive pack ownership. Each worker
    // publishes both properties together, with no dependent data to synchronize.
    class PackBlockCache {
        std::unique_ptr<std::atomic<uint16_t>[]> slots;

    public:
        void Reset() {
            // Zero means unknown. Bits 0..14 contain id + 2, bit 15 is fluid.
            slots = std::make_unique<std::atomic<uint16_t>[]>(65536);
        }
        template <class Resolve> PackBlock Get(uint16_t index, Resolve&& resolve) const {
            if (!slots)
                return {};
            auto& slot = slots[index];
            uint16_t bits = slot.load(std::memory_order_relaxed);
            if (!bits) {
                const auto value = resolve();
                bits =
                    static_cast<uint16_t>((std::clamp(value.id, -1, 32000) + 2) | (value.fluid ? 0x8000 : 0));
                slot.store(bits, std::memory_order_relaxed);
            }
            return {int(bits & 0x7fff) - 2, bool(bits & 0x8000)};
        }
    };
}
