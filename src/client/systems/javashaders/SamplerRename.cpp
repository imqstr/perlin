#include "client/systems/javashaders/SamplerRename.hpp"

#include <algorithm>
#include <cstddef>
#include <set>
#include <string>

namespace perlin::jshader {
    using glsl::IsOpaqueType;
    using glsl::IsQualifier;
    using glsl::IsType;
    using glsl::Tok;

    namespace {
        constexpr const char* kLocalPrefix = "iris_local_";

        struct SamplerUniforms {
            std::set<std::string> names;
            std::set<size_t> declarationTokens;

            bool Declares(size_t token) const {
                return declarationTokens.contains(token);
            }
            bool IsSampler(const Tok& token) const {
                return token.kind == Tok::Ident && names.contains(token.text);
            }
        };

        struct Scope {
            size_t declaration, begin, end;
            std::string name;
        };

        SamplerUniforms FindSamplerUniforms(const std::vector<Tok>& tokens) {
            SamplerUniforms found;
            for (size_t i = 0; i < tokens.size(); i++) {
                if (tokens[i].kind != Tok::Ident || tokens[i].text != "uniform")
                    continue;
                bool opaque = false;
                for (size_t k = i + 1; k < tokens.size() && tokens[k].text != ";"; k++) {
                    if (tokens[k].kind != Tok::Ident)
                        continue;
                    if (IsOpaqueType(tokens[k].text)) {
                        opaque = true;
                        continue;
                    }
                    if (opaque && !IsQualifier(tokens[k].text) && !IsType(tokens[k].text)) {
                        found.names.insert(tokens[k].text);
                        found.declarationTokens.insert(k);
                    }
                }
            }
            return found;
        }

        class TypeNames {
        public:
            explicit TypeNames(const std::vector<Tok>& source) : tokens(source) {
                for (size_t i = 0; i + 1 < tokens.size(); i++)
                    if (tokens[i].text == "struct" && tokens[i + 1].kind == Tok::Ident)
                        structs.insert(tokens[i + 1].text);
            }

            bool IsTypeAt(size_t k) const {
                return tokens[k].kind == Tok::Ident && !IsOpaqueType(tokens[k].text) &&
                       (IsType(tokens[k].text) || structs.contains(tokens[k].text));
            }

        private:
            const std::vector<Tok>& tokens;
            std::set<std::string> structs;
        };

        std::string Renamed(const std::string& name) {
            return kLocalPrefix + name;
        }

        void RenameMemberAccesses(std::vector<Tok>& tokens, const SamplerUniforms& samplers) {
            for (size_t i = 1; i < tokens.size(); i++)
                if (samplers.IsSampler(tokens[i]) && tokens[i - 1].text == ".")
                    tokens[i].text = Renamed(tokens[i].text);
        }

        size_t DeclarationStart(const std::vector<Tok>& tokens, size_t at, size_t headerStart) {
            size_t start = at;
            int depth = 0;
            while (start > headerStart) {
                const std::string& previous = tokens[start - 1].text;
                if (previous == ")" || previous == "]") {
                    depth++;
                } else if (previous == "(" || previous == "[") {
                    if (depth == 0)
                        break;
                    depth--;
                } else if (depth == 0 && (previous == ";" || previous == "{" || previous == "}")) {
                    break;
                }
                start--;
            }
            while (start < at && tokens[start].kind == Tok::Ident && IsQualifier(tokens[start].text))
                start++;
            return start;
        }

        bool DeclaresLocal(const std::vector<Tok>& tokens, const TypeNames& types, size_t j,
                           size_t headerStart) {
            if (j > 0 && types.IsTypeAt(j - 1))
                return true;
            if (j == 0 || tokens[j - 1].text != ",")
                return false;
            const size_t start = DeclarationStart(tokens, j, headerStart);
            if (start >= j || !types.IsTypeAt(start))
                return false;
            if (start > 0 && tokens[start - 1].text == "(")
                return false;
            return !(start + 1 < tokens.size() && tokens[start + 1].text == "(");
        }

