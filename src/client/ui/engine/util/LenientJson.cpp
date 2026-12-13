#include "client/ui/engine/pch.hpp"
#include "client/ui/engine/util/LenientJson.hpp"

#include "client/ui/engine/util/CommentStrip.hpp"
#include "client/ui/engine/util/FnvHash.hpp"
#include "client/ui/engine/util/HexDigit.hpp"
#include "client/ui/engine/util/JsonScan.hpp"

#include <algorithm>
#include <charconv>
#include <unordered_set>
#include <utility>
#include <vector>

namespace perlin::ui::engine {
    struct LenientStorage {
        struct Node {
            JsonKind mKind{};
            bool mBool{};
            bool mHasInteger{};
            std::uint32_t mFirst{};
            std::uint32_t mCount{};
            std::int64_t mInteger{};
            double mNumber{};
            std::string_view mString{};
        };

        [[nodiscard]] const Node& node(const LenientValue value) const {
            return this->mNodes[value.mNode];
        }

        [[nodiscard]] LenientValue handle(const std::uint32_t node) const {
            return LenientValue{ this, node };
        }

        std::vector<char> mText{};
        std::vector<Node> mNodes{};
        std::vector<LenientValue> mElements{};
        std::vector<LenientMember> mMembers{};
        LenientValue mRoot{};
    };

    namespace {
        constexpr std::string_view Utf8Bom{ "\xEF\xBB\xBF" };
        constexpr std::string_view TrueText{ "true" };
        constexpr std::string_view FalseText{ "false" };
        constexpr std::string_view NullText{ "null" };
        constexpr std::uint32_t ReplacementCodePoint{ 0xFFFD };
        constexpr std::uint32_t HighSurrogateFirst{ 0xD800 };
        constexpr std::uint32_t HighSurrogateLast{ 0xDBFF };
        constexpr std::uint32_t LowSurrogateFirst{ 0xDC00 };
        constexpr std::uint32_t LowSurrogateLast{ 0xDFFF };
        constexpr std::uint32_t SurrogateBase{ 0x10000 };
        constexpr unsigned HexDigitCount{ 4 };
        constexpr unsigned HexDigitBits{ 4 };
        constexpr std::size_t UnicodeEscapeLength{ 6 };
        constexpr std::uint32_t TwoByteLimit{ 0x80 };
        constexpr std::uint32_t ThreeByteLimit{ 0x800 };
        constexpr std::uint32_t FourByteLimit{ 0x10000 };
        constexpr std::uint32_t TwoByteLead{ 0xC0 };
        constexpr std::uint32_t ThreeByteLead{ 0xE0 };
        constexpr std::uint32_t FourByteLead{ 0xF0 };
        constexpr unsigned SurrogatePayloadBits{ 10 };
        constexpr std::size_t EscapePrefixLength{ 2 };

        [[nodiscard]] bool isDigit(const char c) {
            return c >= '0' && c <= '9';
        }

        [[nodiscard]] bool isWordChar(const char c) {
            return isDigit(c) || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
        }

        std::size_t writeUtf8(char* out, const std::uint32_t code) {
            constexpr std::uint32_t Continuation{ 0x80 };
            constexpr std::uint32_t PayloadMask{ 0x3F };
            constexpr unsigned PayloadBits{ 6 };
            if (code < TwoByteLimit) {
                out[0] = static_cast<char>(code);
                return 1;
            }
            if (code < ThreeByteLimit) {
                out[0] = static_cast<char>(TwoByteLead | (code >> PayloadBits));
                out[1] = static_cast<char>(Continuation | (code & PayloadMask));
                return 2;
            }
            if (code < FourByteLimit) {
                out[0] = static_cast<char>(ThreeByteLead | (code >> (2 * PayloadBits)));
                out[1] = static_cast<char>(Continuation | ((code >> PayloadBits) & PayloadMask));
                out[2] = static_cast<char>(Continuation | (code & PayloadMask));
                return 3;
            }
            out[0] = static_cast<char>(FourByteLead | (code >> (3 * PayloadBits)));
            out[1] = static_cast<char>(Continuation | ((code >> (2 * PayloadBits)) & PayloadMask));
            out[2] = static_cast<char>(Continuation | ((code >> PayloadBits) & PayloadMask));
            out[3] = static_cast<char>(Continuation | (code & PayloadMask));
            return 4;
        }

        class Parser {
        public:
            explicit Parser(LenientStorage& storage) : mStorage{ storage }, mText{ storage.mText.data() }, mSize{ storage.mText.size() } {
            }

