#include "client/systems/javashaders/Cond.hpp"
#include "client/systems/javashaders/Lines.hpp"
#include "util/Strings.hpp"

#include <cctype>
#include <cstdlib>
#include <string_view>
#include <vector>

namespace perlin::jshader {
    namespace {
        struct Parser {
            std::string_view s;
            const MacroMap& macros;
            int depth;
            size_t i = 0;

            Parser(std::string_view s, const MacroMap& macros, int depth)
                : s(s), macros(macros), depth(depth) {}

            void Skip() {
                while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i])))
                    i++;
            }
            bool Eat(std::string_view op) {
                if (!Peek(op))
                    return false;
                i += op.size();
                return true;
            }
            bool Peek(std::string_view op) {
                Skip();
                return s.substr(i, op.size()) == op;
            }

            long long Ternary() {
                long long c = LogicOr();
                if (Eat("?")) {
                    long long a = Ternary();
                    Eat(":");
                    long long b = Ternary();
                    return c ? a : b;
                }
                return c;
            }
            long long LogicOr() {
                long long v = LogicAnd();
                while (Peek("||")) {
                    Eat("||");
                    long long r = LogicAnd();
                    v = (v || r) ? 1 : 0;
                }
                return v;
            }
            long long LogicAnd() {
                long long v = BitOr();
                while (Peek("&&")) {
                    Eat("&&");
                    long long r = BitOr();
                    v = (v && r) ? 1 : 0;
                }
                return v;
            }
            long long BitOr() {
                long long v = BitXor();
                while (Peek("|") && !Peek("||")) {
                    Eat("|");
                    v |= BitXor();
                }
                return v;
            }
            long long BitXor() {
                long long v = BitAnd();
                while (Peek("^")) {
                    Eat("^");
                    v ^= BitAnd();
                }
                return v;
            }
            long long BitAnd() {
                long long v = Equality();
                while (Peek("&") && !Peek("&&")) {
                    Eat("&");
                    v &= Equality();
                }
                return v;
            }
            long long Equality() {
                long long v = Relational();
                for (;;) {
                    if (Eat("=="))
                        v = (v == Relational());
                    else if (Eat("!="))
                        v = (v != Relational());
                    else
                        break;
                }
                return v;
            }
            long long Relational() {
                long long v = Shift();
                for (;;) {
                    if (Eat("<="))
                        v = (v <= Shift());
                    else if (Eat(">="))
                        v = (v >= Shift());
                    else if (Peek("<") && !Peek("<<")) {
                        Eat("<");
                        v = (v < Shift());
                    } else if (Peek(">") && !Peek(">>")) {
                        Eat(">");
                        v = (v > Shift());
                    } else
                        break;
                }
                return v;
            }
            long long Shift() {
                long long v = Additive();
                for (;;) {
                    if (Eat("<<"))
                        v <<= Additive();
                    else if (Eat(">>"))
                        v >>= Additive();
                    else
                        break;
                }
                return v;
            }
            long long Additive() {
                long long v = Multiplicative();
                for (;;) {
                    if (Eat("+"))
                        v += Multiplicative();
                    else if (Eat("-"))
                        v -= Multiplicative();
                    else
                        break;
                }
                return v;
            }
            long long Multiplicative() {
                long long v = Unary();
                for (;;) {
                    if (Eat("*"))
                        v *= Unary();
                    else if (Eat("/")) {
                        long long d = Unary();
                        v = d ? v / d : 0;
                    } else if (Eat("%")) {
                        long long d = Unary();
                        v = d ? v % d : 0;
                    } else
                        break;
                }
                return v;
            }
            long long Unary() {
                if (Eat("!"))
                    return !Unary();
                if (Eat("~"))
                    return ~Unary();
                if (Eat("-"))
                    return -Unary();
                if (Eat("+"))
                    return Unary();
                return Primary();
            }
            long long Primary() {
                Skip();
                if (Eat("(")) {
                    long long v = Ternary();
                    Eat(")");
                    return v;
                }
                if (i < s.size() && std::isdigit(static_cast<unsigned char>(s[i]))) {
                    size_t j = i;
                    bool isFloat = false;
                    if (s[j] == '0' && j + 1 < s.size() && (s[j + 1] == 'x' || s[j + 1] == 'X')) {
                        j += 2;
                        while (j < s.size() && std::isxdigit(static_cast<unsigned char>(s[j])))
                            j++;
                    } else {
                        while (j < s.size() &&
                               (std::isdigit(static_cast<unsigned char>(s[j])) || s[j] == '.')) {
                            if (s[j] == '.')
                                isFloat = true;
                            j++;
                        }
                    }
                    const std::string num(s.substr(i, j - i));
                    i = j;
                    while (i < s.size() && (s[i] == 'u' || s[i] == 'U' || s[i] == 'l' || s[i] == 'L' ||
                                            s[i] == 'f' || s[i] == 'F'))
                        i++;
                    return isFloat ? static_cast<long long>(std::atof(num.c_str()))
                                   : std::strtoll(num.c_str(), nullptr, 0);
                }
                if (i < s.size() && (std::isalpha(static_cast<unsigned char>(s[i])) || s[i] == '_')) {
                    size_t j = i;
                    while (j < s.size() && (std::isalnum(static_cast<unsigned char>(s[j])) || s[j] == '_'))
                        j++;
                    const std::string name(s.substr(i, j - i));
                    i = j;
                    if (name == "defined") {
                        const bool paren = Eat("(");
                        Skip();
                        size_t k = i;
                        while (k < s.size() &&
                               (std::isalnum(static_cast<unsigned char>(s[k])) || s[k] == '_'))
                            k++;
                        const std::string target(s.substr(i, k - i));
                        i = k;
                        if (paren)
                            Eat(")");
                        return macros.contains(target) ? 1 : 0;
                    }
                    if (name == "true")
                        return 1;
                    if (name == "false")
                        return 0;
                    const auto it = macros.find(name);
                    if (it == macros.end())
                        return 0;
                    if (it->second.empty())
                        return 1;
                    if (depth > 24)
                        return 0;
                    Parser inner(it->second, macros, depth + 1);
                    return inner.Ternary();
                }
                if (i < s.size())
                    i++;
                return 0;
            }
        };

        std::string StripComments(std::string_view line) {
            std::string out;
            for (size_t i = 0; i < line.size(); i++) {
                if (line[i] == '/' && i + 1 < line.size() && line[i + 1] == '/')
                    break;
                if (line[i] == '/' && i + 1 < line.size() && line[i + 1] == '*') {
                    const size_t end = line.find("*/", i + 2);
                    if (end == std::string::npos)
                        break;
                    i = end + 1;
                    out += ' ';
                    continue;
                }
                out += line[i];
            }
            return out;
        }

    }

    long long EvalCondition(std::string_view expression, const MacroMap& macros) {
        Parser parser(expression, macros, 0);
        return parser.Ternary();
    }

    std::string ResolveConditionals(const std::string& text, MacroMap& macros) {
        struct Frame {
            bool parentActive;
            bool taken;
            bool active;
        };
        std::vector<Frame> stack;
        std::string out;
        out.reserve(text.size() + 1);
        bool active = true;
        const auto defined = [&](std::string_view rest) {
            return macros.contains(std::string(rest.substr(0, rest.find_first_of(" \t"))));
        };
        // Returns false for a line that stays in the text while its branch is active.
        const auto directive = [&](std::string_view line) {
            std::string stripped;
            if (line.contains('/')) {
                stripped = StripComments(line);
                line = stripped;
            }
            const std::string_view body = str::TrimView(line);
            size_t k = 0;
            while (k < body.size() && std::isalpha(static_cast<unsigned char>(body[k])))
                k++;
            const std::string_view dir = body.substr(0, k);
            const std::string_view rest = str::TrimView(body.substr(k));
            if (dir == "if" || dir == "ifdef" || dir == "ifndef") {
                bool cond = false;
                if (active) {
                    if (dir == "if")
                        cond = EvalCondition(rest, macros) != 0;
                    else
                        cond = defined(rest) == (dir == "ifdef");
                }
                stack.push_back({active, cond, active && cond});
                active = stack.back().active;
                return true;
            }
            if (dir == "elif" && !stack.empty()) {
                Frame& f = stack.back();
                bool cond = false;
                if (f.parentActive && !f.taken)
                    cond = EvalCondition(rest, macros) != 0;
                f.active = f.parentActive && !f.taken && cond;
                if (cond)
                    f.taken = true;
                active = f.active;
                return true;
            }
            if (dir == "else" && !stack.empty()) {
                Frame& f = stack.back();
                f.active = f.parentActive && !f.taken;
                f.taken = true;
                active = f.active;
                return true;
            }
            if (dir == "endif" && !stack.empty()) {
                active = stack.back().parentActive;
                stack.pop_back();
                return true;
            }
            if (dir == "define" && active) {
                size_t n = 0;
                while (n < rest.size() &&
                       (std::isalnum(static_cast<unsigned char>(rest[n])) || rest[n] == '_'))
                    n++;
                if (n > 0 && !(n < rest.size() && rest[n] == '('))
                    macros[std::string(rest.substr(0, n))] = str::TrimView(rest.substr(n));
                return true;
            }
            if (dir == "undef" && active) {
                macros.erase(std::string(rest));
                return true;
            }
            return false;
        };
        ForEachLine(text, [&](std::string_view line) {
            size_t first = 0;
            while (first < line.size() && str::IsSpace(line[first]))
                first++;
            const bool consumed =
                first < line.size() && line[first] == '#' && directive(line.substr(first + 1));
            if (active && !consumed)
                out += line;
            out += '\n';
        });
        return out;
    }
}
