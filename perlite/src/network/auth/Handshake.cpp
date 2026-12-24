#include "network/auth/Handshake.hpp"

#include "network/bedrock/Es384.hpp"
#include "util/Base64.hpp"

#include <openssl/rand.h>

namespace perlin::server::auth {

    std::expected<Handshake, std::string> StartHandshake(const std::string& clientKeyB64) {
        const es384::Key client = es384::FromPublicDer(B64UrlDecode(clientKeyB64));
        if (!client)
            return std::unexpected("the login names no usable client key");
        const es384::Key own = es384::Generate();
        std::string salt(16, '\0');
        if (RAND_bytes(reinterpret_cast<unsigned char*>(salt.data()), static_cast<int>(salt.size())) != 1)
            return std::unexpected("no random numbers for the key exchange");
        const auto key = es384::SessionKey(own.get(), client.get(), salt);
        if (!key)
            return std::unexpected("the key exchange failed");
        std::string token = es384::SignToken(
            own.get(), R"({"alg":"ES384","x5u":")" + B64Standard(es384::PublicDer(own.get())) + "\"}",
            R"({"salt":")" + B64Standard(salt) + "\"}");
        if (token.empty())
            return std::unexpected("could not sign the handshake");
        return Handshake{std::move(token), *key};
    }
}