            [[nodiscard]] std::expected<LenientValue, JsonError> run() {
                if (this->view().starts_with(Utf8Bom)) {
                    this->mPos = Utf8Bom.size();
                }
                if (!this->skipTrivia()) {
                    return std::unexpected{ this->mError };
                }
                if (this->atEnd()) {
                    return std::unexpected{ JsonError{ JsonErrorCode::UnexpectedEnd, this->mPos } };
                }
                const auto value = this->parseValue(0);
                if (!value) {
                    return std::unexpected{ this->mError };
                }
                if (!this->skipTrivia()) {
                    return std::unexpected{ this->mError };
                }
                if (!this->atEnd()) {
                    return std::unexpected{ JsonError{ JsonErrorCode::TrailingContent, this->mPos } };
                }
                return *value;
            }

        private:
            [[nodiscard]] std::string_view view() const {
                return { this->mText + this->mPos, this->mSize - this->mPos };
            }

            [[nodiscard]] bool atEnd() const {
                return this->mPos >= this->mSize;
            }

            std::nullopt_t fail(const JsonErrorCode code) {
                this->mError = JsonError{ code, this->mPos };
                return std::nullopt;
            }

            [[nodiscard]] bool skipTrivia() {
                while (!this->atEnd()) {
                    const char c = this->mText[this->mPos];
                    if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                        ++this->mPos;
                    } else if (this->view().starts_with(LineCommentOpen)) {
                        const auto end = this->view().find('\n');
                        this->mPos = end == std::string_view::npos ? this->mSize : this->mPos + end;
                    } else if (this->view().starts_with(BlockCommentOpen)) {
                        const auto end = this->view().find(BlockCommentClose, BlockCommentOpen.size());
                        if (end == std::string_view::npos) {
                            this->mError = JsonError{ JsonErrorCode::UnterminatedComment, this->mPos };
                            return false;
                        }
                        this->mPos += end + BlockCommentClose.size();
                    } else {
                        break;
                    }
                }
                return true;
            }

            [[nodiscard]] std::uint32_t addNode(const LenientStorage::Node& node) {
                this->mStorage.mNodes.push_back(node);
                return static_cast<std::uint32_t>(this->mStorage.mNodes.size() - 1);
            }

            [[nodiscard]] std::optional<LenientValue> parseValue(const std::size_t depth) {
                if (this->atEnd()) {
                    return this->fail(JsonErrorCode::UnexpectedEnd);
                }
                const char c = this->mText[this->mPos];
                if (c == '{') {
                    return this->parseObject(depth);
                }
                if (c == '[') {
                    return this->parseArray(depth);
                }
                if (c == '"') {
                    std::string_view text{};
                    if (!this->parseString(text)) {
                        return std::nullopt;
                    }
                    LenientStorage::Node node{};
                    node.mKind = JsonKind::String;
                    node.mString = text;
                    return this->mStorage.handle(this->addNode(node));
                }
                if (c == '-' || isDigit(c)) {
                    return this->parseNumber();
                }
                return this->parseLiteral();
            }

            [[nodiscard]] std::optional<LenientValue> parseLiteral() {
                LenientStorage::Node node{};
                std::size_t length{};
                if (this->view().starts_with(TrueText)) {
                    node.mKind = JsonKind::Bool;
                    node.mBool = true;
                    length = TrueText.size();
                } else if (this->view().starts_with(FalseText)) {
                    node.mKind = JsonKind::Bool;
                    length = FalseText.size();
                } else if (this->view().starts_with(NullText)) {
                    node.mKind = JsonKind::Null;
                    length = NullText.size();
                } else {
                    return this->fail(JsonErrorCode::UnexpectedToken);
                }
                const auto after = this->mPos + length;
                if (after < this->mSize && isWordChar(this->mText[after])) {
                    return this->fail(JsonErrorCode::UnexpectedToken);
                }
                this->mPos = after;
                return this->mStorage.handle(this->addNode(node));
            }

