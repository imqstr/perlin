#include "network/Stream.hpp"
#include "network/bedrock/PacketDispatcher.hpp"
#include "protocol/Packets.hpp"

#include <gtest/gtest.h>
#include <array>
#include <utility>
#include <vector>

namespace {
    using namespace perlin;

    template <class P> bool Decode(const std::vector<uint8_t>& bytes, P& packet) {
        net::ReadStream stream(bytes.data(), bytes.size());
        return proto::Read(stream, packet) && stream.remaining() == 0;
    }

    std::vector<uint8_t> PacketBytes(const std::vector<uint8_t>& event, int copies) {
        // Fixed little-endian uint64 handle, with no optional-field flags.
        std::vector<uint8_t> bytes{1, 2, 3, 4, 5, 6, 7, 8};
        for (int i = 0; i < copies; ++i)
            bytes.insert(bytes.end(), event.begin(), event.end());
        return bytes;
    }
}

TEST(SoundPacketsWire, EveryControlRoundTrips) {
    using namespace perlin;
    using Type = proto::SoundDataUpdateType;
    // Independent wire fixtures: these float bytes and tag positions are not
    // produced by the encoder under test. Native 2193 writes seven complete
    // variants; 2225 and later write one variant index, then the uint8 type tag
    // that every alternative carries. Fade is duration, target.
    const std::array<std::vector<uint8_t>, 7> events{
        std::vector<uint8_t>{0},
        std::vector<uint8_t>{1, 0, 0, 0xa0, 0x3f},                // volume 1.25
        std::vector<uint8_t>{2, 0, 0, 0x20, 0x40},                // pitch 2.5
        std::vector<uint8_t>{3, 0, 0, 0, 0x40, 0, 0, 0x80, 0x3e}, // 2s -> .25
        std::vector<uint8_t>{4, 0, 0, 0xc0, 0x3f},                // seek 1.5s
        std::vector<uint8_t>{5},
        std::vector<uint8_t>{6},
    };
    for (int protocol : {2193, 2225, 2259}) {
        const net::context::ScopedSettings context({protocol, -1});
        for (size_t i = 0; i < events.size(); ++i) {
            auto event = events[i];
            if (protocol != 2193)
                event.insert(event.begin(), static_cast<uint8_t>(i));
            const auto bytes = PacketBytes(event, protocol == 2193 ? 7 : 1);
            proto::ClientboundUpdateSoundDataPacket received;
            EXPECT_TRUE(Decode(bytes, received)) << "literal event decodes through selected protocol facade";
            EXPECT_EQ(received.serverSoundHandle, UINT64_C(0x0807060504030201))
                << "server handle remains a fixed little-endian uint64";
            EXPECT_EQ(received.update.type, static_cast<Type>(i)) << "event kind survives the version bridge";
            if (i == 1)
                EXPECT_EQ(received.update.volume, 1.25f) << "volume payload is retained";
            if (i == 2)
                EXPECT_EQ(received.update.pitch, 2.5f) << "pitch payload is retained";
            if (i == 3) {
                EXPECT_EQ(received.update.duration, 2.0f) << "fade decodes duration before target volume";
                EXPECT_EQ(received.update.targetVolume, 0.25f);
            }
            if (i == 4)
                EXPECT_EQ(received.update.seconds, 1.5f) << "seek payload is retained";

            proto::ClientboundUpdateSoundDataPacket sent;
            sent.serverSoundHandle = UINT64_C(0x0807060504030201);
            sent.update.type = static_cast<Type>(i);
            sent.update.legacyType = static_cast<uint8_t>(i);
            sent.update.volume = 1.25f;
            sent.update.pitch = 2.5f;
            sent.update.duration = 2.0f;
            sent.update.targetVolume = 0.25f;
            sent.update.seconds = 1.5f;
            EXPECT_EQ(net::Encode(sent), bytes)
                << "encoder matches literal variant layout and float ordering";

            auto truncated = bytes;
            truncated.pop_back();
            proto::ClientboundUpdateSoundDataPacket rejected;
            EXPECT_FALSE(Decode(truncated, rejected)) << "a truncated final event fails decoding";
        }
    }
}

