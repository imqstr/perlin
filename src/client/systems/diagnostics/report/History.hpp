#pragma once

#include "client/systems/diagnostics/report/Report.hpp"
#include "client/systems/diagnostics/report/Sender.hpp"

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace perlin::report {
    enum class Progress : uint8_t { Sent, Working, NeedsInfo, Fixed, NotABug };

    struct Answer {
        Progress progress = Progress::Sent;
        int build = 0; // the first one with the fix, 0 when the developers did not say
        std::string note;

        bool operator==(const Answer&) const = default;
    };
    using Answers = std::map<std::string, Answer, std::less<>>;

    std::string AskForAnswers(const std::vector<std::string>& ids);
    std::optional<Answers> ReadAnswers(int status, std::string_view body);

    struct Past {
        std::string id, title;
        Kind kind = Kind::Bug;
        int64_t sentAt = 0;
        Answer answer;
        bool read = true;

        bool operator==(const Past&) const = default;
    };

    bool HasFix(const Past& past, const Setup& setup);
    // Worth telling by itself. A fix is when the player has it, or has to update by hand.
    bool IsNews(const Past& past, const Setup& setup);
    Draft FollowUp(const Past& past);

    // What this installation has reported, the newest first.
    class History {
    public:
        static History FromJson(std::string_view text);
        std::string ToJson() const;

        void Add(const std::string& id, const Draft& draft, int64_t now);
        bool Take(const Answers& answers);
        bool MarkRead(const Setup& setup);

        std::vector<std::string> Ids() const;
        std::vector<Past> News(const Setup& setup) const;
        const std::vector<Past>& Reports() const {
            return reports;
        }

    private:
        std::vector<Past> reports;
    };
}
