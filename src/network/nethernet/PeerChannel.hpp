#pragma once
#include <rtc/rtc.hpp>

#include <chrono>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <span>

namespace perlin::nethernet {
    // The numbers of the game's SCTP stack.
    inline rtc::SctpSettings PeerSctpSettings() {
        using namespace std::chrono_literals;
        rtc::SctpSettings settings;
        settings.recvBufferSize = 5 * 1024 * 1024;
        settings.initialCongestionWindow = 10;
        settings.initialRetransmitTimeout = 1000ms;
        settings.minRetransmitTimeout = 400ms;
        settings.maxRetransmitTimeout = 3000ms;
        // The route checks decide when a connection is lost.
        settings.maxRetransmitAttempts = 1000;
        settings.delayedSackTime = 200ms;
        settings.heartbeatInterval = 30000ms;
        return settings;
    }

    // For every connection that the process opens afterwards.
    inline void ApplyPeerSettings() {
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
