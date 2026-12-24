#include "client/systems/javashaders/GlslTokens.hpp"

#include <cctype>
#include <regex>
#include <string_view>
#include <unordered_set>

namespace perlin::jshader::glsl {
    bool IsIdStart(char c) {
        return std::isalpha(static_cast<unsigned char>(c)) || c == '_';
    }
    bool IsIdChar(char c) {
        return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
    }

    namespace {
        size_t DirectiveEnd(const std::string& source, size_t start) {
            size_t end = start;
            while (end < source.size() && source[end] != '\n') {
                if (source[end] == '\\' && end + 1 < source.size() &&
                    (source[end + 1] == '\n' || source[end + 1] == '\r')) {
                    end += 2;
                    if (end < source.size() && source[end - 1] == '\r' && source[end] == '\n')
                        end++;
                    continue;
                }
                end++;
            }
            return end;
        }

        size_t NumberEnd(const std::string& source, size_t start) {
            const char c = source[start];
            size_t end = start;
            if (c == '0' && end + 1 < source.size() && (source[end + 1] == 'x' || source[end + 1] == 'X')) {
                end += 2;
                while (end < source.size() && std::isxdigit(static_cast<unsigned char>(source[end])))
                    end++;
            } else {
                while (end < source.size() &&
                       (std::isdigit(static_cast<unsigned char>(source[end])) || source[end] == '.'))
                    end++;
                if (end < source.size() && (source[end] == 'e' || source[end] == 'E')) {
                    size_t exponent = end + 1;
                    if (exponent < source.size() && (source[exponent] == '+' || source[exponent] == '-'))
                        exponent++;
                    if (exponent < source.size() &&
                        std::isdigit(static_cast<unsigned char>(source[exponent]))) {
                        end = exponent;
                        while (end < source.size() && std::isdigit(static_cast<unsigned char>(source[end])))
                            end++;
                    }
                }
            }
            while (end < source.size() && (source[end] == 'f' || source[end] == 'F' || source[end] == 'u' ||
                                           source[end] == 'U' || source[end] == 'l' || source[end] == 'L'))
                end++;
            return end;
        }
    }

    std::vector<Tok> Lex(const std::string& source) {
        std::vector<Tok> tokens;
        size_t cursor = 0;
        std::string whitespace;
        bool lineStart = true;
        while (cursor < source.size()) {
            const char c = source[cursor];
            if (c == '\n') {
                whitespace += c;
                cursor++;
                lineStart = true;
                continue;
            }
            if (c == ' ' || c == '\t' || c == '\r') {
                whitespace += c;
                cursor++;
                continue;
            }
            if (c == '/' && cursor + 1 < source.size() && source[cursor + 1] == '/') {
                while (cursor < source.size() && source[cursor] != '\n')
                    cursor++;
                whitespace += ' ';
                continue;
            }
            if (c == '/' && cursor + 1 < source.size() && source[cursor + 1] == '*') {
                const size_t end = source.find("*/", cursor + 2);
                const size_t stop = end == std::string::npos ? source.size() : end + 2;
                for (size_t k = cursor; k < stop; k++)
                    if (source[k] == '\n')
                        whitespace += '\n';
                whitespace += ' ';
                cursor = stop;
                continue;
            }
            if (c == '#' && lineStart) {
                const size_t end = DirectiveEnd(source, cursor);
                tokens.push_back({Tok::Directive, source.substr(cursor, end - cursor), whitespace});
                whitespace.clear();
                cursor = end;
                continue;
            }
            lineStart = false;
            if (IsIdStart(c)) {
                size_t end = cursor;
                while (end < source.size() && IsIdChar(source[end]))
                    end++;
                tokens.push_back({Tok::Ident, source.substr(cursor, end - cursor), whitespace});
                whitespace.clear();
                cursor = end;
                continue;
            }
            if (std::isdigit(static_cast<unsigned char>(c)) ||
                (c == '.' && cursor + 1 < source.size() &&
                 std::isdigit(static_cast<unsigned char>(source[cursor + 1])))) {
                const size_t end = NumberEnd(source, cursor);
                tokens.push_back({Tok::Number, source.substr(cursor, end - cursor), whitespace});
                whitespace.clear();
                cursor = end;
                continue;
            }
            tokens.push_back({Tok::Punct, std::string(1, c), whitespace});
            whitespace.clear();
            cursor++;
        }
        if (!whitespace.empty())
            tokens.push_back({Tok::Punct, "", whitespace});
        return tokens;
    }