TEST(SoundPacketsWire, LoopCountsAreSigned) {
    using namespace perlin;
    // Loop counts are signed: -1, the endless loop scripts ask for, is the byte 1.
    const std::array<std::pair<uint8_t, int32_t>, 4> loops{{{0, 0}, {1, -1}, {2, 1}, {6, 3}}};
    for (int protocol : {2168, 2193, 2225, 2259}) {
        const net::context::ScopedSettings context({protocol, -1});
        for (const auto& [encoded, count] : loops) {
            // Name "a", position (1, -1, 2), volume 1, pitch 2, then the loop count.
            std::vector<uint8_t> bytes{1, 'a', 2, 1, 4, 0, 0, 0x80, 0x3f, 0, 0, 0, 0x40, encoded};
            if (protocol >= 2193)
                bytes.push_back(0); // Listener range check applies.
            bytes.push_back(0);     // No handle.
            if (protocol >= 2193)
                bytes.push_back(0); // No playback position.
            if (protocol >= 2259)
                bytes.insert(bytes.end(), {0, 0}); // No start delay, not attached.
            proto::PlaySoundPacket received;
            EXPECT_TRUE(Decode(bytes, received)) << "loop count decodes as signed";
            EXPECT_EQ(received.loopCount, count);
            EXPECT_EQ(received.coordinates.y, -1) << "the fields before the loop count keep their layout";
            EXPECT_EQ(received.pitch, 2.0f);
        }
    }
}

TEST(SoundPacketsWire, LastLegacyRecordDecides) {
    using namespace perlin;
    using Type = proto::SoundDataUpdateType;
    const net::context::ScopedSettings context({2193, -1});
    const std::vector<uint8_t> volume{1, 0, 0, 0xa0, 0x3f}, pause{5}, resume{6};
    auto bytes = PacketBytes(pause, 6);
    bytes.insert(bytes.end(), volume.begin(), volume.end());
    proto::ClientboundUpdateSoundDataPacket received;
    EXPECT_TRUE(Decode(bytes, received));
    EXPECT_EQ(received.update.type, Type::SetVolume);
    EXPECT_EQ(received.update.volume, 1.25f);
    bytes = PacketBytes(volume, 6);
    bytes.insert(bytes.end(), resume.begin(), resume.end());
    EXPECT_TRUE(Decode(bytes, received)) << "a final event without fields replaces the events before it";
    EXPECT_EQ(received.update.type, Type::Resume);
    EXPECT_FALSE(Decode(PacketBytes(volume, 1), received)) << "2193 requires all seven variant records";
}

TEST(SoundPacketsWire, RejectsUnknownTags) {
    using namespace perlin;
    using Type = proto::SoundDataUpdateType;
    const net::context::ScopedSettings context({2193, -1});
    const std::vector<uint8_t> volume{1, 0, 0, 0xa0, 0x3f};
    // 256 must not become Stop, and 257 to 262 must not become real controls.
    const std::array<std::vector<uint8_t>, 6> unknownTags{
        std::vector<uint8_t>{7},       std::vector<uint8_t>{0xff, 1},
        std::vector<uint8_t>{0x80, 2}, std::vector<uint8_t>{0x81, 2},
        std::vector<uint8_t>{0x86, 2}, std::vector<uint8_t>{0xff, 0xff, 0xff, 0xff, 0x0f},
    };
    net::PacketDispatcher dispatcher;
    int controls = 0;
    dispatcher.On<proto::ClientboundUpdateSoundDataPacket>([&](const auto&) {
        ++controls;
    });
    for (const auto& tag : unknownTags) {
        for (int badCopy = 0; badCopy < 7; ++badCopy) {
            auto bytes = PacketBytes({}, 0);
            for (int copy = 0; copy < 7; ++copy) {
                const auto& record = copy == badCopy ? tag : volume;
                bytes.insert(bytes.end(), record.begin(), record.end());
            }
            proto::ClientboundUpdateSoundDataPacket received;
            received.serverSoundHandle = 999;
            received.update.type = Type::SetPitch;
            received.update.pitch = 3;
            net::ReadStream stream(bytes.data(), bytes.size());
            EXPECT_FALSE(proto::Read(stream, received))
                << "an unknown full-width index in any legacy copy fails decoding";
            EXPECT_FALSE(stream.ok);
            EXPECT_EQ(received.serverSoundHandle, 999)
                << "invalid legacy indices cannot narrow to a known control or update the destination";
            EXPECT_EQ(received.update.type, Type::SetPitch);
            EXPECT_EQ(received.update.pitch, 3);
            EXPECT_EQ(dispatcher.Dispatch(received.kId, bytes.data(), bytes.size()),
                      net::PacketDispatcher::Result::Malformed)
                << "invalid legacy variants never reach a strict sound-control callback";
            EXPECT_EQ(controls, 0);
        }
    }
}
