#pragma once

#include "client/systems/diagnostics/report/CrashMarker.hpp"
#include "client/systems/diagnostics/report/Report.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace perlin::crash {
    struct Crash {
        Marker marker;
        Trace trace;
        report::System system;
    };

    std::optional<Crash> FindCrash(std::string_view marker, std::string_view previousLog);

    std::string Title(const Crash& crash);
    std::string Description(const Crash& crash);
    // The same for the same crash of the same build, wherever its modules were loaded.
    std::string Signature(const Crash& crash);

    // The crashes that this installation has reported. A report counts before it leaves.
    class History {
    public:
        static History Parse(std::string_view json);
        std::string Dump() const;

        bool Take(const std::string& signature, int64_t now);
        bool TakeAgain(const std::string& signature, int64_t now);

    private:
        struct Entry {
            std::string signature;
            int64_t at = 0;
        };
        bool RoomToday(int64_t now, std::string_view except = {}) const;

        std::vector<Entry> entries;
    };

    struct Outgoing {
        std::string signature;
        report::Report report;
        bool lastTry = false;
    };
    std::string StoreForLater(const Outgoing& crash);
    std::optional<Outgoing> ReadStored(std::string_view text);

    struct Remains {
        std::string marker, stored, history;
        std::string previousLog;
    };
    struct Decision {
        bool crashed = false;
        std::vector<Outgoing> outgoing;
        std::string history;
    };
    Decision Decide(const Remains& remains, bool allowed, int64_t now);
}
