#pragma once
#include <functional>
#include <string>

namespace perlin::server {
    // What the server says without a player to say it to: into the log, or to the plugin that runs a
    // command.
    class Console {
    public:
        void Say(const std::string& text);
        // Everything that is said while `run` runs.
        std::string Collect(const std::function<void()>& run);

    private:
        std::string* collected = nullptr;
    };
}
