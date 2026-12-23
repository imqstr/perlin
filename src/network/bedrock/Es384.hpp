#pragma once
#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

using EVP_PKEY = struct evp_pkey_st;

// The P-384 keys and signed tokens that the game signs in with.
namespace perlin::es384 {

    using Key = std::shared_ptr<EVP_PKEY>;

    Key Own(EVP_PKEY* key);
    Key Generate();
    Key FromPublicDer(std::string_view der);
    std::string PublicDer(EVP_PKEY* key);

    // A signature is its two numbers, 48 bytes each.
    std::string Sign(EVP_PKEY* key, std::string_view input);
    bool Verify(EVP_PKEY* key, std::string_view input, std::string_view signature);

    struct Token {
        std::string header;
        std::string payload;
        std::string signature;
        std::string_view signedText;
    };
    // signedText points into the token.
    std::optional<Token> SplitToken(std::string_view token);
    // Empty for a malformed token.
    std::string TokenPayload(std::string_view token);
    std::string SignToken(EVP_PKEY* key, std::string_view header, std::string_view payload);
    // A token whose payload travels separately.
    std::string SignDetached(EVP_PKEY* key, std::string_view payload);

    // The AES key that both ends of a connection derive from the handshake.
    std::optional<std::array<uint8_t, 32>> SessionKey(EVP_PKEY* own, EVP_PKEY* peer, std::string_view salt);
}
