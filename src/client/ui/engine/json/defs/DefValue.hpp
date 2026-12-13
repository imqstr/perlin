#pragma once
#include "client/ui/engine/UiTypes.hpp"
#include "client/ui/engine/util/LenientJson.hpp"
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string_view>

namespace perlin::ui::engine::json {
    class DefValue {
    public:
        using Array = std::vector<DefValue>;
        using Object = std::map<std::string, DefValue, std::less<>>;
        DefValue() = default;
        explicit DefValue(UiValue value);
        explicit DefValue(Array value);
        explicit DefValue(Object value);
        [[nodiscard]] static DefValue unsignedInteger(std::uint64_t value);
        [[nodiscard]] bool isUnsignedInteger() const {
            return this->mUnsigned.has_value();
        }
        [[nodiscard]] static DefValue read(LenientValue value);
        [[nodiscard]] const UiValue* scalar() const;
        [[nodiscard]] std::size_t cost() const {
            return this->mCost;
        }
        [[nodiscard]] std::size_t depth() const {
            return this->mDepth;
        }
        [[nodiscard]] const Array* array() const;
        [[nodiscard]] const Object* object() const;
        [[nodiscard]] const std::string* string() const;
        [[nodiscard]] DefValue literalText() const {
            auto result = *this;
            result.mLiteralText = this->string() != nullptr;
            return result;
        }
        [[nodiscard]] bool isLiteralText() const {
            return this->mLiteralText;
        }
        [[nodiscard]] bool isNull() const;
        [[nodiscard]] DefValue get(std::string_view key) const;
        [[nodiscard]] bool operator==(const DefValue& other) const;

    private:
        std::size_t mCost{ 1 };
        std::size_t mDepth{ 1 };
        bool mLiteralText{};
        std::optional<std::uint64_t> mUnsigned{};
        std::variant<std::monostate, std::shared_ptr<const UiValue>, std::shared_ptr<const Array>, std::shared_ptr<const Object>>
            mValue{};
    };
} // namespace perlin::ui::engine::json
