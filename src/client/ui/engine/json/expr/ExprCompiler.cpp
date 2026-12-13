#include "client/ui/engine/json/expr/ExprCompiler.hpp"
#include "client/ui/engine/json/expr/ExprLimits.hpp"
#include "client/ui/engine/util/FnvHash.hpp"
#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <optional>
#include <string>
#include <system_error>
#include <utility>

namespace perlin::ui::engine::json {
    namespace {
        int precedence(ExprOp op) {
            switch (op) {
            case ExprOp::Group:
                return 0;
            case ExprOp::Or:
            case ExprOp::And:
                return 1;
            case ExprOp::Equal:
            case ExprOp::Less:
            case ExprOp::Greater:
                return 2;
            case ExprOp::Add:
            case ExprOp::Subtract:
                return 3;
            case ExprOp::Multiply:
            case ExprOp::Divide:
                return 4;
            default:
                return 5;
            }
        }

        std::optional<ExprOp> expressionOperator(std::string_view token) {
            if (token == "or") return ExprOp::Or;
            if (token == "and") return ExprOp::And;
            if (token == "not") return ExprOp::Not;
            if (token == "=") return ExprOp::Equal;
            if (token == "<") return ExprOp::Less;
            if (token == ">") return ExprOp::Greater;
            if (token == "+") return ExprOp::Add;
            if (token == "-") return ExprOp::Subtract;
            if (token == "*") return ExprOp::Multiply;
            if (token == "/") return ExprOp::Divide;
            return std::nullopt;
        }

        std::expected<std::string_view, ExprError> nextToken(std::string_view& input, bool operand) {
            constexpr std::string_view Separators{ "()+-*/<>=!%'\" \t\r\n\v\f" };
            const char first = input.front();
            std::size_t length{ 1 };
            if (first == '\'' || first == '"') {
                const auto end = input.find(first, 1);
                if (end == input.npos) return std::unexpected(ExprError::Syntax);
                length = end + 1;
            } else if (
                Separators.find(first) == Separators.npos
                || (operand && first == '-' && input.size() > 1 && std::isdigit(static_cast<unsigned char>(input[1])))
            ) {
                if (std::isdigit(static_cast<unsigned char>(first)) || first == '.' || first == '-') {
                    double ignored{};
                    const auto prefix = std::from_chars(input.data(), input.data() + input.size(), ignored);
                    length = std::max(length, static_cast<std::size_t>(prefix.ptr - input.data()));
                }
                const auto separator = input.find_first_of(Separators, length);
                length = separator == input.npos ? input.size() : separator;
            }
            const auto token = input.substr(0, length);
            input.remove_prefix(length);
            return token;
        }

        std::expected<UiValue, ExprError> literal(std::string_view token) {
            if (token.front() == '\'' || token.front() == '"') return std::string{ token.substr(1, token.size() - 2) };
            std::int64_t integer{};
            const auto end = token.data() + token.size();
            const auto integral = std::from_chars(token.data(), end, integer);
            if (integral.ec == std::errc{}
                && (integral.ptr == end || (*integral.ptr != '.' && *integral.ptr != 'e' && *integral.ptr != 'E')))
                return integer;
            double number{};
            const auto decimal = std::from_chars(token.data(), end, number);
            if (decimal.ptr == end || integral.ec == std::errc::result_out_of_range) {
                if (decimal.ec == std::errc::result_out_of_range || !std::isfinite(number))
                    return std::unexpected(ExprError::Number);
                if (decimal.ec == std::errc{}) return number;
            }
            if (integral.ec == std::errc{}) return integer;
            if (token == "true" || token == "false") return token == "true";
            return std::string{ token };
        }
    } // namespace

