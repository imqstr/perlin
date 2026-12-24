#include "network/bedrock/BatchCodec.hpp"
#include "network/bedrock/BatchPipeline.hpp"
#include "network/bedrock/PacketCipher.hpp"
#include "network/bedrock/PacketHeader.hpp"
#include <gtest/gtest.h>
#include <algorithm>
#include <cstdlib>
#include <miniz.h>
#include <random>
#include <string>

using namespace perlin;
using namespace perlin::batchcodec;

TEST(BatchCodec, RandomBlocksRoundTrip) {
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
            EXPECT_TRUE(SnappyDecompress(packed, decoded));
            EXPECT_EQ(decoded, source);
            for (const auto deflate : {RawDeflate, QuickDeflate}) {
                packed.clear();
                EXPECT_TRUE(deflate(source, packed));
                EXPECT_TRUE(RawInflate(packed, decoded));
                EXPECT_EQ(decoded, source);
                if (packed.size() > 1)
                    EXPECT_FALSE(RawInflate(std::span(packed).first(packed.size() / 2), decoded));
            }
        }
    }
}

TEST(BatchCodec, DeflatesToTheGamesBytes) {
    std::string text;
    for (int i = 0; i < 400; ++i)
        text += "{\"slot\":" + std::to_string(i * i * 7 % 99991) + ",\"item\":\"minecraft:stone\"},";
    std::vector<uint8_t> packed;
    ASSERT_TRUE(RawDeflate({reinterpret_cast<const uint8_t*>(text.data()), text.size()}, packed));
    // zlib 1.3.1 at level 7. The levels next to it give other bytes.
    EXPECT_EQ(packed.size(), 1522);
    EXPECT_EQ(mz_crc32(MZ_CRC32_INIT, packed.data(), packed.size()), 0x9a8aa10);
}

TEST(BatchCodec, RejectsBrokenSnappy) {
    std::vector<uint8_t> decoded;
    const std::vector<uint8_t> invalidSnappy{5, 2, 0, 0};
    EXPECT_FALSE(SnappyDecompress(invalidSnappy, decoded));
}

TEST(BatchCodec, CipherCountsPackets) {
    uint8_t key[32] = {};
    PacketCipher sender, receiver, reference;
    EXPECT_TRUE(sender.InitWithKey(key));
    EXPECT_TRUE(receiver.InitWithKey(key));
    EXPECT_TRUE(reference.InitWithKey(key));
    for (int i = 0; i < 20; ++i) {
        std::vector<uint8_t> message(i * 91, static_cast<uint8_t>(i)), cipher = message;
        EXPECT_TRUE(sender.EncryptInPlace(cipher));
        EXPECT_EQ(reference.Encrypt(message), cipher);
        EXPECT_TRUE(receiver.DecryptInPlace(cipher));
        EXPECT_EQ(cipher, message);
    }
}

TEST(BatchCodec, CompressionFollowsTheThreshold) {
    using Compression = BatchCodec::Compression;
    BatchCodec plain;
    std::vector<uint8_t> body(12000, 0x91), content;
    BatchCodec::AppendPacket(content, 144, body);
    BatchCodec::AppendPacket(content, 9, std::vector<uint8_t>{1, 2, 3});
    EXPECT_EQ(plain.Seal(content), content);
    EXPECT_FALSE(plain.Compressing());
    EXPECT_EQ(plain.Open(content, nullptr), size_t{0});
    for (const uint16_t algorithm : {0, 1}) {
        BatchCodec codec;
        codec.EnableCompression(256, algorithm);
        EXPECT_NE(codec.SettingsKey(), plain.SettingsKey());
        EXPECT_EQ(codec.CompressionFor(255), Compression::None);
        EXPECT_EQ(codec.CompressionFor(256), static_cast<Compression>(algorithm));
        for (const std::vector<uint8_t>& source : {content, std::vector<uint8_t>{2, 7, 99}}) {
            auto batch = codec.Seal(source);
            EXPECT_EQ(batch.front(), static_cast<uint8_t>(codec.CompressionFor(source.size())));
            const auto offset = codec.Open(batch, nullptr);
            ASSERT_TRUE(offset);
            EXPECT_TRUE(std::ranges::equal(std::span(batch).subspan(*offset), source));
        }
    }
    BatchCodec never;
    never.EnableCompression(0);
    EXPECT_EQ(never.CompressionFor(1 << 20), Compression::None);
    EXPECT_EQ(never.Seal(content).front(), 0xff);
}

TEST(BatchCodec, WithoutAnAlgorithmBatchesHaveNoCompressorByte) {
    BatchCodec codec;
    codec.EnableCompression(256, 0xFFFF);
    std::vector<uint8_t> content(1000, 3);
    EXPECT_FALSE(codec.Compressing());
    EXPECT_EQ(codec.Seal(content), content);
    EXPECT_EQ(codec.Open(content, nullptr), size_t{0});
}

