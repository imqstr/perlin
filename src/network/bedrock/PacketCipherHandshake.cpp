#include "network/bedrock/PacketCipher.hpp"
#include "network/bedrock/ClientIdentity.hpp"
#include "util/Json.hpp"

namespace perlin {
    bool PacketCipher::InitFromHandshake(const ClientIdentity& identity, const std::string& token,
                                         std::string& error) {
        const auto parts = es384::SplitToken(token);
        if (!parts) {
            error = "malformed handshake token";
            return false;
        }
        const auto header = json::Document::Parse(parts->header);
        const auto payload = json::Document::Parse(parts->payload);
        if (!header || !payload || !header->root()["x5u"].isString() || !payload->root()["salt"].isString()) {
            error = "handshake token has no key or salt";
            return false;
        }
        const es384::Key peer = es384::FromPublicDer(B64UrlDecode(header->root()["x5u"].str()));
        if (!peer) {
            error = "bad server public key";
            return false;
        }
        const auto key =
            es384::SessionKey(identity.Key().get(), peer.get(), B64UrlDecode(payload->root()["salt"].str()));
        if (!key) {
            error = "ECDH failed";
            return false;
        }
        if (!InitWithKey(key->data())) {
            error = "could not start AES";
            return false;
        }
        return true;
    }

}
