#pragma once
#include "util/ServerAddress.hpp"

#include <atomic>
#include <chrono>
#include <future>
#include <system_error>
#include <utility>
#include <vector>

namespace perlin::servers {
    // Asks one address after the other, like the game. An address that stalls gets company after a
    // moment, so that it cannot hold up the server list. The first valid answer is published.
    template <class Probe, class Publish, class Cancelled>
    bool ProbeServerStatus(SignalingRoute route, Probe probe, Publish publish, Cancelled cancelled) {
        using Clock = std::chrono::steady_clock;
        constexpr auto patience = std::chrono::seconds(1);
        std::atomic<bool> answered{false};
        const auto attempt = [&](SignalingRoute candidate) {
            const auto started = Clock::now();
            if (auto result = probe(candidate); result && !cancelled() && !answered.exchange(true)) {
                publish(std::move(*result),
                        std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - started));
            }
        };
        {
            std::vector<std::future<void>> attempts;
            for (const SignalingRoute candidate : SignalingCandidates(route)) {
                if (answered.load() || cancelled())
                    break;
                try {
                    attempts.push_back(std::async(std::launch::async, attempt, candidate));
                    attempts.back().wait_for(patience);
                } catch (const std::system_error&) {
                    attempt(candidate);
                }
            }
        }
        return answered.load();
    }
}
