#include "client/ui/engine/json/bindings/IScreenLogic.hpp"
#include "client/ui/engine/json/expr/ExprCompiler.hpp"
#include "client/ui/engine/json/expr/ExprLimits.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <limits>
#include <string>
#include <system_error>
#include <utility>

namespace perlin::ui::engine::json {
    namespace {
        using Result = std::expected<UiValue, ExprError>;

        bool truth(const UiValue& value) {
            if (const auto* text = std::get_if<std::string>(&value)) return !text->empty();
            if (const auto* number = std::get_if<double>(&value)) return *number != 0;
            if (const auto* integer = std::get_if<std::int64_t>(&value)) return *integer != 0;
            return std::get<bool>(value);
        }

        std::int64_t integral(const UiValue& value) {
            if (const auto* integer = std::get_if<std::int64_t>(&value)) return *integer;
            return std::get<bool>(value) ? 1 : 0;
        }

        double numeric(const UiValue& value) {
            if (const auto* number = std::get_if<double>(&value)) return *number;
            if (const auto* text = std::get_if<std::string>(&value)) {
                std::string_view run{ *text };
                const auto start = run.find_first_not_of(" \t\r\n\v\f");
                if (start == run.npos) return 0;
                run.remove_prefix(start);
                if (run.starts_with('+')) run.remove_prefix(1);
                double number{};
                auto parsed = std::from_chars(run.data(), run.data() + run.size(), number);
                return parsed.ec == std::errc{} && std::isfinite(number) ? number : 0;
            }
            return static_cast<double>(integral(value));
        }

        Result finite(double number) {
            if (!std::isfinite(number)) return std::unexpected(ExprError::Number);
            return number;
        }

        std::string asText(const UiValue& value) {
            if (const auto* text = std::get_if<std::string>(&value)) return *text;
            if (const auto* flag = std::get_if<bool>(&value)) return *flag ? "true" : "false";
            return {};
        }
        std::string concatText(const UiValue& value) {
            if (const auto* integer = std::get_if<std::int64_t>(&value)) return std::to_string(*integer);
            return asText(value);
        }

        Result occurrences(const std::string& text, const std::string& needle, bool remove) {
            if (!remove && text.empty() && needle.empty()) return std::int64_t{ 1 };
            if (needle.empty() || needle.size() > text.size()) return remove ? UiValue{ text } : UiValue{ std::int64_t{} };
            std::vector<std::size_t> prefix(needle.size());
            for (std::size_t i{ 1 }, matched{}; i < needle.size(); ++i) {
                while (matched && needle[i] != needle[matched])
                    matched = prefix[matched - 1];
                if (needle[i] == needle[matched]) ++matched;
                prefix[i] = matched;
            }
            std::int64_t count{};
            std::string rest{};
            std::size_t copied{};
            for (std::size_t i{}, matched{}; i < text.size(); ++i) {
                while (matched && text[i] != needle[matched])
                    matched = prefix[matched - 1];
                if (text[i] == needle[matched]) ++matched;
                if (matched == needle.size()) {
                    if (remove) rest.append(text, copied, i + 1 - matched - copied);
                    copied = i + 1;
                    matched = 0;
                    ++count;
                }
            }
            if (!remove) return count;
            rest.append(text, copied);
            return rest;
        }

        Result formatOperand(const std::string& spec, const UiValue& value) {
            auto text = asText(value);
            if (!spec.starts_with("%.") || !spec.ends_with('s')) return text;
            auto digits = std::string_view{ spec }.substr(2);
            digits.remove_prefix(digits.find_first_not_of(" \t\r\n\f\v"));
            if (digits.starts_with('+')) digits.remove_prefix(1);
            std::uint64_t precision{};
            const auto parsed = std::from_chars(digits.data(), digits.data() + digits.size(), precision);
            if (parsed.ec == std::errc{} && precision < text.size()) text.resize(static_cast<std::size_t>(precision));
            return text;
        }

        Result arithmetic(ExprOp op, const UiValue& left, const UiValue& right) {
            const bool integer = !std::holds_alternative<double>(left) && !std::holds_alternative<double>(right)
                                 && !std::holds_alternative<std::string>(left) && !std::holds_alternative<std::string>(right);
            const double x = numeric(left), y = numeric(right);
            if (op == ExprOp::Divide && y == 0) return left;
            if (integer) {
                constexpr auto Min = std::numeric_limits<std::int64_t>::min();
                constexpr auto Max = std::numeric_limits<std::int64_t>::max();
                const auto a = integral(left), b = integral(right);
                switch (op) {
                case ExprOp::Add:
                    if (!((b > 0 && a > Max - b) || (b < 0 && a < Min - b))) return a + b;
                    break;
                case ExprOp::Subtract:
                    if (!((b < 0 && a > Max + b) || (b > 0 && a < Min + b))) return a - b;
                    break;
                case ExprOp::Multiply:
                    if (b == 0) return std::int64_t{};
                    if (b > 0 && a <= Max / b && a >= Min / b) return a * b;
                    if (b == -1 && a != Min) return -a;
                    if (b < -1 && a >= Max / b && a <= Min / b) return a * b;
                    break;
                case ExprOp::Divide:
                    if (!(a == Min && b == -1)) return a / b;
                    break;
                default:
                    return std::unexpected(ExprError::Syntax);
                }
            }
            switch (op) {
            case ExprOp::Add:
                return finite(x + y);
            case ExprOp::Subtract:
                return finite(x - y);
            case ExprOp::Multiply:
                return finite(x * y);
            case ExprOp::Divide:
                return finite(x / y);
            default:
                return std::unexpected(ExprError::Syntax);
            }
        }

