#pragma once

#include <cstdint>
#include <functional>
#include <vector>

namespace perlin::recording {
    // The tap reports packet origin. Injected packets are recorded as incoming
    // packets even when the recorder would normally filter their packet ID.
    enum Source : int { Incoming = 0, Outgoing = 1, Injected = 2 };
    using Tap = std::function<void(int source, uint32_t id, const std::vector<uint8_t>& body)>;
}
