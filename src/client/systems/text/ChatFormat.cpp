#include "client/systems/text/ChatFormat.hpp"
#include "client/systems/i18n/Lang.hpp"
#include "protocol/Types.hpp"
#include "util/JsonValue.hpp"

#include <cctype>
#include <cstdlib>
#include <initializer_list>
#include <string_view>

namespace perlin::ui {
    namespace {
        std::string DisplayNameFromKey(const std::string& key) {
            std::string name = key;
            const size_t separator = name.find('.');
            if (separator != std::string::npos) {
                name = name.substr(separator + 1);
                constexpr std::string_view suffix = ".name";
                if (name.size() > suffix.size() && name.ends_with(suffix))
                    name.resize(name.size() - suffix.size());
            }
            for (char& c : name)
                if (c == '_')
                    c = ' ';
            bool capitalize = true;
            for (char& c : name) {
                if (capitalize && std::isalpha(static_cast<unsigned char>(c)))
                    c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
                capitalize = c == ' ';
            }
            return name;
        }

        enum class MissingTranslation { DisplayName, AppendArguments, Literal };

        MissingTranslation FallbackFor(std::string_view key) {
            for (std::string_view prefix : {"entity.", "item.", "tile.", "block.", "effect.", "enchantment."})
                if (key.starts_with(prefix))
                    return MissingTranslation::DisplayName;
            for (std::string_view prefix :
                 {"death.", "commands.", "chat.", "multiplayer.", "gameMode.", "potion."})
                if (key.starts_with(prefix))
                    return MissingTranslation::AppendArguments;
            return MissingTranslation::Literal;
        }

        // Chat supports %s and %N$s. Lang::Format also expands %d and bare indices.
        std::string Substitute(const std::string& format, const std::vector<std::string>& args) {
            std::string out;
            size_t nextArgument = 0;
            for (size_t i = 0; i < format.size(); i++) {
                if (format[i] != '%') {
                    out += format[i];
                    continue;
                }
                const size_t digitsBegin = i + 1;
                if (digitsBegin < format.size() && format[digitsBegin] == '%') {
                    out += '%';
                    i = digitsBegin;
                    continue;
                }
                size_t specifier = digitsBegin;
                while (specifier < format.size() &&
                       std::isdigit(static_cast<unsigned char>(format[specifier])))
                    specifier++;
                int index = -1;
                if (specifier > digitsBegin && specifier < format.size() && format[specifier] == '$') {
                    index = std::atoi(format.c_str() + digitsBegin) - 1;
                    specifier++;
                } else {
                    specifier = digitsBegin;
                }
                if (specifier < format.size() && format[specifier] == 's') {
                    const size_t argument = index >= 0 ? static_cast<size_t>(index) : nextArgument++;
                    if (argument < args.size())
                        out += args[argument];
                    i = specifier;
                } else {
                    out += '%';
                }
            }
            return out;
        }

        std::string TranslateParameter(const std::string& parameter) {
            return parameter.starts_with('%') ? Translate(parameter, {}) : parameter;
        }

        std::string RawNode(const json::Value& node);

        std::vector<std::string> TranslationArguments(const json::Value& node) {
            std::vector<std::string> arguments;
            const json::Value* values = node.Find("with");
            if (values && !values->IsArray())
                values = values->Find("rawtext");
            if (values && values->IsArray())
                for (const json::Value& value : values->ArrayOrEmpty())
                    arguments.push_back(RawNode(value));
            return arguments;
        }