        Result binary(ExprOp op, const UiValue& left, const UiValue& right) {
            const auto* a = std::get_if<std::string>(&left);
            const auto* b = std::get_if<std::string>(&right);
            switch (op) {
            case ExprOp::Or:
                return truth(left) || truth(right);
            case ExprOp::And:
                return truth(left) && truth(right);
            case ExprOp::Equal:
                if (a && b) return *a == *b;
                if (std::holds_alternative<bool>(left) || std::holds_alternative<bool>(right)) return truth(left) == truth(right);
                return numeric(left) == numeric(right);
            case ExprOp::Less:
                return a && b ? *a < *b : numeric(left) < numeric(right);
            case ExprOp::Greater:
                return a && b ? *a > *b : numeric(left) > numeric(right);
            case ExprOp::Add:
                if (a || b) {
                    auto first = concatText(left);
                    const auto second = concatText(right);
                    if (first.size() + second.size() > ExprLimits::ValueBytes) return std::unexpected(ExprError::Limit);
                    first += second;
                    return first;
                }
                break;
            case ExprOp::Multiply:
                if (a) return formatOperand(*a, right);
                if (b) return left;
                break;
            case ExprOp::Subtract:
                if (a && b) return occurrences(*a, *b, true);
                break;
            case ExprOp::Divide:
                if (a) return occurrences(*a, asText(right), false);
                if (b) return std::holds_alternative<double>(left) ? UiValue{ 0.0 } : UiValue{ std::int64_t{} };
                break;
            default:
                return std::unexpected(ExprError::Syntax);
            }
            return arithmetic(op, left, right);
        }

        Result unary(ExprOp op, const UiValue& value) {
            if (op == ExprOp::Not) return !truth(value);
            if (std::holds_alternative<std::int64_t>(value) || std::holds_alternative<bool>(value)) {
                const auto integer = integral(value);
                if (op == ExprOp::Positive) return integer;
                if (integer != std::numeric_limits<std::int64_t>::min()) return -integer;
            }
            return finite(op == ExprOp::Positive ? numeric(value) : -numeric(value));
        }
    } // namespace

    std::span<const std::uint32_t> ExprProgram::bindingNames() const {
        return this->mBindings;
    }

    std::expected<UiValue, ExprError> ExprProgram::evaluate(const PropertyBag& bag, const UiBehaviourSwitches&) const {
        std::vector<UiValue> stack{};
        stack.reserve(this->mStackSize);
        std::size_t bytes{};
        for (const auto& instruction : this->mCode) {
            const auto op = instruction.mOp;
            if (op == ExprOp::Constant || op == ExprOp::Binding) {
                const UiValue* value{};
                if (op == ExprOp::Constant)
                    value = &this->mConstants[instruction.mIndex];
                else {
                    const auto found = bag.mValues.find(this->mBindings[instruction.mIndex]);
                    if (found == bag.mValues.end()) return std::unexpected(ExprError::MissingBinding);
                    value = &found->second;
                }
                if (const auto* text = std::get_if<std::string>(value)) {
                    if (text->size() > ExprLimits::ValueBytes) return std::unexpected(ExprError::Limit);
                    bytes += text->size();
                    if (bytes > ExprLimits::TotalBytes) return std::unexpected(ExprError::Limit);
                }
                if (const auto* number = std::get_if<double>(value); number && !std::isfinite(*number))
                    return std::unexpected(ExprError::Number);
                stack.push_back(*value);
            } else {
                auto right = std::move(stack.back());
                stack.pop_back();
                Result result{};
                if (op == ExprOp::Positive || op == ExprOp::Negative || op == ExprOp::Not)
                    result = unary(op, right);
                else {
                    result = binary(op, stack.back(), right);
                    stack.pop_back();
                }
                if (!result) return result;
                if (const auto* text = std::get_if<std::string>(&*result)) {
                    bytes += text->size();
                    if (bytes > ExprLimits::TotalBytes) return std::unexpected(ExprError::Limit);
                }
                stack.push_back(std::move(*result));
            }
        }
        if (stack.size() != 1) return std::unexpected(ExprError::Syntax);
        return std::move(stack.back());
    }
} // namespace perlin::ui::engine::json
