#include "client/systems/diagnostics/report/LogText.hpp"
#include "util/Strings.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <fstream>
#include <optional>

namespace perlin::report {
    namespace {
        constexpr std::string_view kMask = "[masked]";
        constexpr size_t kOmissionBytes = 64;
        constexpr size_t kShortestToken = 16;

        bool Alphanumeric(char c) {
            return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
        }

        size_t RunLength(std::string_view text, std::string_view punctuation) {
            const auto end = std::ranges::find_if(text, [&](char c) {
                return !Alphanumeric(c) && !punctuation.contains(c);
            });
            return static_cast<size_t>(end - text.begin());
        }

        bool StartsWithWord(std::string_view text, std::string_view lowerWord) {
            return text.size() >= lowerWord.size() &&
                   std::ranges::equal(text.substr(0, lowerWord.size()), lowerWord, {}, str::AsciiLower);
        }

        struct Secret {
            size_t skipped, length;
        };

        std::optional<Secret> TokenByItself(std::string_view text) {
            struct Form {
                std::string_view start, punctuation;
                size_t shortest;
            };
            static constexpr std::array<Form, 4> forms{
                {{"eyJ", "-_.=", 20}, {"Ew", "+/=%", 100}, {"M.C", "._!*$-", 40}, {"M.R", "._!*$-", 40}}};
            for (const Form& form : forms) {
                if (!text.starts_with(form.start))
                    continue;
                if (const size_t length = RunLength(text, form.punctuation); length >= form.shortest)
                    return Secret{0, length};
            }
            return std::nullopt;
        }

        std::optional<Secret> TokenAfterScheme(std::string_view text) {
            for (const std::string_view scheme : {"bearer ", "mctoken ", "xbl3.0 x="}) {
                if (!StartsWithWord(text, scheme))
                    continue;
                const size_t length = RunLength(text.substr(scheme.size()), "-_.~+/=%!*$|;:");
                if (length >= kShortestToken)
                    return Secret{scheme.size(), length};
            }
            return std::nullopt;
        }

        std::optional<Secret> TokenAfterName(std::string_view text) {
            for (const std::string_view name : {"token", "ticket"}) {
                if (!StartsWithWord(text, name))
                    continue;
                size_t at = name.size();
                const auto skip = [&](std::string_view characters) {
                    const size_t from = at;
                    while (at < text.size() && characters.contains(text[at]))
                        ++at;
                    return at > from;
                };
                skip("\\\"' ");
                if (!skip(":="))
                    continue;
                skip("\\\"' ");
                const size_t length = RunLength(text.substr(at), "-_.~+/=%!*$|;");
                const bool path = at < text.size() && text[at] == '/';
                if (length >= kShortestToken && !path)
                    return Secret{at, length};
            }
            return std::nullopt;
        }

        std::string ReadBytes(std::istream& in, uint64_t from, size_t count) {
            std::string bytes(count, '\0');
            in.clear();
            in.seekg(static_cast<std::streamoff>(from), std::ios::beg);
            in.read(bytes.data(), static_cast<std::streamsize>(count));
            bytes.resize(static_cast<size_t>(std::max<std::streamsize>(0, in.gcount())));
            return bytes;
        }

        void DropPartialEnd(std::string& text) {
            size_t end = text.rfind('\n');
            if (end == std::string::npos)
                end = text.rfind(' ');
            text.resize(end == std::string::npos ? 0 : end + 1);
        }

        void DropPartialStart(std::string& text) {
            size_t start = text.find('\n');
            if (start == std::string::npos)
                start = text.find(' ');
            text.erase(0, start == std::string::npos ? text.size() : start + 1);
        }
    }

    std::string MaskTokens(std::string_view text) {
        std::string out;
        out.reserve(text.size());
        size_t copied = 0;
        for (size_t at = 0; at < text.size();) {
            const std::string_view rest = text.substr(at);
            const bool wordStart = at == 0 || !Alphanumeric(text[at - 1]);
            std::optional<Secret> secret = wordStart ? TokenByItself(rest) : std::nullopt;
            if (!secret && wordStart)
                secret = TokenAfterScheme(rest);
            if (!secret)
                secret = TokenAfterName(rest);
            if (!secret) {
                ++at;
                continue;
            }
            out += text.substr(copied, at + secret->skipped - copied);
            out += kMask;
            at += secret->skipped + secret->length;
            copied = at;
        }
        out += text.substr(copied);
        return out;
    }

    std::string ReadLog(std::istream& in) {
        in.seekg(0, std::ios::end);
        const std::streamoff end = in.tellg();
        if (end <= 0)
            return {};
        const auto size = static_cast<uint64_t>(end);
        if (size <= kLogLimit)
            return MaskTokens(ReadBytes(in, 0, static_cast<size_t>(size)));

        std::string head = ReadBytes(in, 0, kLogHead);
        DropPartialEnd(head);
        const size_t tailBytes = kLogLimit - head.size() - kOmissionBytes;
        std::string tail = ReadBytes(in, size - tailBytes, tailBytes);
        DropPartialStart(tail);
        const uint64_t omitted = size - head.size() - tail.size();
        return MaskTokens(head) + "[... " + std::to_string(omitted) + " bytes left out ...]\n" +
               MaskTokens(tail);
    }

    std::string ReadLog(const std::filesystem::path& path) {
        std::ifstream in(path, std::ios::binary);
        return in ? ReadLog(in) : std::string();
    }
}
