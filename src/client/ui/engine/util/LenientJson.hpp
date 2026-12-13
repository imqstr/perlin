#pragma once
#include "client/ui/engine/pch.hpp"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace perlin::ui::engine {
    enum class JsonKind : std::uint8_t {
        Null,
        Bool,
        Number,
        String,
        Array,
        Object,
    };

    enum class JsonErrorCode : std::uint8_t {
        UnexpectedEnd,
        UnexpectedToken,
        BadNumber,
        BadString,
        BadEscape,
        UnterminatedComment,
        TooDeep,
        TrailingContent,
        TooLarge,
    };

    inline constexpr std::size_t MaxLenientJsonBytes{ std::size_t{ 8 } << 20 };

    struct JsonError {
        JsonErrorCode mCode{};
        std::size_t mOffset{};
    };

    [[nodiscard]] std::string_view describeJsonError(JsonErrorCode code) noexcept;

    struct LenientStorage;
    struct LenientMember;

    class LenientValue {
    public:
        LenientValue() = default;

        [[nodiscard]] bool exists() const noexcept {
            return this->mStorage != nullptr;
        }
        [[nodiscard]] JsonKind kind() const noexcept;
        [[nodiscard]] bool isNull() const noexcept {
            return this->kind() == JsonKind::Null;
        }
        [[nodiscard]] bool isBool() const noexcept {
            return this->kind() == JsonKind::Bool;
        }
        [[nodiscard]] bool isNumber() const noexcept {
            return this->kind() == JsonKind::Number;
        }
        [[nodiscard]] bool isString() const noexcept {
            return this->kind() == JsonKind::String;
        }
        [[nodiscard]] bool isArray() const noexcept {
            return this->kind() == JsonKind::Array;
        }
        [[nodiscard]] bool isObject() const noexcept {
            return this->kind() == JsonKind::Object;
        }

        [[nodiscard]] std::optional<bool> asBool() const noexcept;
        [[nodiscard]] std::optional<double> asNumber() const noexcept;
        [[nodiscard]] std::optional<std::int64_t> asInteger() const noexcept;
        [[nodiscard]] std::optional<std::string_view> asString() const noexcept;

        [[nodiscard]] std::size_t size() const noexcept;
        [[nodiscard]] LenientValue at(std::size_t index) const noexcept;
        [[nodiscard]] LenientValue get(std::string_view key) const noexcept;
        [[nodiscard]] bool contains(std::string_view key) const noexcept;
        [[nodiscard]] std::span<const LenientValue> elements() const noexcept;
        [[nodiscard]] std::span<const LenientMember> members() const noexcept;
        // The game's JSON keeps only the last value of a repeated key.
        [[nodiscard]] std::vector<LenientMember> lastMembers() const;

    private:
        friend class LenientJson;
        friend struct LenientStorage;

        LenientValue(const LenientStorage* storage, const std::uint32_t node) noexcept : mStorage{ storage }, mNode{ node } {
        }

        const LenientStorage* mStorage{};
        std::uint32_t mNode{};
    };

    struct LenientMember {
        std::string_view mKey{};
        std::uint32_t mHash{};
        LenientValue mValue{};
    };

    class LenientJson {
    public:
        LenientJson(LenientJson&&) noexcept;
        LenientJson& operator=(LenientJson&&) noexcept;
        LenientJson(const LenientJson&) = delete;
        LenientJson& operator=(const LenientJson&) = delete;
        ~LenientJson();

        [[nodiscard]] static std::expected<LenientJson, JsonError> parse(std::string_view source);

        [[nodiscard]] LenientValue root() const noexcept;

    private:
        explicit LenientJson(std::unique_ptr<const LenientStorage> storage) noexcept;

        std::unique_ptr<const LenientStorage> mStorage{};
    };
} // namespace perlin::ui::engine
