#pragma once

#include "client/systems/diagnostics/report/Report.hpp"

#include <cstdint>
#include <functional>
#include <future>
#include <string>
#include <string_view>

namespace perlin::report {
    enum class Failure : uint8_t {
        None,
        Offline,
        TooMany,
        Busy,
        Duplicate,
        Incomplete,
        TooLong,
        TooLarge,
        Refused,
        Trouble,
        Gone,
    };

    struct FailureText {
        const char* key;
        const char* english;
    };
    FailureText TextOf(Failure failure);

    struct Outcome {
        std::string id;
        Failure failure = Failure::None;

        bool operator==(const Outcome&) const = default;
    };
    Outcome ReadAnswer(int status, std::string_view body);

    enum class State : uint8_t { Writing, Sending, Sent, Failed };

    struct Status {
        State state = State::Writing;
        std::string id;
        Failure failure = Failure::None;

        bool operator==(const Status&) const = default;
    };

    struct Setup {
        bool hasLog = false;
        bool lastRunCrashed = false;
        bool detectsCrashes = false;
    };

    // Sends one report at a time. Only the frame uses it. The job runs elsewhere and hands back its outcome.
    class Sender {
    public:
        using Job = std::function<Outcome()>;
        using Prepare = std::function<Job(const Draft&)>;
        using Background = std::function<bool(std::function<void()>)>;

        Sender(Prepare prepare, Background background);

        bool Send(const Draft& draft);
        const Status& Update();
        void Write();

    private:
        Prepare prepare;
        Background background;
        std::future<Outcome> outcome;
        Status status;
    };
}
