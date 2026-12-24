#include "network/bedrock/ClientIdentity.hpp"

#include <openssl/rand.h>
#include "network/Uuid.hpp"

#include "network/bedrock/LoginClaims.hpp"
#include "util/Json.hpp"

#include <array>
#include <cstring>
#include <ctime>
#include <random>

namespace perlin {

    std::string RandomUuid() {
        std::array<uint8_t, 16> bytes{};
        if (RAND_bytes(bytes.data(), static_cast<int>(bytes.size())) != 1) {
            std::random_device rd;
            for (auto& byte : bytes)
                byte = static_cast<uint8_t>(rd());
        }
        return net::FormatUuidV4(bytes);
    }

    ClientIdentity::ClientIdentity() : key(es384::Generate()) {}

    ClientIdentity::ClientIdentity(es384::Key shared) : key(std::move(shared)) {}

    std::string ClientIdentity::PublicKeyB64() const {
        return B64Standard(es384::PublicDer(key.get()));
    }

    std::string ClientIdentity::BuildMultiplayerToken(const std::string& playerName,
                                                      const std::string& uuid) {
        mpToken.clear();
        mpIssuer.clear();
        if (!key)
            return mpToken;
        std::string cpk = PublicKeyB64();
        if (cpk.empty())
            return mpToken;
        int64_t now = static_cast<int64_t>(time(nullptr));
        const claims::Header header{.x5u = cpk};
        claims::Multiplayer payload;
        payload.cpk = cpk;
        payload.xname = playerName;
        payload.identity = uuid;
        payload.leguuid = uuid;
        payload.iat = now;
        payload.nbf = now;
        payload.exp = now + 3600;
        mpToken = es384::SignToken(key.get(), json::Write(header), json::Write(payload));
        return mpToken;
    }

    std::string ClientIdentity::AssertOffer(const std::string& sdp,
                                            const std::string& identityProvider) const {
        if (!key || mpToken.empty())
            return {};
        claims::Fingerprints entries;
        size_t pos = 0;
        const char* kPrefix = "a=fingerprint:";
        while ((pos = sdp.find(kPrefix, pos)) != std::string::npos) {
            size_t eol = sdp.find_first_of("\r\n", pos);
            std::string line = sdp.substr(pos, eol == std::string::npos ? eol : eol - pos);
            std::string rest = line.substr(strlen(kPrefix));
            size_t sp = rest.find(' ');
            entries.fingerprint.push_back(
                {rest.substr(0, sp), sp == std::string::npos ? "" : rest.substr(sp + 1)});
            pos = eol == std::string::npos ? sdp.size() : eol;
        }
        if (entries.fingerprint.empty())
            return {};
        const std::string fps = es384::SignDetached(key.get(), json::Write(entries));
        if (fps.empty())
            return {};

        const std::string assertion = json::Write(claims::Assertion{fps, mpToken});
        // Like the game, name the token's own issuer: its "iss" claim, kept
        // exactly as signed (with its trailing slash).
        std::string provider = identityProvider;
        if (provider.empty())
            if (const auto claims = json::Document::Parse(es384::TokenPayload(mpToken));
                claims && claims->root()["iss"].isString())
                provider = claims->root()["iss"].str();
        if (provider.empty())
            provider = mpIssuer;
        const std::string outer = json::Write(claims::Envelope{assertion, {provider, "default"}});
        std::string env = B64Standard(outer);

        size_t mpos = sdp.find("m=");
        if (mpos == std::string::npos)
            return {};
        size_t bol = sdp.rfind('\n', mpos);
        bol = (bol == std::string::npos) ? 0 : bol + 1;
        return sdp.substr(0, bol) + "a=identity:" + env + "\r\n" + sdp.substr(bol);
    }

}
