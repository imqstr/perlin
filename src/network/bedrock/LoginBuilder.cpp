#include "network/bedrock/LoginBuilder.hpp"

#include "network/bedrock/ClientIdentity.hpp"
#include "network/bedrock/LoginClaims.hpp"
#include "util/Json.hpp"

#include <ctime>
#include <vector>

namespace perlin {
    namespace {
        std::string SignLink(const ClientIdentity& identity, const auto& payload) {
            return es384::SignToken(identity.Key().get(),
                                    json::Write(claims::Header{.x5u = identity.PublicKeyB64()}),
                                    json::Write(payload));
        }
    }

    std::string BuildIdentityJson(int protocol, ClientIdentity& identity, const std::string* onlineChainJson,
                                  std::string& error, const std::string& displayName,
                                  const std::string& playerUuid) {
        const std::string& mpToken = identity.MultiplayerToken();
        const std::string cpk = identity.PublicKeyB64();
        if (!identity.Valid() || mpToken.empty() || cpk.empty()) {
            error = "no client identity";
            return {};
        }
        if (!SendsCertificateChain(protocol))
            return json::WriteLine(claims::TokenIdentity{onlineChainJson ? 0 : 2, mpToken});
        if (!onlineChainJson) {
            claims::Chain self;
            self.chain.clear();
            if (!displayName.empty()) {
                const int64_t now = static_cast<int64_t>(std::time(nullptr));
                claims::SelfSignedLink link;
                link.exp = now + 6 * 3600;
                link.nbf = now - 6 * 3600;
                link.identityPublicKey = cpk;
                link.extraData.displayName = displayName;
                link.extraData.identity = playerUuid.empty() ? RandomUuid() : playerUuid;
                const std::string jwt = SignLink(identity, link);
                if (jwt.empty()) {
                    error = "could not sign the offline identity";
                    return {};
                }
                self.chain.push_back(jwt);
            }
            return json::Write(claims::Identity{json::Write(self), 2, mpToken});
        }

        claims::Chain chain;
        chain.chain.clear();
        std::vector<std::string> issued;
        if (auto doc = json::Document::Parse(*onlineChainJson))
            for (const json::View link : doc->root()["chain"].items())
                issued.push_back(link.str());
        if (!issued.empty()) {
            std::string x5u;
            if (const auto token = es384::SplitToken(issued.front()))
                if (auto header = json::Document::Parse(token->header))
                    x5u = header->root()["x5u"].str();
            const int64_t now = static_cast<int64_t>(std::time(nullptr));
            claims::ChainLink link;
            link.exp = now + 6 * 3600;
            link.nbf = now - 6 * 3600;
            link.identityPublicKey = x5u;
            const std::string first = SignLink(identity, link);
            if (first.empty() || x5u.empty()) {
                error = "the certificate chain from the Minecraft service is malformed";
                return {};
            }
            chain.chain.push_back(first);
            for (std::string& jwt : issued)
                chain.chain.push_back(std::move(jwt));
        }
        return json::Write(claims::Identity{json::Write(chain), 0, mpToken});
    }
}
