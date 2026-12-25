#include "client/systems/javashaders/FullOutputs.hpp"
#include "client/systems/javashaders/GlslTokens.hpp"

#include <algorithm>
#include <array>
#include <string>
#include <string_view>
#include <vector>

namespace perlin::jshader {
    namespace {
        // The part of a stage that starts with the main() of the pack.
        std::string PackMain(const std::string& glsl) {
            const size_t at = glsl.find("iris_user_main");
            return at == std::string::npos ? std::string() : glsl.substr(at);
        }

        // Statements that main() runs on every path, without blanks. None when it can return early.
        std::vector<std::string> CertainStatements(const std::vector<glsl::Tok>& tokens) {
            std::vector<std::string> statements;
            std::string statement;
            int braces = 0, parentheses = 0;
            for (const glsl::Tok& token : tokens) {
                const std::string& text = token.text;
                if (text == "return" || token.kind == glsl::Tok::Directive)
                    return {};
                if (text == "(")
                    ++parentheses;
                else if (text == ")")
                    --parentheses;
                const bool ends = parentheses == 0 && (text == ";" || text == "{" || text == "}");
                if (!ends) {
                    statement += text;
                    continue;
                }
                if (braces == 0 && text == ";") // only a declaration
                    return {};
                if (braces == 1 && text == ";")
                    statements.push_back(statement);
                statement.clear();
                if (text == "{")
                    ++braces;
                else if (text == "}" && --braces == 0)
                    return statements;
            }
            return {};
        }

        bool Assigns(const std::string& statement, const std::string& name) {
            return statement.starts_with(name + "=") && !statement.starts_with(name + "==");
        }

        // A local variable may hide an output of the same name.
        bool DeclaresLocal(const std::vector<glsl::Tok>& tokens, const std::string& name) {
            for (size_t i = 1; i < tokens.size(); ++i)
                if (tokens[i].text == name &&
                    (tokens[i - 1].kind == glsl::Tok::Ident || tokens[i - 1].text == ","))
                    return true;
            return false;
        }

        size_t CountOf(std::string_view text, std::string_view word) {
            size_t count = 0;
            for (size_t at = text.find(word); at != text.npos; at = text.find(word, at + word.size()))
                ++count;
            return count;
        }

        // The vertex stage of a pass draws the full-screen quad as it is.
        bool KeepsScreenQuad(const std::string& glsl) {
            static constexpr std::array<std::string_view, 4> positions = {
                "(iris_ProjMat*iris_ModelViewMat*vec4(iris_Position,1.0))",
                "(iris_ProjMat*iris_ModelViewMat)*vec4(iris_Position,1.0)",
                "iris_ProjMat*iris_ModelViewMat*vec4(iris_Position,1.0)",
                "vec4(vec4(iris_Position,1.0).xy*2.0-1.0,0.0,1.0)"};
            static constexpr std::string_view builtin = "gl_Position";
            const size_t footer = glsl.rfind("\nvoid main() {");
            if (footer == std::string::npos ||
                CountOf(std::string_view(glsl).substr(0, footer), builtin) != 1 ||
                CountOf(glsl, "gl_") != CountOf(glsl, builtin))
                return false;
            return std::ranges::any_of(
                CertainStatements(glsl::Lex(PackMain(glsl))), [](const auto& statement) {
                    return statement.starts_with("gl_Position=") &&
                           std::ranges::contains(positions,
                                                 std::string_view(statement).substr(builtin.size() + 1));
                });
        }
    }

    uint32_t FullOutputs(const ProgramResult& program) {
        const std::string& fragment = program.fragment.glsl;
        if (program.tessellated || program.geometryEnabled || fragment.contains("discard") ||
            fragment.contains("demote") || fragment.contains("terminateInvocation") ||
            fragment.contains("gl_SampleMask") || !KeepsScreenQuad(program.vertex.glsl))
            return 0;
        const auto tokens = glsl::Lex(PackMain(fragment));
        const auto statements = CertainStatements(tokens);
        uint32_t written = 0;
        for (const int output : program.fragment.drawBuffers) {
            const std::string declaration = "layout(location = " + std::to_string(output) + ") out vec4 ";
            const size_t at = fragment.find(declaration);
            if (at == std::string::npos)
                continue;
            const size_t start = at + declaration.size();
            const std::string name = fragment.substr(start, fragment.find(';', start) - start);
            if (!DeclaresLocal(tokens, name) && std::ranges::any_of(statements, [&](const auto& statement) {
                    return Assigns(statement, name);
                }))
                written |= 1u << output;
        }
        return written;
    }
}
