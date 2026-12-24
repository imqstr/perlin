#pragma once
#include <rtc/rtc.hpp>

#include <chrono>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <span>

namespace perlin::nethernet {
    // The library waits a full second before it repeats the first lost message of a new association.
    inline rtc::SctpSettings PeerSctpSettings() {
        rtc::SctpSettings settings;
        settings.initialRetransmitTimeout = std::chrono::milliseconds(200);
        return settings;
    }

    // For every connection that the process opens afterwards.
    inline void ApplyPeerTiming() {
        static std::once_flag once;
        std::call_once(once, [] {
            rtc::SetSctpSettings(PeerSctpSettings());
        });
    }

    inline rtc::binary PeerMessage(uint8_t remaining, std::span<const uint8_t> payload) {
        rtc::binary message(payload.size() + 1);
        message[0] = static_cast<std::byte>(remaining);
        if (!payload.empty())
            std::memcpy(message.data() + 1, payload.data(), payload.size());
        return message;
    }
}
