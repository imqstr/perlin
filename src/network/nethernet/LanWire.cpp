#include "network/nethernet/LanWire.hpp"
#include "util/VarInt.hpp"

#include <algorithm>
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/sha.h>
#include <utility>

namespace perlin::lan::wire {
    namespace {
        constexpr size_t kHeaderSize = 20;
        constexpr size_t kMessageHeaderSize = 32;
        constexpr size_t kReliableHeaderSize = 44;
        constexpr size_t kDeclaredTextLimit = 1140;

        const uint8_t* Key() {
            static uint8_t key[32];
            static const bool once = [] {
                const uint8_t id[8] = {0xef, 0xbe, 0xad, 0xde, 0, 0, 0, 0};
                SHA256(id, sizeof id, key);
                return true;
            }();
            (void)once;
            return key;
        }

        bool Ecb(bool encrypt, const std::vector<uint8_t>& in, std::vector<uint8_t>& out) {
            EVP_CIPHER_CTX* ctx = EVP_CIPHER_CTX_new();
            if (!ctx)
                return false;
            out.assign(in.size() + 16, 0);
            int n = 0, m = 0;
            const bool ok =
                EVP_CipherInit_ex(ctx, EVP_aes_256_ecb(), nullptr, Key(), nullptr, encrypt ? 1 : 0) == 1 &&
                EVP_CIPHER_CTX_set_padding(ctx, 0) == 1 &&
                EVP_CipherUpdate(ctx, out.data(), &n, in.data(), static_cast<int>(in.size())) == 1 &&
                EVP_CipherFinal_ex(ctx, out.data() + n, &m) == 1;
            EVP_CIPHER_CTX_free(ctx);
            out.resize(ok ? static_cast<size_t>(n + m) : 0);
            return ok;
        }

        std::vector<uint8_t> Hmac(const std::vector<uint8_t>& data) {
            std::vector<uint8_t> mac(32);
            unsigned len = 0;
            HMAC(EVP_sha256(), Key(), 32, data.data(), data.size(), mac.data(), &len);
            return mac;
        }

        void PutU16(std::vector<uint8_t>& b, uint16_t v) {
            for (int i = 0; i < 2; i++)
                b.push_back(static_cast<uint8_t>(v >> (8 * i)));
        }
        void PutU32(std::vector<uint8_t>& b, uint32_t v) {
            for (int i = 0; i < 4; i++)
                b.push_back(static_cast<uint8_t>(v >> (8 * i)));
        }
        void PutU64(std::vector<uint8_t>& b, uint64_t v) {
            for (int i = 0; i < 8; i++)
                b.push_back(static_cast<uint8_t>(v >> (8 * i)));
        }
        uint64_t GetLe(const uint8_t* p, int n) {
            uint64_t v = 0;
            for (int i = 0; i < n; i++)
                v |= static_cast<uint64_t>(p[i]) << (8 * i);
            return v;
        }

        void PutHeader(std::vector<uint8_t>& out, size_t size, Kind kind, const Packet& packet) {
            PutU16(out, static_cast<uint16_t>(size));
            PutU16(out, kind);
            PutU64(out, packet.sender);
            PutU64(out, packet.version);
        }

        bool ReadMessage(std::span<const uint8_t> message, Packet& packet) {
            if (message.size() < kMessageHeaderSize || GetLe(message.data() + 2, 2) != Message ||
                GetLe(message.data() + 4, 8) != packet.sender ||
                GetLe(message.data() + 12, 8) != packet.version)
                return false;
            const uint64_t recipient = GetLe(message.data() + 20, 8);
            if (!recipient || (packet.recipient && packet.recipient != recipient))
                return false;
            const size_t size = message.size() - kMessageHeaderSize;
            const uint64_t declared = GetLe(message.data() + 28, 4);
            if (GetLe(message.data(), 2) != kMessageHeaderSize + declared ||
                (declared != size && !(declared == kDeclaredTextLimit && size > declared)))
                return false;
            packet.recipient = recipient;
            packet.text.assign(message.begin() + kMessageHeaderSize, message.end());
            return true;
        }
    }

    std::vector<uint8_t> Encode(const Packet& packet) {
        if (packet.text.size() > kMaxDatagramSize - kMessageHeaderSize - kReliableHeaderSize - 48 ||
            packet.advertisement.size() > kMaxDatagramSize - kHeaderSize - 48)
            return {};
        std::vector<uint8_t> plain;
        const bool message = packet.kind == Message || packet.kind == ReliableMessage;
        const bool reliable = packet.kind == ReliableMessage || packet.kind == Ack;
        if (reliable) {
            const size_t size = kReliableHeaderSize + (message ? kMessageHeaderSize + packet.text.size() : 0);
            PutHeader(plain, size, packet.kind, packet);
            PutU64(plain, packet.recipient);
            PutU64(plain, packet.stream);
            PutU64(plain, packet.sequence);
        }
        if (message) {
            // Bedrock caps the inner length field and sends the entire signal, even inside a reliable envelope.
            const size_t declared = std::min(packet.text.size(), kDeclaredTextLimit);
            PutHeader(plain, kMessageHeaderSize + declared, Message, packet);
            PutU64(plain, packet.recipient);
            PutU32(plain, static_cast<uint32_t>(declared));
            plain.insert(plain.end(), packet.text.begin(), packet.text.end());
        } else if (!reliable) {
            PutHeader(plain, kHeaderSize + packet.advertisement.size(), packet.kind, packet);
            plain.insert(plain.end(), packet.advertisement.begin(), packet.advertisement.end());
        }
        std::vector<uint8_t> out = Hmac(plain);
        const uint8_t pad = static_cast<uint8_t>(16 - plain.size() % 16);
        plain.insert(plain.end(), pad, pad);
        std::vector<uint8_t> cipher;
        if (!Ecb(true, plain, cipher))
            return {};
        out.insert(out.end(), cipher.begin(), cipher.end());
        return out;
    }

