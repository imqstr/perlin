#pragma once
#include "network/bedrock/Es384.hpp"
#include "util/Base64.hpp"

#include <string>
#include <utility>

namespace perlin {

    class ClientIdentity {
    public:
        ClientIdentity();
        explicit ClientIdentity(es384::Key shared);

        bool Valid() const {
            return key != nullptr;
        }

        std::string PublicKeyB64() const;

        std::string BuildMultiplayerToken(const std::string& playerName, const std::string& uuid);
        const std::string& MultiplayerToken() const {
            return mpToken;
        }
        void SetMultiplayerToken(std::string token, std::string issuer) {
            mpToken = std::move(token);
            mpIssuer = std::move(issuer);
        }

        std::string AssertOffer(const std::string& sdp, const std::string& identityProvider = {}) const;

        const es384::Key& Key() const {
            return key;
        }

    private:
        es384::Key key;
        std::string mpToken;
        std::string mpIssuer;
    };

    std::string RandomUuid();

}