            [[nodiscard]] std::optional<LenientValue> parseNumber() {
                const auto start = this->mPos;
                auto cursor = start;
                const auto digits = [this, &cursor]() {
                    const auto first = cursor;
                    while (cursor < this->mSize && isDigit(this->mText[cursor])) {
                        ++cursor;
                    }
                    return cursor > first;
                };
                if (this->mText[cursor] == '-') {
                    ++cursor;
                }
                if (!digits()) {
                    this->mPos = cursor;
                    return this->fail(JsonErrorCode::BadNumber);
                }
                bool integral = true;
                if (cursor < this->mSize && this->mText[cursor] == '.') {
                    integral = false;
                    ++cursor;
                    if (!digits()) {
                        this->mPos = cursor;
                        return this->fail(JsonErrorCode::BadNumber);
                    }
                }
                if (cursor < this->mSize && (this->mText[cursor] == 'e' || this->mText[cursor] == 'E')) {
                    integral = false;
                    ++cursor;
                    if (cursor < this->mSize && (this->mText[cursor] == '+' || this->mText[cursor] == '-')) {
                        ++cursor;
                    }
                    if (!digits()) {
                        this->mPos = cursor;
                        return this->fail(JsonErrorCode::BadNumber);
                    }
                }
                const char* first = this->mText + start;
                const char* last = this->mText + cursor;
                LenientStorage::Node node{};
                node.mKind = JsonKind::Number;
                const auto parsed = std::from_chars(first, last, node.mNumber);
                if (parsed.ec != std::errc{}) {
                    this->mPos = start;
                    return this->fail(JsonErrorCode::BadNumber);
                }
                if (integral) {
                    node.mHasInteger = std::from_chars(first, last, node.mInteger).ec == std::errc{};
                }
                this->mPos = cursor;
                return this->mStorage.handle(this->addNode(node));
            }

            [[nodiscard]] std::optional<std::uint32_t> readHex4(const std::size_t at) const {
                if (at + HexDigitCount > this->mSize) {
                    return std::nullopt;
                }
                std::uint32_t value{};
                for (unsigned index{}; index < HexDigitCount; ++index) {
                    const int digit = hexDigitValue(this->mText[at + index]);
                    if (digit < 0) {
                        return std::nullopt;
                    }
                    value = (value << HexDigitBits) | static_cast<std::uint32_t>(digit);
                }
                return value;
            }

            [[nodiscard]] bool parseString(std::string_view& out) {
                ++this->mPos;
                const auto start = this->mPos;
                auto read = start;
                auto write = start;
                while (true) {
                    if (read >= this->mSize) {
                        this->mPos = read;
                        this->fail(JsonErrorCode::BadString);
                        return false;
                    }
                    const char c = this->mText[read];
                    if (c == '"') {
                        break;
                    }
                    if (c != '\\') {
                        this->mText[write++] = c;
                        ++read;
                        continue;
                    }
                    if (read + 1 >= this->mSize) {
                        this->mPos = read;
                        this->fail(JsonErrorCode::BadString);
                        return false;
                    }
                    const char escape = this->mText[read + 1];
                    read += EscapePrefixLength;
                    switch (escape) {
                    case '"':
                    case '\\':
                    case '/':
                        this->mText[write++] = escape;
                        break;
                    case 'b':
                        this->mText[write++] = '\b';
                        break;
                    case 'f':
                        this->mText[write++] = '\f';
                        break;
                    case 'n':
                        this->mText[write++] = '\n';
                        break;
                    case 'r':
                        this->mText[write++] = '\r';
                        break;
                    case 't':
                        this->mText[write++] = '\t';
                        break;
                    case 'u': {
                        auto code = this->readHex4(read);
                        if (!code) {
                            this->mPos = read - EscapePrefixLength;
                            this->fail(JsonErrorCode::BadEscape);
                            return false;
                        }
                        read += HexDigitCount;
                        if (*code >= HighSurrogateFirst && *code <= HighSurrogateLast) {
                            const bool paired =
                                read + EscapePrefixLength <= this->mSize && this->mText[read] == '\\' && this->mText[read + 1] == 'u';
                            const auto low = paired ? this->readHex4(read + EscapePrefixLength) : std::nullopt;
                            if (low && *low >= LowSurrogateFirst && *low <= LowSurrogateLast) {
                                code = SurrogateBase + ((*code - HighSurrogateFirst) << SurrogatePayloadBits) + (*low - LowSurrogateFirst);
                                read += UnicodeEscapeLength;
                            } else {
                                code = ReplacementCodePoint;
                            }
                        } else if (*code >= LowSurrogateFirst && *code <= LowSurrogateLast) {
                            code = ReplacementCodePoint;
                        }
                        write += writeUtf8(this->mText + write, *code);
                        break;
                    }
                    default:
                        this->mPos = read - EscapePrefixLength;
                        this->fail(JsonErrorCode::BadEscape);
                        return false;
                    }
                }
                out = { this->mText + start, write - start };
                this->mPos = read + 1;
                return true;
            }