    bool Decode(std::span<const uint8_t> datagram, Packet& packet) {
        if (datagram.size() < 48 || datagram.size() > kMaxDatagramSize || (datagram.size() - 32) % 16 != 0)
            return false;
        std::vector<uint8_t> cipher(datagram.begin() + 32, datagram.end()), plain;
        if (!Ecb(false, cipher, plain) || plain.empty())
            return false;
        const uint8_t pad = plain.back();
        if (pad == 0 || pad > 16 || pad > plain.size())
            return false;
        plain.resize(plain.size() - pad);
        const std::vector<uint8_t> mac = Hmac(plain);
        if (CRYPTO_memcmp(mac.data(), datagram.data(), mac.size()) != 0 || plain.size() < kHeaderSize)
            return false;
        const auto size = GetLe(plain.data(), 2);
        if (size < kHeaderSize || size > plain.size())
            return false;
        packet = {};
        packet.kind = static_cast<Kind>(GetLe(plain.data() + 2, 2));
        packet.sender = GetLe(plain.data() + 4, 8);
        packet.version = GetLe(plain.data() + 12, 8);
        if (!packet.sender || packet.version > kReliableVersion)
            return false;
        if (packet.kind == Request || packet.kind == Response) {
            packet.advertisement.assign(plain.begin() + kHeaderSize, plain.end());
            return true;
        }
        if (packet.kind == Message)
            return ReadMessage(plain, packet);
        if ((packet.kind != ReliableMessage && packet.kind != Ack) || plain.size() < kReliableHeaderSize ||
            packet.version != kReliableVersion || size != plain.size())
            return false;
        packet.recipient = GetLe(plain.data() + 20, 8);
        packet.stream = GetLe(plain.data() + 28, 8);
        packet.sequence = GetLe(plain.data() + 36, 8);
        if (!packet.recipient || !packet.stream || !packet.sequence)
            return false;
        if (packet.kind == Ack)
            return plain.size() == kReliableHeaderSize;
        const auto inner = std::span(plain).subspan(kReliableHeaderSize);
        return ReadMessage(inner, packet);
    }

    namespace {
        constexpr uint8_t kServerDataVersion = 7;
        constexpr int kLanConnection = 4;

        void PutString(std::vector<uint8_t>& b, const std::string& s) {
            perlin::wire::WriteString(b, s);
        }
        void PutInt(std::vector<uint8_t>& b, int v) {
            perlin::wire::WriteZigzag32(b, v);
        }

        int HexValue(uint8_t c) {
            if (c >= '0' && c <= '9')
                return c - '0';
            if (c >= 'a' && c <= 'f')
                return c - 'a' + 10;
            if (c >= 'A' && c <= 'F')
                return c - 'A' + 10;
            return -1;
        }
    }

    std::vector<uint8_t> EncodeServerData(const ServerData& data) {
        std::vector<uint8_t> plain{kServerDataVersion};
        PutString(plain, data.name);
        PutInt(plain, data.protocol);
        PutString(plain, data.version);
        PutString(plain, data.level);
        PutInt(plain, data.players);
        PutInt(plain, data.maxPlayers);
        PutInt(plain, data.gameType);
        for (const bool flag : {data.editor, data.hardcore, data.onlineAuth, data.selfSignedAuth})
            plain.push_back(flag);
        PutString(plain, data.nonce);
        PutInt(plain, kLanConnection);
        std::vector<uint8_t> out;
        PutU32(out, static_cast<uint32_t>(plain.size() * 2));
        for (const uint8_t byte : plain)
            for (const int digit : {byte >> 4, byte & 15})
                out.push_back(static_cast<uint8_t>("0123456789abcdef"[digit]));
        return out;
    }

    bool ParseServerData(std::span<const uint8_t> body, ServerData& out) {
        if (body.size() < 4)
            return false;
        const auto n = static_cast<uint32_t>(GetLe(body.data(), 4));
        if (n > body.size() - 4 || n % 2 != 0)
            return false;
        std::vector<uint8_t> plain;
        for (uint32_t i = 0; i < n; i += 2) {
            const int hi = HexValue(body[4 + i]), lo = HexValue(body[5 + i]);
            if (hi < 0 || lo < 0)
                return false;
            plain.push_back(static_cast<uint8_t>(hi * 16 + lo));
        }
        perlin::wire::Reader in(plain.data(), plain.size());
        ServerData data;
        uint8_t version = 0;
        int32_t protocol = 0, players = 0, maxPlayers = 0, gameType = 0;
        if (!in.ReadByte(version) || version != kServerDataVersion || !in.ReadString(data.name) ||
            !in.ReadZigzag32(protocol) || !in.ReadString(data.version) || !in.ReadString(data.level) ||
            !in.ReadZigzag32(players) || !in.ReadZigzag32(maxPlayers) || !in.ReadZigzag32(gameType))
            return false;
        data.protocol = protocol;
        data.players = players;
        data.maxPlayers = maxPlayers;
        data.gameType = gameType;
        for (bool* flag : {&data.editor, &data.hardcore, &data.onlineAuth, &data.selfSignedAuth}) {
            uint8_t value = 0;
            if (!in.ReadByte(value))
                return false;
            *flag = value != 0;
        }
        if (in.Remaining() != 0 && !in.ReadString(data.nonce))
            return false;
        out = std::move(data);
        return true;
    }
}
