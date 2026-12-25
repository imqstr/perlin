#include "client/systems/diagnostics/report/History.hpp"
#include "util/JsonValue.hpp"
#include "util/Strings.hpp"

#include <algorithm>
#include <array>
#include <iterator>
#include <utility>

namespace perlin::report {
    namespace {
        constexpr size_t kKept = 50;
        constexpr size_t kNoteLimit = 200;

        constexpr std::array<std::string_view, 5> kProgress{"sent", "working", "needs_info", "fixed",
                                                            "not_a_bug"};
        constexpr std::array<std::string_view, 3> kKinds{"bug", "idea", "crash"};

        template <typename T, size_t N>
        T Named(const std::array<std::string_view, N>& names, const json::Value* name) {
            const auto at = std::ranges::find(names, name ? name->StringOr("") : std::string());
            return at == names.end() ? T{} : static_cast<T>(at - names.begin());
        }

        std::string TextOf(const json::Value& object, const char* name) {
            const json::Value* value = object.Find(name);
            return value ? value->StringOr("") : std::string();
        }

        double NumberOf(const json::Value& object, const char* name) {
            const json::Value* value = object.Find(name);
            return value ? value->NumberOr(0) : 0;
        }

        Answer ReadAnswer(const json::Value& object) {
            return {.progress = Named<Progress>(kProgress, object.Find("state")),
                    .build = static_cast<int>(std::clamp(NumberOf(object, "build"), 0.0, 1e9)),
                    .note = Shorten(TextOf(object, "note"), kNoteLimit)};
        }

        void WriteAnswer(json::Value& object, const Answer& answer) {
            object.Set("state", json::Value(std::string(kProgress[static_cast<size_t>(answer.progress)])));
            if (answer.build)
                object.Set("build", json::Value::Integer(answer.build));
            if (!answer.note.empty())
                object.Set("note", json::Value(answer.note));
        }
    }

    std::optional<Answers> ReadAnswers(int status, std::string_view file) {
        json::Value root;
        std::string error;
        if (status != 200 || !json::Value::Parse(std::string(file), root, error) || !root.IsObject())
            return std::nullopt;
        Answers answers;
        for (const auto& [id, answer] : root.ObjectOrEmpty())
            answers[id] = ReadAnswer(answer);
        return answers;
    }

    bool HasFix(const Past& past, const Setup& setup) {
        return past.answer.progress == Progress::Fixed &&
               (setup.build == 0 || past.answer.build <= setup.build);
    }

    bool IsNews(const Past& past, const Setup& setup) {
        if (past.read || past.deleting)
            return false;
        switch (past.answer.progress) {
        case Progress::Fixed:
            return HasFix(past, setup) || !setup.updates;
        case Progress::NeedsInfo:
        case Progress::NotABug:
            return true;
        case Progress::Sent:
        case Progress::Working:
            break;
        }
        return false;
    }

    Draft FollowUp(const Past& past) {
        const bool fixed = past.answer.progress == Progress::Fixed;
        return {.kind = past.kind == Kind::Idea ? Kind::Idea : Kind::Bug,
                .title =
                    Shorten(str::Cat(fixed ? "Still broken: " : "More about: ", past.title), kTitleLimit),
                .description = str::Cat("This is about report ", past.id, ".\n")};
    }

    History History::FromJson(std::string_view text) {
        History history;
        json::Value root;
        std::string error;
        if (!json::Value::Parse(std::string(text), root, error))
            return history;
        for (const json::Value& entry : root.ArrayOrEmpty()) {
            Past past{.id = TextOf(entry, "id"),
                      .title = TextOf(entry, "title"),
                      .kind = Named<Kind>(kKinds, entry.Find("kind")),
                      .sentAt = static_cast<int64_t>(NumberOf(entry, "sentAt")),
                      .answer = ReadAnswer(entry),
                      .key = TextOf(entry, "key")};
            const json::Value *read = entry.Find("read"), *deleting = entry.Find("deleting");
            past.read = !read || read->BoolOr(true);
            past.deleting = deleting && deleting->BoolOr(false);
            if (!past.id.empty() && history.reports.size() < kKept)
                history.reports.push_back(std::move(past));
        }
        return history;
    }

    std::string History::ToJson() const {
        json::Value root = json::Value::MakeArray();
        for (const Past& past : reports) {
            json::Value entry = json::Value::MakeObject();
            entry.Set("id", json::Value(past.id));
            entry.Set("title", json::Value(past.title));
            entry.Set("kind", json::Value(std::string(kKinds[static_cast<size_t>(past.kind)])));
            entry.Set("sentAt", json::Value::Integer(past.sentAt));
            WriteAnswer(entry, past.answer);
            entry.Set("read", json::Value(past.read));
            if (!past.key.empty())
                entry.Set("key", json::Value(past.key));
            if (past.deleting)
                entry.Set("deleting", json::Value(true));
            root.Push(std::move(entry));
        }
        return root.Dump();
    }

    void History::Add(const Outcome& sent, const Draft& draft, int64_t now) {
        reports.insert(
            reports.begin(),
            Past{.id = sent.id, .title = draft.title, .kind = draft.kind, .sentAt = now, .key = sent.key});
        if (reports.size() > kKept)
            reports.resize(kKept);
    }

    bool History::Take(const Answers& answers) {
        bool changed = false;
        for (Past& past : reports) {
            const auto found = answers.find(past.id);
            Answer answer = found == answers.end() ? Answer{} : found->second;
            if (answer == past.answer)
                continue;
            past.answer = std::move(answer);
            past.read = false;
            changed = true;
        }
        return changed;
    }

    bool History::MarkRead(const Setup& setup) {
        bool changed = false;
        for (Past& past : reports)
            if (IsNews(past, setup))
                past.read = changed = true;
        return changed;
    }

    void History::Delete(std::string_view id) {
        for (Past& past : reports)
            if (past.id == id && !past.key.empty())
                past.deleting = true;
    }

    void History::Remove(std::string_view id) {
        std::erase_if(reports, [&](const Past& past) {
            return past.id == id;
        });
    }

    const Past* History::ToDelete() const {
        const auto at = std::ranges::find_if(reports, &Past::deleting);
        return at == reports.end() ? nullptr : &*at;
    }

    std::vector<Past> History::News(const Setup& setup) const {
        std::vector<Past> news;
        std::ranges::copy_if(reports, std::back_inserter(news), [&](const Past& past) {
            return IsNews(past, setup);
        });
        return news;
    }
}
