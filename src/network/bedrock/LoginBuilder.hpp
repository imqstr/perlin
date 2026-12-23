#pragma once
#include <string>

namespace perlin {
    class ClientIdentity;

    // Clients on protocol 2193 (1.26.51) and later send the token alone. Older protocols keep the
    // certificate chain, which also names the Xbox title of the sign-in.
    constexpr bool SendsCertificateChain(int protocol) {
        return protocol < 2193;
    }

    std::string BuildIdentityJson(int protocol, ClientIdentity& identity, const std::string* onlineChainJson,
                                  std::string& error, const std::string& displayName = {},
                                  const std::string& playerUuid = {});
}
