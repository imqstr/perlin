#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace perlin::report {
    enum class Kind : uint8_t { Bug, Idea, Crash };

    // The server counts UTF-16 units.
    inline constexpr size_t kTitleLimit = 100;
    inline constexpr size_t kDescriptionLimit = 3500;
    inline constexpr size_t kContactLimit = 64;

    struct Draft {
        Kind kind = Kind::Bug;
        std::string title, description, contact;

        bool operator==(const Draft&) const = default;
    };

    struct System {
        std::string version, commit, os, gpu, renderer, game, place;

        bool operator==(const System&) const = default;
    };

    struct Sharing {
        bool systemInfo = true;
        bool log = true;
        bool playerName = true;
        bool serverAddresses = true;
        bool chatAndCommands = true;

        bool operator==(const Sharing&) const = default;
    };

    struct Report {
        Draft text;
        System system;
        std::string log, previousLog;

        bool operator==(const Report&) const = default;
    };

    size_t Length(std::string_view text);
    std::string Shorten(std::string_view text, size_t limit);
    bool Complete(const Draft& draft);

    std::string ToJson(const Report& report);
    Report FromJson(std::string_view json);

    struct Form {
        std::string contentType, body;
    };
    Form Encode(const Report& report);

    // The run writes what it is made of to its log, so that the next one can still tell it.
    std::string SystemLine(const System& system);
    System ReadSystem(std::string_view log);
}
