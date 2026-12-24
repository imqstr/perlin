#include "client/systems/diagnostics/report/CrashReport.hpp"
#include "util/JsonValue.hpp"
#include "util/Strings.hpp"

#include <algorithm>
#include <cstdlib>
#include <memory>
#include <utility>

#if __has_include(<cxxabi.h>)
#include <cxxabi.h>
#endif

namespace perlin::crash {
    namespace {
        constexpr int64_t kDay = 24 * 60 * 60;
        constexpr std::ptrdiff_t kReportsPerDay = 3;
        constexpr size_t kHistoryEntries = 100;

        std::string Demangle(const std::string& name) {
#if __has_include(<cxxabi.h>)
            int status = 0;
            const std::unique_ptr<char, decltype(&std::free)> text(
                ::abi::__cxa_demangle(name.c_str(), nullptr, nullptr, &status), &std::free);
            if (status == 0 && text)
                return text.get();
#endif
            return name;
        }

        std::pair<std::string, std::string> SplitName(const std::string& name) {
            const size_t plus = name.rfind("+0x");
            if (plus == std::string::npos)
                return {Demangle(name), {}};
            return {Demangle(name.substr(0, plus)), name.substr(plus)};
        }

        std::string WithoutParameters(std::string name) {
            const size_t close = name.rfind(')');
            if (close == std::string::npos)
                return name;
            int depth = 0;
            for (size_t at = close + 1; at-- > 0;) {
                depth += name[at] == ')' ? 1 : name[at] == '(' ? -1 : 0;
                if (depth == 0)
                    return str::Trim(name.substr(0, at));
            }
            return name;
        }

        bool EndsProcess(std::string_view name) {
            return str::ContainsAny(name, {"abort", "raise", "pthread_kill", "terminate", "__cxa_", "gsignal",
                                           "RaiseException", "CxxThrow", "OnAbort", "OnTerminate"});
        }

        std::string BestFrame(const Trace& trace) {
            std::string named;
            for (const std::string& raw : trace.names) {
                const std::string name = WithoutParameters(SplitName(raw).first);
                if (name.empty() || EndsProcess(name))
                    continue;
                if (name.contains("perlin::"))
                    return name;
                if (named.empty())
                    named = name;
            }
            return named.empty() ? trace.frames.front() : named;
        }
    }

    std::optional<Crash> FindCrash(std::string_view marker, std::string_view previousLog) {
        auto read = ReadMarker(marker);
        if (!read || !previousLog.starts_with(LogOpening(read->run)))
            return std::nullopt;
        auto trace = FindTrace(previousLog, *read);
        if (!trace)
            return std::nullopt;
        report::System system = report::ReadSystem(previousLog);
        if (system.version.empty())
            return std::nullopt;
        return Crash{std::move(*read), std::move(*trace), std::move(system)};
    }

    std::string Title(const Crash& crash) {
        return report::Shorten(str::Cat(crash.marker.reason, " in ", BestFrame(crash.trace)),
                               report::kTitleLimit);
    }

    std::string Description(const Crash& crash) {
        std::string text = crash.trace.heading;
        for (size_t i = 0; i < crash.trace.frames.size(); ++i) {
            const auto [name, offset] = SplitName(crash.trace.names[i]);
            std::string line = str::Cat("\n#", i, " ");
            line += name.empty() ? crash.trace.frames[i]
                                 : str::Cat(name, offset, " [", crash.trace.frames[i], "]");
            if (report::Length(text) + report::Length(line) > report::kDescriptionLimit)
                break;
            text += line;
        }
        return report::Shorten(text, report::kDescriptionLimit);
    }

    std::string Signature(const Crash& crash) {
        return str::Cat(crash.system.version, " ", crash.system.commit, " ", crash.marker.reason, " ",
                        str::Join(crash.marker.frames, " "));
    }

    History History::Parse(std::string_view text) {
        History history;
        json::Value root;
        std::string error;
        if (!json::Value::Parse(std::string(text), root, error))
            return history;
        for (const json::Value& value : root.ArrayOrEmpty()) {
            const json::Value* signature = value.Find("signature");
            const json::Value* at = value.Find("at");
            if (signature && signature->IsString() && at && at->IsNumber())
                history.entries.push_back({signature->StringOr(""), at->IntegerOr()});
        }
        return history;
    }

    std::string History::Dump() const {
        json::Value root = json::Value::MakeArray();
        const size_t first = entries.size() - std::min(entries.size(), kHistoryEntries);
        for (size_t i = first; i < entries.size(); ++i) {
            json::Value entry = json::Value::MakeObject();
            entry.Set("signature", json::Value(entries[i].signature));
            entry.Set("at", json::Value::Integer(entries[i].at));
            root.Push(std::move(entry));
        }
        return root.Dump(2);
    }

    bool History::RoomToday(int64_t now, std::string_view except) const {
        return std::ranges::count_if(entries, [&](const Entry& entry) {
                   return entry.signature != except && std::abs(now - entry.at) < kDay;
               }) < kReportsPerDay;
    }

    bool History::Take(const std::string& signature, int64_t now) {
        const bool sent = std::ranges::find(entries, signature, &Entry::signature) != entries.end();
        if (sent || !RoomToday(now))
            return false;
        entries.push_back({signature, now});
        return true;
    }

    bool History::TakeAgain(const std::string& signature, int64_t now) {
        if (!RoomToday(now, signature))
            return false;
        std::erase_if(entries, [&](const Entry& entry) {
            return entry.signature == signature;
        });
        entries.push_back({signature, now});
        return true;
    }

    std::string StoreForLater(const Outgoing& crash) {
        return str::Cat(json::Value(crash.signature).Dump(), "\n", report::ToJson(crash.report), "\n",
                        crash.report.previousLog);
    }

    std::optional<Outgoing> ReadStored(std::string_view text) {
        const size_t first = text.find('\n');
        const size_t second = first == std::string_view::npos ? first : text.find('\n', first + 1);
        if (second == std::string_view::npos)
            return std::nullopt;
        json::Value signature;
        std::string error;
        if (!json::Value::Parse(std::string(text.substr(0, first)), signature, error))
            return std::nullopt;
        Outgoing crash{signature.StringOr(""), report::FromJson(text.substr(first + 1, second - first - 1)),
                       true};
        crash.report.previousLog = text.substr(second + 1);
        if (crash.signature.empty() || !report::Complete(crash.report.text))
            return std::nullopt;
        return crash;
    }

    Decision Decide(const Remains& remains, bool allowed, int64_t now) {
        Decision decision{.history = remains.history};
        const std::optional<Crash> crash = FindCrash(remains.marker, remains.previousLog);
        decision.crashed = crash.has_value();
        if (!allowed)
            return decision;

        History history = History::Parse(remains.history);
        if (auto stored = ReadStored(remains.stored); stored && history.TakeAgain(stored->signature, now))
            decision.outgoing.push_back(std::move(*stored));
        if (crash) {
            const std::string signature = Signature(*crash);
            if (history.Take(signature, now))
                decision.outgoing.push_back({signature,
                                             {{report::Kind::Crash, Title(*crash), Description(*crash), {}},
                                              crash->system,
                                              {},
                                              remains.previousLog}});
        }
        if (!decision.outgoing.empty())
            decision.history = history.Dump();
        return decision;
    }
}