    std::expected<ExprProgram, ExprError> ExprCompiler::compile(std::string_view source, const UiVariableScope& variables) {
        return ExprCompiler::compileWithLookup(source, [&variables](std::string_view token) -> std::expected<UiValue, ExprError> {
            const std::string name{ token };
            auto found = variables.find(name);
            if (found == variables.end()) found = variables.find(name + "|default");
            if (found == variables.end()) return std::unexpected(ExprError::MissingVariable);
            if (const auto* text = std::get_if<std::string>(&found->second); text && text->size() > ExprLimits::ValueBytes)
                return std::unexpected(ExprError::Limit);
            return found->second;
        });
    }
    std::expected<ExprProgram, ExprError> ExprCompiler::compileWithLookup(std::string_view source, const VariableLookup& lookup) {
        if (source.size() > ExprLimits::SourceBytes) return std::unexpected(ExprError::Limit);
        const auto original = source;
        ExprProgram program{};
        std::vector<ExprOp> operators{};
        std::size_t depth{}, tokens{}, stack{}, constantBytes{};
        bool operand{ true }, unary{};
        const auto emit = [&] {
            const auto op = operators.back();
            operators.pop_back();
            program.mCode.push_back({ op, 0 });
            if (op != ExprOp::Positive && op != ExprOp::Negative && op != ExprOp::Not) --stack;
        };
        while (true) {
            const auto start = source.find_first_not_of(" \t\r\n\v\f");
            if (start == source.npos) break;
            source.remove_prefix(start);
            if (++tokens > ExprLimits::Tokens) return std::unexpected(ExprError::Limit);
            auto next = nextToken(source, operand && !unary);
            if (!next) return std::unexpected(next.error());
            const auto token = *next;
            if (token == "(") {
                if (!operand) return std::unexpected(ExprError::Syntax);
                if (++depth > ExprLimits::Depth) return std::unexpected(ExprError::Limit);
                operators.push_back(ExprOp::Group);
                unary = false;
            } else if (token == ")") {
                if (operand || !depth) return std::unexpected(ExprError::Syntax);
                while (operators.back() != ExprOp::Group)
                    emit();
                operators.pop_back();
                --depth;
            } else if (auto op = expressionOperator(token)) {
                if (operand) {
                    if (unary || (*op != ExprOp::Not && *op != ExprOp::Add && *op != ExprOp::Subtract))
                        return std::unexpected(ExprError::Syntax);
                    if (*op == ExprOp::Add) *op = ExprOp::Positive;
                    if (*op == ExprOp::Subtract) *op = ExprOp::Negative;
                    unary = true;
                } else {
                    if (*op == ExprOp::Not) return std::unexpected(ExprError::Syntax);
                    while (!operators.empty() && precedence(operators.back()) >= precedence(*op))
                        emit();
                    operand = true;
                    unary = false;
                }
                operators.push_back(*op);
            } else {
                if (!operand || token == "!" || token == "%") return std::unexpected(ExprError::Syntax);
                if ((token.front() == '#' || token.front() == '$') && token.size() == 1)
                    return std::unexpected(ExprError::Syntax);
                if (token.front() == '#') {
                    const auto hash = fnv1a32Hash(token);
                    const auto found = std::ranges::find(program.mBindings, hash);
                    const auto slot = static_cast<std::size_t>(found - program.mBindings.begin());
                    if (found == program.mBindings.end()) {
                        program.mBindings.push_back(hash);
                        program.mSpellings.emplace_back(token);
                    }
                    program.mCode.push_back({ ExprOp::Binding, slot });
                } else {
                    UiValue value{};
                    if (token.front() == '$') {
                        if (!lookup) return std::unexpected(ExprError::MissingVariable);
                        auto captured = lookup(token);
                        if (!captured) return std::unexpected(captured.error());
                        if (const auto* text = std::get_if<std::string>(&*captured);
                            text && text->size() > ExprLimits::ValueBytes)
                            return std::unexpected(ExprError::Limit);
                        if (const auto* number = std::get_if<double>(&*captured); number && !std::isfinite(*number))
                            return std::unexpected(ExprError::Number);
                        value = std::move(*captured);
                    } else {
                        auto parsed = literal(token);
                        if (!parsed) return std::unexpected(parsed.error());
                        value = std::move(*parsed);
                    }
                    if (const auto* text = std::get_if<std::string>(&value)) {
                        constantBytes += text->size();
                        if (constantBytes > ExprLimits::TotalBytes) return std::unexpected(ExprError::Limit);
                    }
                    program.mCode.push_back({ ExprOp::Constant, program.mConstants.size() });
                    program.mConstants.push_back(std::move(value));
                }
                program.mStackSize = std::max(program.mStackSize, ++stack);
                operand = false;
                unary = false;
            }
        }
        if (operand || depth) return std::unexpected(ExprError::Syntax);
        while (!operators.empty())
            emit();
        program.mSource = original;
        return program;
    }
} // namespace perlin::ui::engine::json
