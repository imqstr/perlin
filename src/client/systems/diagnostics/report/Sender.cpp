#include "client/systems/diagnostics/report/Sender.hpp"
#include "util/JsonValue.hpp"
#include "util/Log.hpp"

#include <chrono>
#include <exception>
#include <memory>
#include <utility>

namespace perlin::report {
    namespace {
        constexpr int kCreated = 201;

        Failure FailureOf(int status, std::string_view code) {
            if (code == "too_many")
                return Failure::TooMany;
            if (code == "busy")
                return Failure::Busy;
            if (code == "duplicate")
                return Failure::Duplicate;
            if (code.starts_with("missing_"))
                return Failure::Incomplete;
            if (code.starts_with("too_long_"))
                return Failure::TooLong;
            if (code == "too_large" || code == "log_too_large" || status == 413)
                return Failure::TooLarge;
            if (code == "not_found" || code == "post_only" || status == 404 || status == 405)
                return Failure::Gone;
            if (status == 429)
                return Failure::Busy;
            return status >= 500 || status < 400 ? Failure::Trouble : Failure::Refused;
        }
    }

    FailureText TextOf(Failure failure) {
        switch (failure) {
        case Failure::None:
            break;
        case Failure::Offline:
            return {"perlin.report.failed.offline",
                    "Could not reach the report server. Check your internet connection and try again."};
        case Failure::TooMany:
            return {"perlin.report.failed.tooMany",
                    "You have sent several reports already. Try again in an hour, or tomorrow."};
        case Failure::Busy:
            return {"perlin.report.failed.busy",
                    "The report server takes no more reports today. Try again tomorrow."};
        case Failure::Duplicate:
            return {"perlin.report.failed.duplicate", "The same report has already arrived."};
        case Failure::Incomplete:
            return {"perlin.report.failed.incomplete", "Fill in the title and the description."};
        case Failure::TooLong:
            return {"perlin.report.failed.tooLong", "The text is too long. Shorten it and try again."};
        case Failure::TooLarge:
            return {"perlin.report.failed.tooLarge", "The report with its logs is too large to send."};
        case Failure::Refused:
            return {"perlin.report.failed.refused",
                    "The report server could not read the report. Update Perlin and try again."};
        case Failure::Trouble:
            return {"perlin.report.failed.trouble",
                    "The report server could not pass the report on. Try again in a few minutes."};
        case Failure::Gone:
            return {"perlin.report.failed.gone",
                    "This version of Perlin can no longer send reports. Update Perlin and try again."};
        }
        return {"", ""};
    }

    Outcome ReadAnswer(int status, std::string_view body) {
        if (status == 0)
            return {{}, Failure::Offline};
        json::Value answer;
        std::string error;
        const bool readable = json::Value::Parse(std::string(body), answer, error);
        const auto text = [&](const char* name) {
            const json::Value* value = readable ? answer.Find(name) : nullptr;
            return value ? value->StringOr("") : std::string();
        };
        if (status == kCreated)
            return {text("id"), Failure::None, text("key")};
        return {{}, FailureOf(status, text("error"))};
    }

    Sender::Sender(Prepare prepare, Background background, Arrived arrived)
        : prepare(std::move(prepare)), background(std::move(background)), arrived(std::move(arrived)) {}

    bool Sender::Send(const Draft& draft) {
        if (outcome.valid() || !Complete(draft))
            return false;
        auto task = std::make_shared<std::packaged_task<Outcome()>>(prepare(draft));
        outcome = task->get_future();
        sending = draft;
        status = {State::Sending};
        const bool accepted = background([task] {
            (*task)();
        });
        if (!accepted) {
            outcome = {};
            status = {State::Failed, {}, Failure::Trouble};
        }
        return accepted;
    }

    const Status& Sender::Update() {
        if (outcome.valid() && outcome.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            Outcome result{{}, Failure::Trouble};
            try {
                result = outcome.get();
            } catch (const std::exception& error) {
                LogError("report", "could not prepare the report: {}", error.what());
            }
            const State state = result.failure == Failure::None ? State::Sent : State::Failed;
            status = {state, result.id, result.failure};
            if (state == State::Sent && arrived)
                arrived(sending, result);
        }
        return status;
    }

    void Sender::Write() {
        if (!outcome.valid())
            status = {};
    }
}
