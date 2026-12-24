#pragma once

#include "network/http/Http.hpp"
#include <memory>

namespace perlin::http {
    // Sequential native requests for one operation. Never shared across joins or accounts.
    class Session {
    public:
        struct Connection;
        Session();
        ~Session();

        Response Request(const std::string& host, uint16_t port, bool tls, const std::string& method,
                         const std::string& path, const std::string& body, const std::string& contentType,
                         const std::map<std::string, std::string>& headers, int timeoutSecs);

    private:
        std::unique_ptr<Connection> connection;
    };
}
