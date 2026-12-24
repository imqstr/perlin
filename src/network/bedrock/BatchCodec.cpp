#include "network/bedrock/BatchCodec.hpp"
#include "network/bedrock/PacketHeader.hpp"
#include "network/bedrock/PacketCipher.hpp"
#include <miniz.h>
#include <algorithm>
#include <array>
#include <cstring>
#include <limits>
#include <memory>

namespace perlin::batchcodec {
    namespace {
        constexpr size_t kMaxBatch = 64u << 20;
    }

    void SnappyCompress(std::span<const uint8_t> in, std::vector<uint8_t>& out) {
        out.reserve(out.size() + in.size() + in.size() / 65536 * 3 + 8);
        size_t n = in.size();
        do {
            uint8_t b = n & 0x7F;
            n >>= 7;
            out.push_back(n ? (b | 0x80) : b);
        } while (n);
        const auto literal = [&](size_t from, size_t to) {
            while (from < to) {
                const size_t chunk = std::min<size_t>(to - from, 65536);
                const size_t l = chunk - 1;
                if (l < 60) {
                    out.push_back(static_cast<uint8_t>(l << 2));
                } else if (l < 256) {
                    out.push_back(60 << 2);
                    out.push_back(static_cast<uint8_t>(l));
                } else {
                    out.push_back(61 << 2);
                    out.push_back(static_cast<uint8_t>(l & 0xFF));
                    out.push_back(static_cast<uint8_t>(l >> 8));
                }
                out.insert(out.end(), in.data() + from, in.data() + from + chunk);
                from += chunk;
            }
        };
        const auto copy = [&](size_t offset, size_t len) {
            while (len > 0) {
                const size_t l = len >= 68 ? 64 : (len > 64 ? 60 : len);
                out.push_back(static_cast<uint8_t>(((l - 1) << 2) | 2));
                out.push_back(static_cast<uint8_t>(offset & 0xFF));
                out.push_back(static_cast<uint8_t>(offset >> 8));
                len -= l;
            }
        };
        constexpr size_t kBlock = 65536;
        const size_t total = in.size();
        for (size_t base = 0; base < total; base += kBlock) {
            const size_t end = std::min(total, base + kBlock);
            thread_local std::array<int32_t, 1 << 14> table;
            table.fill(-1);
            const auto load = [&](size_t i) {
                return static_cast<uint32_t>(in[i]) | (static_cast<uint32_t>(in[i + 1]) << 8) |
                       (static_cast<uint32_t>(in[i + 2]) << 16) | (static_cast<uint32_t>(in[i + 3]) << 24);
            };
            size_t pos = base, lit = base;
            while (pos + 4 <= end) {
                const uint32_t h = (load(pos) * 0x1e35a7bdu) >> 18;
                const int32_t cand = table[h];
                table[h] = static_cast<int32_t>(pos);
                if (cand >= static_cast<int32_t>(base) && load(static_cast<size_t>(cand)) == load(pos)) {
                    size_t len = 4;
                    while (pos + len < end && in[cand + len] == in[pos + len])
                        len++;
                    literal(lit, pos);
                    copy(pos - static_cast<size_t>(cand), len);
                    pos += len;
                    lit = pos;
                } else {
                    pos++;
                }
            }
            literal(lit, end);
        }
    }

