#include "client/systems/javashaders/Include.hpp"
#include "client/systems/javashaders/Lines.hpp"
#include "util/Strings.hpp"

#include <algorithm>
#include <cctype>
#include <optional>
#include <sstream>
#include <string_view>

namespace perlin::jshader {
    namespace {

        bool IsIdent(char c) {
            return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
        }

        std::vector<std::string> ParseValueList(const std::string& comment) {
            std::vector<std::string> out;
            const size_t open = comment.find('[');
            const size_t close = comment.find(']', open == std::string::npos ? 0 : open);
            if (open == std::string::npos || close == std::string::npos)
                return out;
            std::istringstream ss(comment.substr(open + 1, close - open - 1));
            std::string word;
            while (ss >> word)
                out.push_back(word);
            return out;
        }

        struct DefineLine {
            bool commentedOut = false;
            std::string indent, name, value, comment;
        };

        bool ParseDefine(const std::string& line, DefineLine& d) {
            size_t i = 0;
            while (i < line.size() && (line[i] == ' ' || line[i] == '\t'))
                i++;
            d.indent = line.substr(0, i);
            if (line.compare(i, 2, "//") == 0) {
                d.commentedOut = true;
                i += 2;
                while (i < line.size() && (line[i] == ' ' || line[i] == '\t'))
                    i++;
            }
            if (i >= line.size() || line[i] != '#')
                return false;
            i++;
            while (i < line.size() && (line[i] == ' ' || line[i] == '\t'))
                i++;
            if (line.compare(i, 6, "define") != 0)
                return false;
            i += 6;
            if (i >= line.size() || (line[i] != ' ' && line[i] != '\t'))
                return false;
            while (i < line.size() && (line[i] == ' ' || line[i] == '\t'))
                i++;
            size_t n = i;
            while (n < line.size() && IsIdent(line[n]))
                n++;
            if (n == i)
                return false;
            d.name = line.substr(i, n - i);
            if (n < line.size() && line[n] == '(')
                return false;
            std::string rest = line.substr(n);
            const size_t cm = rest.find("//");
            if (cm != std::string::npos) {
                d.comment = rest.substr(cm + 2);
                rest = rest.substr(0, cm);
            }
            d.value = str::Trim(rest);
            return true;
        }

        struct ConstLine {
            std::string indent, type, name, value, comment, tail;
        };

        bool ParseConst(const std::string& line, ConstLine& c) {
            size_t i = 0;
            while (i < line.size() && (line[i] == ' ' || line[i] == '\t'))
                i++;
            c.indent = line.substr(0, i);
            if (line.compare(i, 5, "const") != 0 || i + 5 >= line.size() ||
                !std::isspace(static_cast<unsigned char>(line[i + 5])))
                return false;
            i += 5;
            while (i < line.size() && std::isspace(static_cast<unsigned char>(line[i])))
                i++;
            size_t t = i;
            while (t < line.size() && IsIdent(line[t]))
                t++;
            c.type = line.substr(i, t - i);
            if (c.type != "int" && c.type != "float" && c.type != "bool")
                return false;
            i = t;
            while (i < line.size() && std::isspace(static_cast<unsigned char>(line[i])))
                i++;
            size_t n = i;
            while (n < line.size() && IsIdent(line[n]))
                n++;
            if (n == i)
                return false;
            c.name = line.substr(i, n - i);
            i = n;
            while (i < line.size() && std::isspace(static_cast<unsigned char>(line[i])))
                i++;
            if (i >= line.size() || line[i] != '=')
                return false;
            i++;
            const size_t semi = line.find(';', i);
            if (semi == std::string::npos)
                return false;
            c.value = str::Trim(line.substr(i, semi - i));
            const std::string after = line.substr(semi + 1);
            const size_t cm = after.find("//");
            c.comment = cm == std::string::npos ? std::string() : after.substr(cm + 2);
            c.tail = after;
            return true;
        }

        void RecordOption(IncludeContext& ctx, ShaderOption opt) {
            if (!ctx.options)
                return;
            const std::string key = opt.name;
            if (!ctx.seenOptionKeys.insert(key).second)
                return;
            ctx.options->push_back(std::move(opt));
        }

        bool MayHoldOption(std::string_view line) {
            const std::string_view t = str::TrimView(line);
            return t.starts_with("const") ||
                   ((t.starts_with('#') || t.starts_with("//")) && t.contains("define"));
        }

