#include "client/systems/diagnostics/report/Report.hpp"
#include "util/JsonText.hpp"
#include "util/JsonValue.hpp"
#include "util/Strings.hpp"
#include "util/Utf8.hpp"

#include <algorithm>
#include <array>
#include <utility>

namespace perlin::report {
    namespace {
        constexpr std::string_view kSystemLine = "[report] {";

        constexpr std::array<std::pair<std::string_view, Kind>, 3> kKinds{
            {{"bug", Kind::Bug}, {"idea", Kind::Idea}, {"crash", Kind::Crash}}};

        template <class Subject, class Visit> void VisitTexts(Subject& report, Visit visit) {
            visit("title", report.text.title, kTitleLimit);
            visit("description", report.text.description, kDescriptionLimit);
            visit("contact", report.text.contact, kContactLimit);
            visit("version", report.system.version, size_t{64});
            visit("commit", report.system.commit, size_t{40});
            visit("os", report.system.os, size_t{128});
            visit("gpu", report.system.gpu, size_t{128});
            visit("renderer", report.system.renderer, size_t{64});
            visit("game", report.system.game, size_t{64});
            visit("place", report.system.place, size_t{16});
        }

        size_t CharacterBytes(std::string_view text, size_t at) {
            size_t end = at + 1;
            while (end < text.size() && (static_cast<unsigned char>(text[end]) & 0xC0) == 0x80)
                ++end;
            return end - at;
        }

        size_t CharacterUnits(char lead) {
            return static_cast<unsigned char>(lead) >= 0xF0 ? 2 : 1;
        }

        std::string TextFields(const Report& report) {
            std::string out;
            VisitTexts(report, [&](const char* name, const std::string& text, size_t limit) {
                const std::string value = Shorten(str::TrimView(EnsureUtf8(text)), limit);
                if (!value.empty())
                    out += (out.empty() ? "" : ",") + json::Quote(name) + ":" + json::Quote(value);
            });
            return out;
        }

        void AppendPart(std::string& body, const std::string& boundary, std::string_view name,
                        std::string_view file, std::string_view content) {
            body += "--" + boundary + "\r\nContent-Disposition: form-data; name=\"" + std::string(name) + '"';
            if (!file.empty())
                body += "; filename=\"" + std::string(file) + "\"\r\nContent-Type: text/plain";
            body += "\r\n\r\n";
            body += content;
            body += "\r\n";
        }
    }

    size_t Length(std::string_view text) {
        size_t units = 0;
        for (size_t at = 0; at < text.size(); at += CharacterBytes(text, at))
            units += CharacterUnits(text[at]);
        return units;
    }

    std::string Shorten(std::string_view text, size_t limit) {
        size_t units = 0, at = 0;
        while (at < text.size() && units + CharacterUnits(text[at]) <= limit) {
            units += CharacterUnits(text[at]);
            at += CharacterBytes(text, at);
        }
        return std::string(text.substr(0, at));
    }

    bool Complete(const Draft& draft) {
        return !str::TrimView(draft.title).empty() && !str::TrimView(draft.description).empty();
    }

    std::string ToJson(const Report& report) {
        const auto kind = std::ranges::find(kKinds, report.text.kind, &decltype(kKinds)::value_type::second);
        return str::Cat("{\"kind\":", json::Quote(kind->first), ",", TextFields(report), "}");
    }

    Report FromJson(std::string_view text) {
        Report report;
        json::Value fields;
        std::string error;
        if (!json::Value::Parse(std::string(text), fields, error))
            return report;
        if (const json::Value* value = fields.Find("kind"))
            for (const auto& [name, kind] : kKinds)
                if (value->StringOr("") == name)
                    report.text.kind = kind;
        VisitTexts(report, [&](const char* name, std::string& out, size_t) {
            if (const json::Value* value = fields.Find(name))
                out = value->StringOr("");
        });
        return report;
    }

    Form Encode(const Report& report) {
        const std::string fields = ToJson(report);
        std::string boundary = "perlin-report";
        while (fields.contains(boundary) || report.log.contains(boundary) ||
               report.previousLog.contains(boundary))
            boundary += '-' + std::to_string(boundary.size());

        Form form;
        form.contentType = "multipart/form-data; boundary=" + boundary;
        form.body.reserve(fields.size() + report.log.size() + report.previousLog.size() + 1024);
        AppendPart(form.body, boundary, "report", {}, fields);
        if (!report.log.empty())
            AppendPart(form.body, boundary, "log", "perlin.log", report.log);
        if (!report.previousLog.empty())
            AppendPart(form.body, boundary, "previousLog", "perlin.prev.log", report.previousLog);
        form.body += "--" + boundary + "--\r\n";
        return form;
    }

    std::string SystemLine(const System& system) {
        return "{" + TextFields({.system = system}) + "}";
    }

    System ReadSystem(std::string_view log) {
        const size_t at = log.rfind(kSystemLine);
        if (at == std::string_view::npos)
            return {};
        const std::string_view line = log.substr(at + kSystemLine.size() - 1);
        return FromJson(line.substr(0, line.find('\n'))).system;
    }
}
