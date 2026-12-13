#pragma once
#include "client/ui/engine/UiTypes.hpp"
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <vector>
#include "client/ui/engine/util/UniqueFunction.hpp"

namespace perlin::ui::engine::json {
    struct PropertyBag;
    enum class ExprError {
        Syntax,
        Limit,
        MissingVariable,
        MissingBinding,
        Number,
        ZeroDivisor
    };
    enum class ExprOp : std::uint8_t {
        Constant,
        Binding,
        Group,
        Or,
        And,
        Equal,
        Less,
        Greater,
        Add,
        Subtract,
        Multiply,
        Divide,
        Positive,
        Negative,
        Not
    };
    class ExprProgram {
    public:
        [[nodiscard]] std::string_view source() const {
            return this->mSource;
        }
        [[nodiscard]] bool directBinding() const {
            return this->mCode.size() == 1 && this->mCode.front().mOp == ExprOp::Binding;
        }
        [[nodiscard]] std::span<const std::string> bindingSpellings() const {
            return this->mSpellings;
        }
        [[nodiscard]] std::span<const std::uint32_t> bindingNames() const;
        [[nodiscard]] std::expected<UiValue, ExprError>
        evaluate(const PropertyBag& bag, const UiBehaviourSwitches& switches) const;

    private:
        friend class ExprCompiler;
        struct Instruction {
            ExprOp mOp{};
            std::size_t mIndex{};
        };
        std::string mSource{};
        std::vector<Instruction> mCode{};
        std::vector<UiValue> mConstants{};
        std::vector<std::uint32_t> mBindings{};
        std::vector<std::string> mSpellings{};
        std::size_t mStackSize{};
    };
    class ExprCompiler {
    public:
        using VariableLookup = UniqueFunction<std::expected<UiValue, ExprError>(std::string_view)>;
        [[nodiscard]] static std::expected<ExprProgram, ExprError>
        compileWithLookup(std::string_view source, const VariableLookup& lookup);
        [[nodiscard]] static std::expected<ExprProgram, ExprError>
        compile(std::string_view source, const UiVariableScope& variables);
    };
} // namespace perlin::ui::engine::json