    bool SnappyDecompress(std::span<const uint8_t> packed, std::vector<uint8_t>& out) {
        const uint8_t* in = packed.data();
        const size_t inLen = packed.size();
        out.clear();
        size_t p = 0;
        uint64_t total = 0;
        int shift = 0;
        while (true) {
            if (p >= inLen || shift > 35)
                return false;
            const uint8_t b = in[p++];
            total |= static_cast<uint64_t>(b & 0x7F) << shift;
            shift += 7;
            if (!(b & 0x80))
                break;
        }
        if (total > kMaxBatch)
            return false;
        out.resize(static_cast<size_t>(
            std::min<uint64_t>(total, std::max<uint64_t>(256, std::min<uint64_t>(inLen, 65536) * 4))));
        size_t made = 0;
        // The announced size is not trusted: the buffer only grows with what was really unpacked.
        const auto append = [&](size_t len) {
            if (len > out.size() - made)
                out.resize(std::min(static_cast<size_t>(total), std::max(made + len, out.size() * 2)));
            uint8_t* at = out.data() + made;
            made += len;
            return at;
        };
        while (p < inLen) {
            const uint8_t tag = in[p++];
            const int type = tag & 3;
            if (type == 0) {
                uint64_t len = tag >> 2;
                if (len >= 60) {
                    const int extra = static_cast<int>(len) - 59;
                    if (p + extra > inLen)
                        return false;
                    len = 0;
                    for (int i = 0; i < extra; i++)
                        len |= static_cast<uint64_t>(in[p + i]) << (8 * i);
                    p += extra;
                }
                len += 1;
                if (len > inLen - p || len > total - made)
                    return false;
                std::memcpy(append(static_cast<size_t>(len)), in + p, static_cast<size_t>(len));
                p += static_cast<size_t>(len);
            } else {
                size_t len, offset;
                if (type == 1) {
                    if (p >= inLen)
                        return false;
                    len = 4 + ((tag >> 2) & 7);
                    offset = (static_cast<size_t>(tag >> 5) << 8) | in[p++];
                } else if (type == 2) {
                    if (p + 2 > inLen)
                        return false;
                    len = 1 + (tag >> 2);
                    offset = in[p] | (static_cast<size_t>(in[p + 1]) << 8);
                    p += 2;
                } else {
                    if (p + 4 > inLen)
                        return false;
                    len = 1 + (tag >> 2);
                    offset = static_cast<size_t>(in[p]) | (static_cast<size_t>(in[p + 1]) << 8) |
                             (static_cast<size_t>(in[p + 2]) << 16) | (static_cast<size_t>(in[p + 3]) << 24);
                    p += 4;
                }
                if (offset == 0 || offset > made || len > total - made)
                    return false;
                // Each copy is non-overlapping; grow the already produced
                // pattern exponentially for short repeating backreferences.
                uint8_t* start = append(len);
                size_t copied = std::min(offset, len);
                std::memcpy(start, start - offset, copied);
                while (copied < len) {
                    const size_t count = std::min(copied, len - copied);
                    std::memcpy(start + copied, start, count);
                    copied += count;
                }
            }
        }
        out.resize(made);
        return made == total;
    }

    namespace {
        struct Inflater {
            mz_stream stream{};
            bool initialized = false;
            bool Reset() {
                if (initialized)
                    return mz_inflateReset(&stream) == MZ_OK;
                initialized = mz_inflateInit2(&stream, -MZ_DEFAULT_WINDOW_BITS) == MZ_OK;
                return initialized;
            }
            ~Inflater() {
                if (initialized)
                    mz_inflateEnd(&stream);
            }
        };
    }

    bool QuickDeflate(std::span<const uint8_t> in, std::vector<uint8_t>& out) {
        thread_local const auto compressor = std::make_unique<tdefl_compressor>();
        // Small batches get the thorough search. Big ones, such as chunks, get a greedy one:
        // a few percent larger and several times quicker.
        constexpr int kThorough = 128;
        constexpr int kGreedy = 16 | TDEFL_GREEDY_PARSING_FLAG;
        const auto append = [](const void* bytes, int size, void* user) -> mz_bool {
            const auto* data = static_cast<const uint8_t*>(bytes);
            auto& buffer = *static_cast<std::vector<uint8_t>*>(user);
            buffer.insert(buffer.end(), data, data + size);
            return MZ_TRUE;
        };
        return tdefl_init(compressor.get(), append, &out, in.size() < 8192 ? kThorough : kGreedy) ==
                   TDEFL_STATUS_OKAY &&
               tdefl_compress_buffer(compressor.get(), in.data(), in.size(), TDEFL_FINISH) ==
                   TDEFL_STATUS_DONE;
    }

    bool RawInflate(std::span<const uint8_t> in, std::vector<uint8_t>& out) {
        out.clear();
        if (in.size() > std::numeric_limits<unsigned>::max())
            return false;
        thread_local Inflater cache;
        if (!cache.Reset())
            return false;
        auto& stream = cache.stream;
        stream.next_in = in.data();
        stream.avail_in = static_cast<unsigned>(in.size());
        constexpr size_t chunk = 64 * 1024;
        int rc;
        do {
            const size_t start = out.size();
            // One extra byte lets us distinguish an exact-limit stream from
            // an oversized stream without unbounded allocation.
            const size_t preferred = start == 0 ? std::clamp(in.size(), size_t{256}, chunk)
                                                : std::min(chunk, std::max(start, size_t{256}));
            const size_t space = std::min(preferred, kMaxBatch + 1 - start);
            out.resize(start + space);
            stream.next_out = out.data() + start;
            stream.avail_out = static_cast<unsigned>(space);
            rc = mz_inflate(&stream, MZ_SYNC_FLUSH);
            out.resize(start + space - stream.avail_out);
            if ((rc != MZ_OK && rc != MZ_STREAM_END) || out.size() > kMaxBatch) {
                out.clear();
                return false;
            }
        } while (rc != MZ_STREAM_END);
        return true;
    }
}

