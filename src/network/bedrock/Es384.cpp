#include "network/bedrock/Es384.hpp"

#include "util/Base64.hpp"

#include <openssl/bn.h>
#include <openssl/crypto.h>
#include <openssl/ecdsa.h>
#include <openssl/evp.h>
#include <openssl/x509.h>

#include <utility>
#include <vector>

namespace perlin::es384 {
    namespace {
        constexpr int kNumberBytes = 48;

        const unsigned char* Bytes(std::string_view s) {
            return reinterpret_cast<const unsigned char*>(s.data());
        }

        struct SignatureFree {
            void operator()(ECDSA_SIG* s) const {
                ECDSA_SIG_free(s);
            }
        };
        using Signature = std::unique_ptr<ECDSA_SIG, SignatureFree>;

        struct DigestFree {
            void operator()(EVP_MD_CTX* c) const {
                EVP_MD_CTX_free(c);
            }
        };
        using Digest = std::unique_ptr<EVP_MD_CTX, DigestFree>;

        struct ContextFree {
            void operator()(EVP_PKEY_CTX* c) const {
                EVP_PKEY_CTX_free(c);
            }
        };
        using Context = std::unique_ptr<EVP_PKEY_CTX, ContextFree>;
    }

    Key Own(EVP_PKEY* key) {
        return key ? Key(key, EVP_PKEY_free) : nullptr;
    }

    Key Generate() {
        return Own(EVP_PKEY_Q_keygen(nullptr, nullptr, "EC", "P-384"));
    }

    Key FromPublicDer(std::string_view der) {
        const unsigned char* p = Bytes(der);
        return Own(d2i_PUBKEY(nullptr, &p, static_cast<long>(der.size())));
    }

    std::string PublicDer(EVP_PKEY* key) {
        unsigned char* der = nullptr;
        const int len = key ? i2d_PUBKEY(key, &der) : 0;
        if (len <= 0)
            return {};
        std::string out(reinterpret_cast<char*>(der), static_cast<size_t>(len));
        OPENSSL_free(der);
        return out;
    }

    std::string Sign(EVP_PKEY* key, std::string_view input) {
        const Digest ctx(EVP_MD_CTX_new());
        size_t len = 0;
        if (!key || !ctx || EVP_DigestSignInit(ctx.get(), nullptr, EVP_sha384(), nullptr, key) != 1 ||
            EVP_DigestSign(ctx.get(), nullptr, &len, Bytes(input), input.size()) != 1)
            return {};
        std::vector<unsigned char> der(len);
        if (EVP_DigestSign(ctx.get(), der.data(), &len, Bytes(input), input.size()) != 1)
            return {};
        const unsigned char* p = der.data();
        const Signature sig(d2i_ECDSA_SIG(nullptr, &p, static_cast<long>(len)));
        if (!sig)
            return {};
        std::string raw(kNumberBytes * 2, '\0');
        auto* out = reinterpret_cast<unsigned char*>(raw.data());
        if (BN_bn2binpad(ECDSA_SIG_get0_r(sig.get()), out, kNumberBytes) != kNumberBytes ||
            BN_bn2binpad(ECDSA_SIG_get0_s(sig.get()), out + kNumberBytes, kNumberBytes) != kNumberBytes)
            return {};
        return raw;
    }

    bool Verify(EVP_PKEY* key, std::string_view input, std::string_view signature) {
        if (!key || signature.size() != kNumberBytes * 2)
            return false;
        const Signature sig(ECDSA_SIG_new());
        BIGNUM* r = BN_bin2bn(Bytes(signature), kNumberBytes, nullptr);
        BIGNUM* s = BN_bin2bn(Bytes(signature) + kNumberBytes, kNumberBytes, nullptr);
        if (!sig || !r || !s || ECDSA_SIG_set0(sig.get(), r, s) != 1) {
            BN_free(r);
            BN_free(s);
            return false;
        }
        unsigned char* der = nullptr;
        const int len = i2d_ECDSA_SIG(sig.get(), &der);
        const Digest ctx(EVP_MD_CTX_new());
        const bool ok =
            len > 0 && ctx && EVP_DigestVerifyInit(ctx.get(), nullptr, EVP_sha384(), nullptr, key) == 1 &&
            EVP_DigestVerify(ctx.get(), der, static_cast<size_t>(len), Bytes(input), input.size()) == 1;
        OPENSSL_free(der);
        return ok;
    }

    std::optional<Token> SplitToken(std::string_view token) {
        const size_t a = token.find('.');
        const size_t b = a == std::string_view::npos ? a : token.find('.', a + 1);
        if (b == std::string_view::npos)
            return std::nullopt;
        return Token{B64UrlDecode(token.substr(0, a)), B64UrlDecode(token.substr(a + 1, b - a - 1)),
                     B64UrlDecode(token.substr(b + 1)), token.substr(0, b)};
    }

    std::string TokenPayload(std::string_view token) {
        auto parts = SplitToken(token);
        return parts ? std::move(parts->payload) : std::string();
    }

    std::string SignToken(EVP_PKEY* key, std::string_view header, std::string_view payload) {
        const std::string input = B64Url(header) + "." + B64Url(payload);
        const std::string signature = Sign(key, input);
        return signature.empty() ? std::string() : input + "." + B64Url(signature);
    }

    std::string SignDetached(EVP_PKEY* key, std::string_view payload) {
        const std::string header = B64Url(R"({"alg":"ES384"})");
        const std::string signature = Sign(key, header + "." + B64Url(payload));
        return signature.empty() ? std::string() : header + ".." + B64Url(signature);
    }

    std::optional<std::array<uint8_t, 32>> SessionKey(EVP_PKEY* own, EVP_PKEY* peer, std::string_view salt) {
        const Context derive(own && peer ? EVP_PKEY_CTX_new(own, nullptr) : nullptr);
        size_t len = 0;
        if (!derive || EVP_PKEY_derive_init(derive.get()) != 1 ||
            EVP_PKEY_derive_set_peer(derive.get(), peer) != 1 ||
            EVP_PKEY_derive(derive.get(), nullptr, &len) != 1)
            return std::nullopt;
        std::vector<unsigned char> material(salt.begin(), salt.end());
        material.resize(salt.size() + len);
        std::array<uint8_t, 32> key{};
        const bool ok =
            EVP_PKEY_derive(derive.get(), material.data() + salt.size(), &len) == 1 &&
            EVP_Digest(material.data(), salt.size() + len, key.data(), nullptr, EVP_sha256(), nullptr) == 1;
        OPENSSL_cleanse(material.data(), material.size());
        return ok ? std::optional(key) : std::nullopt;
    }
}