        std::string RawNode(const json::Value& node) {
            if (node.IsString())
                return node.StringOrEmpty();
            std::string out;
            if (node.IsArray()) {
                for (const json::Value& child : node.ArrayOrEmpty())
                    out += RawNode(child);
                return out;
            }
            if (!node.IsObject())
                return {};
            if (const auto* raw = node.Find("rawtext"))
                out += RawNode(*raw);
            if (const auto* text = node.Find("text"); text && text->IsString())
                out += text->StringOrEmpty();
            if (const auto* key = node.Find("translate"); key && key->IsString()) {
                const auto arguments = TranslationArguments(node);
                out += Translate(key->StringOrEmpty(), arguments);
            }
            if (const auto* score = node.Find("score"); score && score->IsObject()) {
                if (const auto* name = score->Find("name"); name && name->IsString())
                    out += name->StringOrEmpty();
            }
            if (const auto* selector = node.Find("selector"); selector && selector->IsString())
                out += selector->StringOrEmpty();
            return out;
        }
    }

    std::string Translate(const std::string& rawKey, const std::vector<std::string>& parameters) {
        std::string key = rawKey;
        size_t prefixLength = 0;
        // A formatting prefix is a UTF-8 section sign followed by one code byte.
        while (prefixLength + 3 <= key.size() && key.compare(prefixLength, 2, "\xC2\xA7") == 0)
            prefixLength += 3;
        const std::string prefix = key.substr(0, prefixLength);
        key = key.substr(prefixLength);
        if (!key.empty() && key[0] == '%')
            key.erase(0, 1);
        std::vector<std::string> args;
        args.reserve(parameters.size());
        for (const std::string& a : parameters)
            args.push_back(TranslateParameter(a));
        std::string pattern;
        if (i18n::Lang::Get().Find(key, pattern))
            return prefix + Substitute(pattern, args);
        const auto fallback = FallbackFor(key);
        if (fallback == MissingTranslation::DisplayName)
            return prefix + DisplayNameFromKey(key);
        if (!parameters.empty() && !key.contains(' ') && fallback == MissingTranslation::AppendArguments) {
            std::string out = key;
            for (const std::string& a : args)
                out += " " + a;
            return prefix + out;
        }
        return prefix + (args.empty() ? key : Substitute(key, args));
    }

    std::string FormatLoreLine(const std::string& line) {
        const auto first = line.find_first_not_of(" \t\r\n");
        if (first == std::string::npos || line[first] != '{')
            return line;
        json::Value value;
        std::string error;
        if (!json::Value::Parse(line, value, error))
            return line;
        const auto* raw = value.Find("rawtext");
        return raw && raw->IsArray() ? RawNode(*raw) : line;
    }

    std::string FormatRawText(const std::string& text) {
        const size_t first = text.find_first_not_of(" \t\r\n");
        if (first == std::string::npos || (text[first] != '{' && text[first] != '['))
            return text;
        json::Value v;
        std::string error;
        if (!json::Value::Parse(text, v, error))
            return text;
        return RawNode(v);
    }

    std::string FormatTextPacket(int type, bool needsTranslation, const std::string& source,
                                 const std::string& message, const std::vector<std::string>& parameters) {
        using proto::TextPacketType;
        switch (type) {
        case static_cast<int>(TextPacketType::Chat):
            if (source.empty())
                return message;
            return Translate("chat.type.text", {source, message});
        case static_cast<int>(TextPacketType::Whisper):
            return Translate("commands.message.display.incoming", {source, message});
        case static_cast<int>(TextPacketType::Announcement):
            return Translate("chat.type.announcement",
                             {source.empty() ? i18n::Tr("perlin.chat.server") : source, message});
        case static_cast<int>(TextPacketType::JsonWhisper):
        case static_cast<int>(TextPacketType::Json):
        case static_cast<int>(TextPacketType::JsonAnnouncement):
            return FormatRawText(message);
        case static_cast<int>(TextPacketType::Translation):
            return Translate(message, parameters);
        default:
            return needsTranslation ? Translate(message, parameters) : message;
        }
    }

    std::string FormatCommandOutput(const std::string& messageId, bool success,
                                    const std::vector<std::string>& parameters) {
        std::string out = Translate(messageId, parameters);
        if (!success && !out.starts_with("\xC2\xA7"))
            out = "\xC2\xA7"
                  "c" +
                  out;
        return out;
    }
}