        // The declaration is renamed, but its initializer still sees the old
        // scope (e.g. vec4 tex = texture(tex, uv)). Nested blocks must not
        // rename sampler references before or after the local's lifetime.
        size_t DeclaratorEnd(const std::vector<Tok>& tokens, size_t at, size_t limit) {
            int depth = 0;
            for (size_t k = at + 1; k < limit; ++k) {
                const auto& word = tokens[k].text;
                if (word == "(" || word == "[" || word == "{")
                    ++depth;
                else if (word == ")" || word == "]" || word == "}") {
                    if (depth == 0)
                        return k;
                    --depth;
                } else if (depth == 0 && (word == "," || word == ";")) {
                    return k;
                }
            }
            return limit;
        }

        // A declaration in a for initializer is scoped to the loop, including a single-statement body.
        size_t LocalScopeEnd(const std::vector<Tok>& tokens, const std::vector<size_t>& ends,
                             const std::vector<size_t>& parentheses, size_t blockEnd) {
            for (auto it = parentheses.rbegin(); it != parentheses.rend(); ++it) {
                if (*it == 0 || tokens[*it - 1].text != "for")
                    continue;
                const size_t body = ends[*it];
                if (body >= tokens.size())
                    break;
                if (tokens[body].text == "{")
                    return std::min(blockEnd, ends[body]);
                return std::min(blockEnd, DeclaratorEnd(tokens, body, blockEnd) + 1);
            }
            return blockEnd;
        }

        std::vector<Scope> FindShadowingScopes(const std::vector<Tok>& tokens,
                                               const SamplerUniforms& samplers, const TypeNames& types) {
            std::vector<Scope> scopes;
            std::vector<size_t> ends(tokens.size(), tokens.size()), opens;
            for (size_t i = 0; i < tokens.size(); ++i) {
                const auto& word = tokens[i].text;
                if (word == "{" || word == "(") {
                    opens.push_back(i);
                } else if ((word == "}" || word == ")") && !opens.empty()) {
                    ends[opens.back()] = i + 1;
                    opens.pop_back();
                }
            }
            size_t headerStart = 0;
            std::vector<size_t> blocks, parentheses;
            for (size_t i = 0; i < tokens.size(); ++i) {
                const auto& word = tokens[i].text;
                if (word == "{") {
                    blocks.push_back(i);
                } else if (word == "}") {
                    if (!blocks.empty())
                        blocks.pop_back();
                    if (blocks.empty())
                        headerStart = i + 1;
                } else if (word == "(") {
                    parentheses.push_back(i);
                } else if (word == ")") {
                    if (!parentheses.empty())
                        parentheses.pop_back();
                } else if (word == ";" && blocks.empty() && parentheses.empty()) {
                    headerStart = i + 1;
                }
                if (!samplers.IsSampler(tokens[i]) || samplers.Declares(i) ||
                    !DeclaresLocal(tokens, types, i, headerStart))
                    continue;
                if (blocks.empty()) {
                    if (parentheses.empty())
                        continue; // a duplicate global declaration is invalid GLSL
                    // Function parameter (including prototypes).
                    const size_t body = ends[parentheses.front()];
                    const size_t end = body < tokens.size() && tokens[body].text == "{" ? ends[body] : body;
                    scopes.push_back({i, body, end, word});
                    continue;
                }
                const size_t end = LocalScopeEnd(tokens, ends, parentheses, ends[blocks.back()]);
                scopes.push_back({i, DeclaratorEnd(tokens, i, end), end, word});
            }
            return scopes;
        }

        void RenameInScopes(std::vector<Tok>& tokens, const SamplerUniforms& samplers,
                            const std::vector<Scope>& scopes) {
            for (const Scope& scope : scopes) {
                tokens[scope.declaration].text = Renamed(scope.name);
                for (size_t j = scope.begin; j < scope.end; ++j)
                    if (tokens[j].kind == Tok::Ident && tokens[j].text == scope.name && !samplers.Declares(j))
                        tokens[j].text = Renamed(scope.name);
            }
        }
    }

    void RenameShadowedSamplers(std::vector<Tok>& tokens) {
        const SamplerUniforms samplers = FindSamplerUniforms(tokens);
        if (samplers.names.empty())
            return;
        const TypeNames types(tokens);
        RenameMemberAccesses(tokens, samplers);
        RenameInScopes(tokens, samplers, FindShadowingScopes(tokens, samplers, types));
    }
}