    bool IsOpaqueType(const std::string& t) {
        return t.starts_with("sampler") || t.starts_with("isampler") || t.starts_with("usampler") ||
               t.starts_with("image") || t.starts_with("iimage") || t.starts_with("uimage") ||
               t == "atomic_uint";
    }

    namespace {
        const std::unordered_set<std::string>& BuiltinTypes() {
            static const std::unordered_set<std::string> set = {
                "void",   "bool",   "int",    "uint",   "float",  "double", "vec2",   "vec3",   "vec4",
                "ivec2",  "ivec3",  "ivec4",  "uvec2",  "uvec3",  "uvec4",  "bvec2",  "bvec3",  "bvec4",
                "mat2",   "mat3",   "mat4",   "mat2x2", "mat2x3", "mat2x4", "mat3x2", "mat3x3", "mat3x4",
                "mat4x2", "mat4x3", "mat4x4", "dvec2",  "dvec3",  "dvec4"};
            return set;
        }
    }

    bool IsType(const std::string& t) {
        return BuiltinTypes().contains(t) || IsOpaqueType(t);
    }

    bool IsQualifier(const std::string& t) {
        static const std::unordered_set<std::string> set = {
            "const",    "uniform",   "varying",       "attribute", "in",        "out",      "inout",
            "flat",     "smooth",    "noperspective", "centroid",  "invariant", "precise",  "highp",
            "mediump",  "lowp",      "buffer",        "shared",    "coherent",  "volatile", "restrict",
            "readonly", "writeonly", "sample",        "patch"};
        return set.contains(t);
    }

    std::string Join(const std::vector<Tok>& tokens, size_t first, size_t end) {
        std::string out;
        for (size_t i = first; i < end && i < tokens.size(); i++) {
            out += tokens[i].ws;
            out += tokens[i].text;
        }
        return out;
    }

    namespace {
        const std::regex& ImageDeclRegex() {
            static const std::regex kDecl(
                R"((layout\s*\(\s*([A-Za-z0-9_]+)[^)]*\)\s*)?(?:\b(?:readonly|writeonly|coherent|volatile|restrict|uniform)\s+)+([iu]?image(?:2D|3D|2DArray))\s+([A-Za-z_][A-Za-z0-9_]*)\s*;)");
            return kDecl;
        }
        ImageDecl DeclOf(const std::smatch& m) {
            return {m[2].matched ? m[2].str() : std::string(), m[3].str(), m[4].str()};
        }
    }

    std::vector<ImageDecl> FindImageDeclarationsSlow(const std::string& text) {
        std::vector<ImageDecl> out;
        for (auto it = std::sregex_iterator(text.begin(), text.end(), ImageDeclRegex());
             it != std::sregex_iterator(); ++it)
            out.push_back(DeclOf(*it));
        return out;
    }

    std::vector<ImageDecl> FindImageDeclarations(const std::string& text) {
        // A match always contains "image2D" or "image3D" and never a ';' before its own final one, nor '{' or
        // '}'. So every match lies inside the statement around such a word: from just after the previous ';',
        // '{' or '}' up to and including the next ';'. Matching there gives the same declarations in the same
        // order (a boundary character before the statement is a non-word character, as at the text's start).
        std::vector<ImageDecl> out;
        constexpr std::string_view prefix = "image";
        size_t scannedUntil = 0;
        for (size_t at = text.find(prefix); at != std::string::npos;
             at = text.find(prefix, at + prefix.size())) {
            const size_t dimension = at + prefix.size();
            if (dimension + 2 > text.size() || text[dimension] < '2' || text[dimension] > '3' ||
                text[dimension + 1] != 'D')
                continue;
            if (at < scannedUntil)
                continue;
            const size_t open = text.find_last_of(";{}", at);
            const size_t from = open == std::string::npos ? 0 : open + 1;
            const size_t semi = text.find(';', at);
            if (semi == std::string::npos)
                break;
            scannedUntil = semi + 1;
            const auto first = text.begin() + static_cast<std::ptrdiff_t>(from);
            const auto last = text.begin() + static_cast<std::ptrdiff_t>(semi + 1);
            for (auto it = std::sregex_iterator(first, last, ImageDeclRegex(),
                                                from == 0 ? std::regex_constants::match_default
                                                          : std::regex_constants::match_prev_avail);
                 it != std::sregex_iterator(); ++it)
                out.push_back(DeclOf(*it));
        }
        return out;
    }
}
