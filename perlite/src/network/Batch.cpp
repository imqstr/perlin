#include "network/Batch.hpp"

#include <miniz.h>

namespace perlin::server {
    namespace {

        constexpr size_t kMaxInflated = 64u << 20;

        void PutVar(std::vector<uint8_t>& o, uint32_t v) {
            while (v >= 0x80) {
                o.push_back(static_cast<uint8_t>((v & 0x7F) | 0x80));
                v >>= 7;
            }
            o.push_back(static_cast<uint8_t>(v));
        }

        bool GetVar(std::span<const uint8_t> in, size_t& at, uint32_t& v) {
            v = 0;
            for (int shift = 0; shift < 35 && at < in.size(); shift += 7) {
                const uint8_t b = in[at++];
                if (shift == 28 && (b & 0xF0))
                    return false;
                v |= static_cast<uint32_t>(b & 0x7F) << shift;
                if (!(b & 0x80))
                    return true;
            }
            return false;
        }
    }

    void BatchCodec::AppendPacket(std::vector<uint8_t>& content, uint32_t id, std::span<const uint8_t> body) {

        std::vector<uint8_t> header;
        PutVar(header, id & 0x3FF);
        PutVar(content, static_cast<uint32_t>(header.size() + body.size()));
        content.insert(content.end(), header.begin(), header.end());
        content.insert(content.end(), body.begin(), body.end());
    }

    std::vector<uint8_t> BatchCodec::Seal(const std::vector<uint8_t>& content) const {
        if (!compression)
            return content;
        std::vector<uint8_t> out;
        if (content.size() >= threshold) {
            size_t packed = 0;

            // Small batches get the thorough search; big ones (chunks, a tick of thousands of entity
            // moves) a fast greedy one: a few percent larger, several times quicker.
            const int flags = content.size() < 8192 ? 128 : (16 | TDEFL_GREEDY_PARSING_FLAG);
            void* buf = tdefl_compress_mem_to_heap(content.data(), content.size(), &packed, flags);
            if (buf) {
                out.reserve(packed + 1);
                out.push_back(0x00);
                out.insert(out.end(), static_cast<uint8_t*>(buf), static_cast<uint8_t*>(buf) + packed);
                mz_free(buf);
                return out;
            }
        }
        out.reserve(content.size() + 1);
        out.push_back(0xFF);
        out.insert(out.end(), content.begin(), content.end());
        return out;
    }

    bool BatchCodec::Open(std::span<const uint8_t> wire, std::vector<uint8_t>& content) const {
        content.clear();
        if (!compression) {
            if (wire.size() > kMaxInflated)
                return false;
            content.assign(wire.begin(), wire.end());
            return true;
        }
        if (wire.empty())
            return false;
        if (wire[0] == 0xFF) {
            if (wire.size() - 1 > kMaxInflated)
                return false;
            content.assign(wire.begin() + 1, wire.end());
            return true;
        }
        if (wire[0] != 0x00)
            return false;
        // Bound output while inflating, rather than allocating an arbitrarily large
        // heap buffer first. The callback returns zero as soon as the cap is exceeded.
        size_t consumed = wire.size() - 1;
        auto append = [](const void* bytes, int len, void* user) -> int {
            auto& buffer = *static_cast<std::vector<uint8_t>*>(user);
            if (len < 0 || static_cast<size_t>(len) > kMaxInflated - buffer.size())
                return 0;
            const auto* data = static_cast<const uint8_t*>(bytes);
            buffer.insert(buffer.end(), data, data + len);
            return 1;
        };
        const bool ok =
            tinfl_decompress_mem_to_callback(wire.data() + 1, &consumed, append, &content, 0) != 0;
        if (!ok || consumed != wire.size() - 1) {
            content.clear();
            return false;
        }
        return true;
    }

    bool BatchCodec::Split(std::span<const uint8_t> content, const PacketFn& fn) {
        // Validate the entire frame before dispatching anything. A malformed final
        // packet must not partially apply movement or inventory actions in that frame.
        auto parse = [&](bool dispatch) {
            size_t at = 0;
            while (at < content.size()) {
                uint32_t len = 0;
                if (!GetVar(content, at, len) || len == 0 || len > content.size() - at)
                    return false;
                const auto packet = content.subspan(at, len);
                size_t h = 0;
                uint32_t header = 0;
                if (!GetVar(packet, h, header))
                    return false;
                if (dispatch)
                    fn(header & 0x3FF, packet.subspan(h));
                at += len;
            }
            return true;
        };
        return parse(false) && parse(true);
    }
}
