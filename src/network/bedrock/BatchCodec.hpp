#pragma once
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <span>
#include <string>
#include <vector>

namespace perlin {
    class PacketCipher;

    // The batches of one connection, with the compression that its two ends agreed on.
    class BatchCodec {
    public:
        enum class Compression : uint8_t { Deflate = 0x00, Snappy = 0x01, None = 0xFF };

        // The values of the server's network settings.
        void EnableCompression(uint16_t threshold, uint16_t algorithm = 0);
        bool Compressing() const {
            return enabled;
        }
        // Whether a batch of this size is worth compressing, and with what.
        Compression CompressionFor(size_t size) const;
        // Two codecs with the same key seal the same content to the same bytes.
        uint32_t SettingsKey() const;

        static void AppendPacket(std::vector<uint8_t>& content, uint32_t id, std::span<const uint8_t> body);
        // The same bytes as the game's for the same packets.
        std::vector<uint8_t> Seal(std::span<const uint8_t> content) const;
        // For a server that seals much and often: a few percent larger and several times quicker.
        std::vector<uint8_t> SealQuickly(std::span<const uint8_t> content) const;

        // Decrypts and unpacks in place. The packets start at the returned offset.
        std::expected<size_t, std::string> Open(std::vector<uint8_t>& batch, PacketCipher* cipher) const;

        // Calls fn for every packet, or for none when the batch is malformed.
        using PacketFn = std::function<void(uint32_t id, std::span<const uint8_t> body)>;
        static bool Split(std::span<const uint8_t> content, const PacketFn& fn);

    private:
        using Deflate = bool (*)(std::span<const uint8_t> in, std::vector<uint8_t>& out);
        std::vector<uint8_t> SealWith(Deflate deflate, std::span<const uint8_t> content) const;

        bool enabled = false;
        Compression algorithm = Compression::Deflate;
        uint16_t threshold = 0;
    };
}

namespace perlin::batchcodec {
    // The compressors append to out; the decompressors replace it.
    void SnappyCompress(std::span<const uint8_t> in, std::vector<uint8_t>& out);
    bool SnappyDecompress(std::span<const uint8_t> in, std::vector<uint8_t>& out);
    bool RawDeflate(std::span<const uint8_t> in, std::vector<uint8_t>& out);
    bool QuickDeflate(std::span<const uint8_t> in, std::vector<uint8_t>& out);
    bool RawInflate(std::span<const uint8_t> in, std::vector<uint8_t>& out);
}