TEST(BatchCodec, ABatchThatDoesNotShrinkGoesAsItIs) {
    std::mt19937 random(7);
    std::vector<uint8_t> content(300);
    std::ranges::generate(content, random);
    for (const uint16_t algorithm : {0, 1}) {
        BatchCodec codec;
        codec.EnableCompression(256, algorithm);
        for (const auto& batch : {codec.Seal(content), codec.SealQuickly(content)}) {
            EXPECT_EQ(batch.front(), 0xff);
            EXPECT_TRUE(std::ranges::equal(std::span(batch).subspan(1), content));
        }
    }
}

TEST(BatchCodec, RefusesACompressorThatWasNotAgreedOn) {
    BatchCodec deflate, snappy;
    deflate.EnableCompression(1, 0);
    snappy.EnableCompression(1, 1);
    auto batch = snappy.Seal(std::vector<uint8_t>(1000, 3));
    ASSERT_EQ(batch.front(), 1);
    EXPECT_FALSE(deflate.Open(batch, nullptr));
    batch = deflate.Seal(std::vector<uint8_t>(1000, 3));
    ASSERT_EQ(batch.front(), 0);
    EXPECT_FALSE(snappy.Open(batch, nullptr));
}

TEST(BatchCodec, SplitsPackets) {
    std::vector<uint8_t> body(12000, 0x91), content;
    BatchCodec::AppendPacket(content, 144, body);
    BatchCodec::AppendPacket(content, 9, std::vector<uint8_t>{1, 2, 3});
    int packets = 0;
    EXPECT_TRUE(BatchCodec::Split(content, [&](uint32_t id, std::span<const uint8_t> data) {
        EXPECT_TRUE(++packets == 1 ? id == 144 && std::ranges::equal(data, body)
                                   : id == 9 && data.size() == 3);
    }));
    EXPECT_EQ(packets, 2);
    // A malformed tail must not let the packets before it through.
    packets = 0;
    const auto count = [&](uint32_t, std::span<const uint8_t>) {
        ++packets;
    };
    content.push_back(0x80);
    EXPECT_FALSE(BatchCodec::Split(content, count));
    EXPECT_EQ(packets, 0);
    EXPECT_FALSE(BatchCodec::Split(std::vector<uint8_t>{0x80, 0x80, 0x80, 0x80, 0x10}, count));
}

TEST(BatchCodec, RejectsBrokenBatches) {
    const std::vector<uint8_t> body(12000, 0x91);
    BatchCodec codec;
    codec.EnableCompression(256);
    auto broken = codec.Seal(body);
    broken.pop_back();
    EXPECT_FALSE(codec.Open(broken, nullptr));
    // The first copy reaches back to a byte before the start, after a batch that left bytes behind.
    std::vector<uint8_t> tooFar{0x03, 0x02, 0x00}, decoded;
    EXPECT_FALSE(RawInflate(tooFar, decoded));
    // A valid batch that unpacks to more than the limit.
    auto oversized = codec.Seal(std::vector<uint8_t>((64u << 20) + 1));
    EXPECT_FALSE(codec.Open(oversized, nullptr));
}

TEST(BatchCodec, PreparesBatches) {
    std::vector<uint8_t> packed;
    uint8_t key[32] = {};
    PacketCipher sender, receiver;
    ASSERT_TRUE(sender.InitWithKey(key));
    ASSERT_TRUE(receiver.InitWithKey(key));
    BatchCodec codec;
    codec.EnableCompression(256);
    const std::vector<uint8_t> framed{2, 7, 99};
    std::vector<uint8_t> raw{0xff};
    raw.insert(raw.end(), framed.begin(), framed.end());
    const uint32_t barrier[] = {7};
    auto batch = PrepareBatch({raw, NetworkClock::now()}, codec, nullptr, barrier);
    EXPECT_TRUE(batch.error.empty());
    EXPECT_EQ(batch.offset, 1);
    EXPECT_TRUE(batch.barrier);
    EXPECT_EQ(batch.bytes, raw);
    packed.assign(1, 0);
    EXPECT_TRUE(RawDeflate(framed, packed));
    batch = PrepareBatch({packed, NetworkClock::now()}, codec, nullptr, barrier);
    EXPECT_TRUE(batch.error.empty());
    EXPECT_EQ(batch.offset, 0);
    EXPECT_TRUE(batch.barrier);
    EXPECT_EQ(batch.bytes, framed);
    batch = PrepareBatch({{0xff, 0x80}, NetworkClock::now()}, codec, nullptr, barrier);
    EXPECT_TRUE(batch.barrier);
    batch = PrepareBatch({{0x33}, NetworkClock::now()}, codec, nullptr, barrier);
    EXPECT_FALSE(batch.error.empty());
    // Validate the old framing survives in-place encryption/decryption.
    EXPECT_TRUE(sender.EncryptInPlace(raw));
    batch = PrepareBatch({raw, NetworkClock::now()}, codec, &receiver, barrier);
    EXPECT_TRUE(batch.error.empty());
    EXPECT_TRUE(batch.barrier);
    EXPECT_EQ(batch.offset, 1);
}
