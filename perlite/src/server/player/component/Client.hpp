#pragma once

namespace perlin::server {
    class Session;
}

namespace perlin::server::player {
    struct Client {
        Session* session;
    };
}
