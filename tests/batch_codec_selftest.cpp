#include "network/bedrock/BatchCodec.hpp"
#include "network/bedrock/BatchPipeline.hpp"
#include "network/bedrock/PacketCipher.hpp"
#include "network/bedrock/PacketHeader.hpp"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <random>

using namespace perlin;
using namespace perlin::batchcodec;
#define CHECK(x)                                                                                             \
    do {                                                                                                     \
        if (!(x)) {                                                                                          \
            std::fprintf(stderr, "failed line %d: %s\n", __LINE__, #x);                                      \
            std::abort();                                                                                    \
        }                                                                                                    \
    } while (false)
int main() {
    std::mt19937 random(213);
    std::vector<uint8_t> packed, decoded;
    for (size_t n : {size_t(0), size_t(1), size_t(3), size_t(60), size_t(1024), size_t(65536), size_t(262144),
                     size_t(1048576)}) {
        for (int kind = 0; kind < 3; ++kind) {
            std::vector<uint8_t> source(n);
            for (size_t i = 0; i < n; ++i)
                source[i] = kind == 0 ? 42 : kind == 1 ? i % 13 : random();
            packed.clear();
            SnappyCompress(source, packed);
            CHECK(SnappyDecompress(packed, decoded) && decoded == source);
            packed.clear();
            CHECK(RawDeflate(source, packed));
            CHECK(RawInflate(packed, decoded) && decoded == source);
            if (packed.size() > 1)
                CHECK(!RawInflate(std::span(packed).first(packed.size() / 2), decoded));
        }
    }
    const std::vector<uint8_t> invalidSnappy{5, 2, 0, 0};
    CHECK(!SnappyDecompress(invalidSnappy, decoded));
    uint8_t key[32] = {};
    PacketCipher sender, receiver, reference;
    CHECK(sender.InitWithKey(key) && receiver.InitWithKey(key) && reference.InitWithKey(key));
    for (int i = 0; i < 20; ++i) {
        std::vector<uint8_t> message(i * 91, static_cast<uint8_t>(i)), cipher = message;
        CHECK(sender.EncryptInPlace(cipher) && reference.Encrypt(message) == cipher);
        CHECK(receiver.DecryptInPlace(cipher) && cipher == message);
    }
    using Compression = BatchCodec::Compression;
    BatchCodec plain;
    std::vector<uint8_t> body(12000, 0x91), content;
    BatchCodec::AppendPacket(content, 144, body);
    BatchCodec::AppendPacket(content, 9, std::vector<uint8_t>{1, 2, 3});
    CHECK(plain.Seal(content) == content);
    CHECK(!plain.Compressing() && plain.Open(content, nullptr) == size_t{0});
    for (const uint16_t algorithm : {0, 1, 0xFFFF}) {
        BatchCodec codec;
        codec.EnableCompression(256, algorithm);
        CHECK(codec.SettingsKey() != plain.SettingsKey());
        CHECK(codec.CompressionFor(255) == Compression::None);
        CHECK(codec.CompressionFor(256) == static_cast<Compression>(algorithm));
        for (const std::vector<uint8_t>& source : {content, std::vector<uint8_t>{2, 7, 99}}) {
            auto batch = codec.Seal(source);
            CHECK(batch.front() == static_cast<uint8_t>(codec.CompressionFor(source.size())));
            const auto offset = codec.Open(batch, nullptr);
            CHECK(offset && std::ranges::equal(std::span(batch).subspan(*offset), source));
        }
    }
    BatchCodec never;
    never.EnableCompression(0);
    CHECK(never.CompressionFor(1 << 20) == Compression::None);

    int packets = 0;
    CHECK(BatchCodec::Split(content, [&](uint32_t id, std::span<const uint8_t> data) {
        CHECK(++packets == 1 ? id == 144 && std::ranges::equal(data, body) : id == 9 && data.size() == 3);
    }));
    CHECK(packets == 2);
    // A malformed tail must not let the packets before it through.
    packets = 0;
    const auto count = [&](uint32_t, std::span<const uint8_t>) {
        ++packets;
    };
    content.push_back(0x80);
    CHECK(!BatchCodec::Split(content, count) && packets == 0);
    CHECK(!BatchCodec::Split(std::vector<uint8_t>{0x80, 0x80, 0x80, 0x80, 0x10}, count));

    BatchCodec codec;
    codec.EnableCompression(256);
    auto broken = codec.Seal(body);
    broken.pop_back();
    CHECK(!codec.Open(broken, nullptr));
    // A valid batch that unpacks to more than the limit.
    auto oversized = codec.Seal(std::vector<uint8_t>((64u << 20) + 1));
    CHECK(!codec.Open(oversized, nullptr));

    const std::vector<uint8_t> framed{2, 7, 99};
    std::vector<uint8_t> raw{0xff};
    raw.insert(raw.end(), framed.begin(), framed.end());
    const uint32_t barrier[] = {7};
    auto batch = PrepareBatch({raw, NetworkClock::now()}, codec, nullptr, barrier);
    CHECK(batch.error.empty() && batch.offset == 1 && batch.barrier && batch.bytes == raw);
    packed.assign(1, 0);
    CHECK(RawDeflate(framed, packed));
    batch = PrepareBatch({packed, NetworkClock::now()}, codec, nullptr, barrier);
    CHECK(batch.error.empty() && batch.offset == 0 && batch.barrier && batch.bytes == framed);
    batch = PrepareBatch({{0xff, 0x80}, NetworkClock::now()}, codec, nullptr, barrier);
    CHECK(batch.barrier);
    batch = PrepareBatch({{0x33}, NetworkClock::now()}, codec, nullptr, barrier);
    CHECK(!batch.error.empty());
    // Validate the old framing survives in-place encryption/decryption.
    CHECK(sender.EncryptInPlace(raw));
    batch = PrepareBatch({raw, NetworkClock::now()}, codec, &receiver, barrier);
    CHECK(batch.error.empty() && batch.barrier && batch.offset == 1);
    std::puts("batch codec selftest passed");
}
