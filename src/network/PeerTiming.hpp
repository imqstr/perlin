#pragma once
#include <rtc/rtc.hpp>

#include <chrono>

namespace perlin::nethernet {
    // The library waits a full second before it repeats the first lost message of a new association.
    inline rtc::SctpSettings PeerSctpSettings() {
        rtc::SctpSettings settings;
        settings.initialRetransmitTimeout = std::chrono::milliseconds(200);
        return settings;
    }
}