        std::optional<std::string> ApplyOptions(IncludeContext& ctx, const std::string& file,
                                                const std::string& line) {
            DefineLine d;
            if (ParseDefine(line, d)) {
                auto declared = ctx.declaredValues
                                    ? ctx.declaredValues->find(d.name)
                                    : std::map<std::string, std::vector<std::string>>::const_iterator{};
                const bool propertyOption = ctx.declaredValues && declared != ctx.declaredValues->end();
                const bool hasList = d.comment.contains('[') || propertyOption;
                if (d.value.empty() && (!d.commentedOut || true)) {
                    if (d.commentedOut && d.name.empty())
                        return std::nullopt;
                    ShaderOption opt;
                    opt.name = d.name;
                    opt.kind = ShaderOption::Kind::Toggle;
                    opt.defaultOn = !d.commentedOut;
                    opt.comment = str::Trim(d.comment);
                    opt.file = file;
                    RecordOption(ctx, opt);
                    if (ctx.overrides) {
                        const auto it = ctx.overrides->find(d.name);
                        if (it != ctx.overrides->end()) {
                            const bool on = it->second == "true" || it->second == "1" || it->second == "on";
                            return d.indent + (on ? "" : "//") + "#define " + d.name +
                                   (d.comment.empty() ? "" : " //" + d.comment);
                        }
                    }
                    return std::nullopt;
                }
                if (!d.commentedOut && hasList) {
                    ShaderOption opt;
                    opt.name = d.name;
                    opt.kind = ShaderOption::Kind::Value;
                    opt.defaultValue = d.value;
                    opt.values = ParseValueList(d.comment);
                    if (opt.values.empty() && propertyOption)
                        opt.values = declared->second;
                    opt.comment = str::Trim(d.comment.substr(0, d.comment.find('[')));
                    opt.file = file;
                    RecordOption(ctx, opt);
                    if (ctx.overrides) {
                        const auto it = ctx.overrides->find(d.name);
                        if (it != ctx.overrides->end() &&
                            (!propertyOption ||
                             std::ranges::find(opt.values, it->second) != opt.values.end()))
                            return d.indent + "#define " + d.name + " " + it->second + " //" + d.comment;
                    }
                }
                return std::nullopt;
            }
            ConstLine c;
            if (ParseConst(line, c) && c.comment.contains('[')) {
                ShaderOption opt;
                opt.name = c.name;
                opt.kind = ShaderOption::Kind::Const;
                opt.type = c.type;
                opt.defaultValue = c.value;
                opt.values = ParseValueList(c.comment);
                opt.file = file;
                RecordOption(ctx, opt);
                if (ctx.overrides) {
                    const auto it = ctx.overrides->find(c.name);
                    if (it != ctx.overrides->end())
                        return c.indent + "const " + c.type + " " + c.name + " = " + it->second + ";" +
                               c.tail;
                }
            }
            return std::nullopt;
        }

        void TrackConditionalDepth(std::string_view line, int& depth) {
            const std::string_view t = str::TrimView(line);
            if (!t.starts_with('#'))
                return;
            const std::string_view directive = str::TrimView(t.substr(1));
            if (directive.starts_with("if"))
                depth++;
            else if (directive.starts_with("endif") && depth > 0)
                depth--;
        }

        std::optional<std::string_view> IncludeTarget(std::string_view line) {
            const std::string_view t = str::TrimView(line);
            if (!t.starts_with('#'))
                return std::nullopt;
            const std::string_view directive = str::TrimView(t.substr(1));
            const std::string_view word = directive.substr(0, directive.find_first_of(" \t\"<"));
            // Some shipped packs misspell the include directive.
            if (word != "include" && word != "incude")
                return std::nullopt;
            const size_t open = t.find_first_of("\"<");
            const size_t close = open == std::string_view::npos ? open : t.find_first_of("\">", open + 1);
            if (close == std::string_view::npos)
                return std::nullopt;
            return t.substr(open + 1, close - open - 1);
        }

        const IncludeFile& PrepareFile(IncludeContext& ctx, const std::string& path) {
            const auto [it, added] = ctx.files.try_emplace(path);
            IncludeFile& file = it->second;
            if (!added)
                return file;
            file.path = path;
            std::string content;
            file.found = ctx.pack->Read(path, content);
            if (!file.found) {
                // Fall back to a unique case-insensitive match. Exact
                // archive entries always win over the fallback.
                const std::string folded = str::Lower(path);
                std::string match;
                for (const std::string& entry : ctx.pack->List({})) {
                    if (str::Lower(entry) != folded)
                        continue;
                    if (!match.empty()) {
                        match.clear();
                        break;
                    }
                    match = entry;
                }
                if (!match.empty()) {
                    file.path = std::move(match);
                    file.found = ctx.pack->Read(file.path, content);
                }
            }
            if (!file.found)
                return file;
            file.text.reserve(content.size() + 1);
            const std::string directory = DirectoryOf(file.path);
            int number = 0;
            ForEachLine(content, [&](std::string_view line) {
                number++;
                if (const auto target = IncludeTarget(line)) {
                    file.includes.push_back(
                        {file.text.size(), number, JoinPath(directory, std::string(*target))});
                    return;
                }
                std::optional<std::string> changed;
                if (MayHoldOption(line))
                    changed = ApplyOptions(ctx, file.path, std::string(line));
                file.text += changed ? std::string_view(*changed) : line;
                file.text += '\n';
            });
            return file;
        }

        void Expand(IncludeContext& ctx, const IncludeFile& file, ExpandedSource& out, int depth) {
            size_t copied = 0;
            for (const IncludeFile::Include& include : file.includes) {
                out.text.append(file.text, copied, include.at - copied);
                copied = include.at;
                if (depth > 32) {
                    out.ok = false;
                    out.error = "include depth exceeded at " + file.path + ":" + std::to_string(include.line);
                    return;
                }
                const IncludeFile& target = PrepareFile(ctx, include.path);
                if (!target.found) {
                    out.ok = false;
                    out.error =
                        file.path + ":" + std::to_string(include.line) + ": cannot include " + target.path;
                    out.text += "\n";
                    continue;
                }
                Expand(ctx, target, out, depth + 1);
                if (!out.ok)
                    return;
            }
            out.text.append(file.text, copied);
        }
    }

    void ScanOptionsInText(IncludeContext& ctx, const std::string& path, const std::string& text,
                           bool nested) {
        int condDepth = 0;
        ForEachLine(text, [&](std::string_view line) {
            const bool topLevel = condDepth == 0;
            TrackConditionalDepth(line, condDepth);
            if (topLevel != nested && MayHoldOption(line))
                ApplyOptions(ctx, path, std::string(line));
        });
    }

    ExpandedSource ExpandIncludes(IncludeContext& ctx, const std::string& path) {
        ExpandedSource out;
        const IncludeFile& file = PrepareFile(ctx, path);
        if (!file.found || file.path != path) {
            out.ok = false;
            out.error = "cannot read " + path;
            return out;
        }
        Expand(ctx, file, out, 0);
        out.text.shrink_to_fit();
        return out;
    }
}