            [[nodiscard]] std::optional<LenientValue> parseArray(const std::size_t depth) {
                if (depth >= MaxJsonDepth) {
                    return this->fail(JsonErrorCode::TooDeep);
                }
                ++this->mPos;
                std::vector<LenientValue> items{};
                while (true) {
                    if (!this->skipTrivia()) {
                        return std::nullopt;
                    }
                    if (this->atEnd()) {
                        return this->fail(JsonErrorCode::UnexpectedEnd);
                    }
                    if (this->mText[this->mPos] == ']') {
                        ++this->mPos;
                        break;
                    }
                    const auto item = this->parseValue(depth + 1);
                    if (!item) {
                        return std::nullopt;
                    }
                    items.push_back(*item);
                    if (!this->skipTrivia()) {
                        return std::nullopt;
                    }
                    if (this->atEnd()) {
                        return this->fail(JsonErrorCode::UnexpectedEnd);
                    }
                    const char c = this->mText[this->mPos];
                    if (c == ',') {
                        ++this->mPos;
                    } else if (c != ']') {
                        return this->fail(JsonErrorCode::UnexpectedToken);
                    }
                }
                LenientStorage::Node node{};
                node.mKind = JsonKind::Array;
                node.mFirst = static_cast<std::uint32_t>(this->mStorage.mElements.size());
                node.mCount = static_cast<std::uint32_t>(items.size());
                this->mStorage.mElements.insert(this->mStorage.mElements.end(), items.begin(), items.end());
                return this->mStorage.handle(this->addNode(node));
            }

            [[nodiscard]] std::optional<LenientValue> parseObject(const std::size_t depth) {
                if (depth >= MaxJsonDepth) {
                    return this->fail(JsonErrorCode::TooDeep);
                }
                ++this->mPos;
                std::vector<LenientMember> members{};
                while (true) {
                    if (!this->skipTrivia()) {
                        return std::nullopt;
                    }
                    if (this->atEnd()) {
                        return this->fail(JsonErrorCode::UnexpectedEnd);
                    }
                    if (this->mText[this->mPos] == '}') {
                        ++this->mPos;
                        break;
                    }
                    if (this->mText[this->mPos] != '"') {
                        return this->fail(JsonErrorCode::UnexpectedToken);
                    }
                    std::string_view key{};
                    if (!this->parseString(key)) {
                        return std::nullopt;
                    }
                    if (!this->skipTrivia()) {
                        return std::nullopt;
                    }
                    if (this->atEnd()) {
                        return this->fail(JsonErrorCode::UnexpectedEnd);
                    }
                    if (this->mText[this->mPos] != ':') {
                        return this->fail(JsonErrorCode::UnexpectedToken);
                    }
                    ++this->mPos;
                    if (!this->skipTrivia()) {
                        return std::nullopt;
                    }
                    const auto value = this->parseValue(depth + 1);
                    if (!value) {
                        return std::nullopt;
                    }
                    members.push_back(LenientMember{ key, fnv1a32Hash(key), *value });
                    if (!this->skipTrivia()) {
                        return std::nullopt;
                    }
                    if (this->atEnd()) {
                        return this->fail(JsonErrorCode::UnexpectedEnd);
                    }
                    const char c = this->mText[this->mPos];
                    if (c == ',') {
                        ++this->mPos;
                    } else if (c != '}') {
                        return this->fail(JsonErrorCode::UnexpectedToken);
                    }
                }
                LenientStorage::Node node{};
                node.mKind = JsonKind::Object;
                node.mFirst = static_cast<std::uint32_t>(this->mStorage.mMembers.size());
                node.mCount = static_cast<std::uint32_t>(members.size());
                this->mStorage.mMembers.insert(this->mStorage.mMembers.end(), members.begin(), members.end());
                return this->mStorage.handle(this->addNode(node));
            }