namespace perlin {
    void BatchCodec::EnableCompression(uint16_t newThreshold, uint16_t newAlgorithm) {
        // Without an algorithm the batches stay as they were, without the byte that names one.
        enabled = newAlgorithm != 0xFFFF;
        threshold = newThreshold;
        algorithm = newAlgorithm == 1 ? Compression::Snappy : Compression::Deflate;
    }

    BatchCodec::Compression BatchCodec::CompressionFor(size_t size) const {
        return !enabled || threshold == 0 || size < threshold ? Compression::None : algorithm;
    }

    uint32_t BatchCodec::SettingsKey() const {
        return enabled ? static_cast<uint32_t>(algorithm) << 16 | threshold : ~0u;
    }

    void BatchCodec::AppendPacket(std::vector<uint8_t>& content, uint32_t id, std::span<const uint8_t> body) {
        const uint32_t header = wire::PacketHeader{.id = id}.Encode();
        const size_t size = wire::VarUint32Size(header) + body.size();
        wire::WriteVarUint32(content, static_cast<uint32_t>(size));
        wire::WriteVarUint32(content, header);
        content.insert(content.end(), body.begin(), body.end());
    }

    std::vector<uint8_t> BatchCodec::Seal(std::span<const uint8_t> content) const {
        return SealWith(batchcodec::RawDeflate, content);
    }

    std::vector<uint8_t> BatchCodec::SealQuickly(std::span<const uint8_t> content) const {
        return SealWith(batchcodec::QuickDeflate, content);
    }

    std::vector<uint8_t> BatchCodec::SealWith(Deflate deflate, std::span<const uint8_t> content) const {
        if (!enabled)
            return {content.begin(), content.end()};
        std::vector<uint8_t> out;
        const Compression compression = CompressionFor(content.size());
        out.reserve(compression == Compression::None ? content.size() + 1 : content.size() / 2 + 64);
        out.push_back(static_cast<uint8_t>(compression));
        bool compressed = false;
        if (compression == Compression::Snappy) {
            batchcodec::SnappyCompress(content, out);
            compressed = true;
        } else if (compression == Compression::Deflate) {
            compressed = deflate(content, out);
        }
        // What does not get smaller goes as it is.
        if (!compressed || out.size() - 1 >= content.size()) {
            out.assign(1, static_cast<uint8_t>(Compression::None));
            out.insert(out.end(), content.begin(), content.end());
        }
        return out;
    }

    std::expected<size_t, std::string> BatchCodec::Open(std::vector<uint8_t>& batch,
                                                        PacketCipher* cipher) const {
        if (cipher && cipher->Active() && !cipher->DecryptInPlace(batch))
            return std::unexpected("packet checksum mismatch (encryption out of step)");
        if (!enabled)
            return 0;
        if (batch.empty())
            return std::unexpected("empty batch");
        const std::span<const uint8_t> packed = std::span<const uint8_t>(batch).subspan(1);
        std::vector<uint8_t> content;
        const auto compression = static_cast<Compression>(batch.front());
        if (compression != Compression::None && compression != algorithm)
            return std::unexpected("batch with an unexpected compressor " + std::to_string(batch.front()));
        switch (compression) {
        case Compression::None:
            return 1;
        case Compression::Deflate:
            if (!batchcodec::RawInflate(packed, content))
                return std::unexpected("batch raw-inflate failed");
            break;
        case Compression::Snappy:
            if (!batchcodec::SnappyDecompress(packed, content))
                return std::unexpected("batch snappy decompress failed");
            break;
        }
        batch = std::move(content);
        return 0;
    }

    bool BatchCodec::Split(std::span<const uint8_t> content, const PacketFn& fn) {
        const auto parse = [content](const auto& each) {
            wire::Reader reader(content.data(), content.size());
            wire::FramedPacket packet;
            for (;;) {
                const auto result = wire::ReadFramedPacket(reader, packet);
                if (result != wire::PacketReadResult::Packet)
                    return result == wire::PacketReadResult::End;
                each(packet);
            }
        };
        if (!parse([](const wire::FramedPacket&) {}))
            return false;
        return parse([&fn](const wire::FramedPacket& packet) {
            fn(packet.header.id, packet.body);
        });
    }
}
