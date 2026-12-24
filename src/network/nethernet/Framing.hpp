#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace perlin::nethernet {
    // The payload of one message. Its first byte counts the fragments that still follow.
    inline constexpr size_t kFragmentSize = 262143;

    // The most payload that a peer with this message limit takes.
    inline size_t FragmentSizeFor(size_t maxMessage) {
        return maxMessage > 1 ? std::min(kFragmentSize, maxMessage - 1) : kFragmentSize;
    }

    // A false result from libdatachannel means queued, not rejected. Let the
    // caller distinguish a thrown transport error from successful buffering.
    template <class Send>
    bool SendFragments(std::span<const uint8_t> data, size_t fragmentSize, Send&& send) {
        if (data.empty())
            return true;
        const size_t count = (data.size() - 1) / fragmentSize + 1;
        if (count > 255)
            return false;
        for (size_t i = 0; i < count; ++i) {
            const size_t offset = i * fragmentSize;
            send(static_cast<uint8_t>(count - 1 - i),
                 data.subspan(offset, std::min(fragmentSize, data.size() - offset)));
        }
        return true;
    }

    class FragmentAssembler {
    public:
        // True once the last fragment completes the message in out.
        bool Push(std::span<const uint8_t> message, std::vector<uint8_t>& out) {
            malformed |= message.size() < 2 || (expected && message.front() != *expected);
            if (malformed)
                return false;
            const auto payload = message.subspan(1);
            // Later fragments are at most as large as the first. A count alone buys no more room than this.
            constexpr size_t kMostRoom = 4u << 20;
            if (!expected)
                pending.reserve(std::min((size_t{message.front()} + 1) * payload.size(), kMostRoom));
            pending.insert(pending.end(), payload.begin(), payload.end());
            if (message.front() != 0) {
                expected = static_cast<uint8_t>(message.front() - 1);
                return false;
            }
            expected.reset();
            out = std::exchange(pending, {});
            return true;
        }
        // An empty fragment or one out of turn. The connection ends with it.
        bool Malformed() const {
            return malformed;
        }

    private:
        std::vector<uint8_t> pending;
        std::optional<uint8_t> expected;
        bool malformed = false;
    };
}