            LenientStorage& mStorage;
            char* mText{};
            std::size_t mSize{};
            std::size_t mPos{};
            JsonError mError{};
        };
    } // namespace

    std::string_view describeJsonError(const JsonErrorCode code) noexcept {
        switch (code) {
        case JsonErrorCode::UnexpectedEnd:
            return "unexpected end of input";
        case JsonErrorCode::UnexpectedToken:
            return "unexpected token";
        case JsonErrorCode::BadNumber:
            return "malformed number";
        case JsonErrorCode::BadString:
            return "unterminated string";
        case JsonErrorCode::BadEscape:
            return "bad escape sequence";
        case JsonErrorCode::UnterminatedComment:
            return "unterminated comment";
        case JsonErrorCode::TooDeep:
            return "nesting too deep";
        case JsonErrorCode::TrailingContent:
            return "content after the root value";
        case JsonErrorCode::TooLarge:
            return "input is over the size cap";
        }
        return "unknown";
    }

    JsonKind LenientValue::kind() const noexcept {
        return this->mStorage ? this->mStorage->node(*this).mKind : JsonKind::Null;
    }

    std::optional<bool> LenientValue::asBool() const noexcept {
        if (this->kind() != JsonKind::Bool) {
            return std::nullopt;
        }
        return this->mStorage->node(*this).mBool;
    }

    std::optional<double> LenientValue::asNumber() const noexcept {
        if (this->kind() != JsonKind::Number) {
            return std::nullopt;
        }
        return this->mStorage->node(*this).mNumber;
    }

    std::optional<std::int64_t> LenientValue::asInteger() const noexcept {
        if (this->kind() != JsonKind::Number || !this->mStorage->node(*this).mHasInteger) {
            return std::nullopt;
        }
        return this->mStorage->node(*this).mInteger;
    }

    std::optional<std::string_view> LenientValue::asString() const noexcept {
        if (this->kind() != JsonKind::String) {
            return std::nullopt;
        }
        return this->mStorage->node(*this).mString;
    }

    std::size_t LenientValue::size() const noexcept {
        const auto kind = this->kind();
        return kind == JsonKind::Array || kind == JsonKind::Object ? this->mStorage->node(*this).mCount : 0;
    }

    std::span<const LenientValue> LenientValue::elements() const noexcept {
        if (this->kind() != JsonKind::Array) {
            return {};
        }
        const auto& node = this->mStorage->node(*this);
        return std::span<const LenientValue>{ this->mStorage->mElements }.subspan(node.mFirst, node.mCount);
    }

    std::span<const LenientMember> LenientValue::members() const noexcept {
        if (this->kind() != JsonKind::Object) {
            return {};
        }
        const auto& node = this->mStorage->node(*this);
        return std::span<const LenientMember>{ this->mStorage->mMembers }.subspan(node.mFirst, node.mCount);
    }

    LenientValue LenientValue::at(const std::size_t index) const noexcept {
        const auto items = this->elements();
        return index < items.size() ? items[index] : LenientValue{};
    }

    std::vector<LenientMember> LenientValue::lastMembers() const {
        const auto fields = this->members();
        std::vector<LenientMember> kept{};
        kept.reserve(fields.size());
        std::unordered_set<std::string_view> seen{};
        seen.reserve(fields.size());
        for (auto it = fields.rbegin(); it != fields.rend(); ++it) {
            if (seen.insert(it->mKey).second) {
                kept.push_back(*it);
            }
        }
        std::ranges::reverse(kept);
        return kept;
    }

    LenientValue LenientValue::get(const std::string_view key) const noexcept {
        const auto keyHash = fnv1a32Hash(key);
        const auto fields = this->members();
        for (auto it = fields.rbegin(); it != fields.rend(); ++it) {
            if (it->mHash == keyHash && it->mKey == key) {
                return it->mValue;
            }
        }
        return {};
    }

    bool LenientValue::contains(const std::string_view key) const noexcept {
        return this->get(key).exists();
    }

    LenientJson::LenientJson(std::unique_ptr<const LenientStorage> storage) noexcept : mStorage{ std::move(storage) } {
    }

    LenientJson::LenientJson(LenientJson&&) noexcept = default;
    LenientJson& LenientJson::operator=(LenientJson&&) noexcept = default;
    LenientJson::~LenientJson() = default;

    std::expected<LenientJson, JsonError> LenientJson::parse(const std::string_view source) {
        if (source.size() > MaxLenientJsonBytes) {
            return std::unexpected{
                JsonError{ JsonErrorCode::TooLarge, MaxLenientJsonBytes }
            };
        }
        auto storage = std::make_unique<LenientStorage>();
        storage->mText.assign(source.begin(), source.end());
        const auto root = Parser{ *storage }.run();
        if (!root) {
            return std::unexpected{ root.error() };
        }
        storage->mRoot = *root;
        return LenientJson{ std::move(storage) };
    }

    LenientValue LenientJson::root() const noexcept {
        return this->mStorage->mRoot;
    }
} // namespace perlin::ui::engine
