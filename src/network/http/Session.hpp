#pragma once

#include "network/http/Http.hpp"
#include <memory>

namespace perlin::http {
    // Sequential requests to the signaling address of one server, written the way the game writes
    // them. Never shared across joins or accounts.
    class Session {
    public:
        struct Connection;
        // An offer follows the first request of a join. A ping is alone.
        enum class Use { Join, Ping };
        explicit Session(Use use = Use::Join);
        ~Session();

        Response Request(const std::string& host, uint16_t port, bool tls, const std::string& method,
                         const std::string& path, const std::string& body, const std::string& contentType,
                         const std::map<std::string, std::string>& headers, int timeoutSecs);

    private:
        std::unique_ptr<Connection> connection;
    };
}
