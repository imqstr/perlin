#pragma once
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace perlin::nbt {

    enum Tag : uint8_t {
        End = 0,
        Byte = 1,
        Short = 2,
        Int = 3,
        Long = 4,
        Float = 5,
        Double = 6,
        ByteArray = 7,
        String = 8,
        List = 9,
        Compound = 10,
        IntArray = 11,
        LongArray = 12
    };

    // Packets carry variable-length numbers; files and item data carry little-endian ones.
    enum class Encoding { Network, LittleEndian };

    struct Value {
        Tag type = End;
        Tag listType = End;
        int64_t integer = 0;
        double real = 0;
        std::string text;
        std::vector<uint8_t> bytes;
        std::vector<int64_t> numbers;
        std::vector<Value> list;
        struct Entry;
        std::vector<Entry> compound;

        Value();
        Value(const Value&);
        Value(Value&&) noexcept;
        Value& operator=(const Value&);
        Value& operator=(Value&&) noexcept;
        ~Value();

        const Value* Find(std::string_view key) const;
        Value* Find(std::string_view key);
        int64_t Int(std::string_view key, int64_t fallback = 0) const;
        double Real(std::string_view key, double fallback = 0) const;
        std::string String(std::string_view key, std::string_view fallback = {}) const;

        static Value Make(Tag type);
        Value& Set(std::string_view key, Value v);
        Value& SetInt(std::string_view key, int32_t v);
        Value& SetLong(std::string_view key, int64_t v);
        Value& SetByte(std::string_view key, int8_t v);
        Value& SetShort(std::string_view key, int16_t v);
        Value& SetFloat(std::string_view key, float v);
        Value& SetString(std::string_view key, std::string_view v);
    };

    struct Value::Entry {
        std::string first;
        Value second;
    };

    inline Value::Value() = default;
    inline Value::Value(const Value&) = default;
    inline Value::Value(Value&&) noexcept = default;
    inline Value& Value::operator=(const Value&) = default;
    inline Value& Value::operator=(Value&&) noexcept = default;
    inline Value::~Value() = default;

    inline Value Value::Make(Tag type) {
        Value v;
        v.type = type;
        return v;
    }

    bool Read(std::span<const uint8_t> data, Encoding encoding, Value& root, std::string* rootName = nullptr,
              size_t* consumed = nullptr);
    void Write(const Value& root, Encoding encoding, std::vector<uint8_t>& out,
               std::string_view rootName = {});

    // Writes tags one after the other, for data that needs no tree.
    class Writer {
    public:
        explicit Writer(Encoding encoding = Encoding::Network) : encoding(encoding) {}

        void BeginRoot(std::string_view name = {}) {
            Header(Compound, name);
        }
        void BeginCompound(std::string_view name) {
            Header(Compound, name);
        }
        void EndCompound() {
            out.push_back(End);
        }
        void BeginList(std::string_view name, Tag element, int32_t count) {
            Header(List, name);
            out.push_back(element);
            ElementInt(count);
        }

        void PutByte(std::string_view name, int8_t v) {
            Header(Byte, name);
            out.push_back(static_cast<uint8_t>(v));
        }
        void PutShort(std::string_view name, int16_t v);
        void PutInt(std::string_view name, int32_t v) {
            Header(Int, name);
            ElementInt(v);
        }
        void PutLong(std::string_view name, int64_t v);
        void PutFloat(std::string_view name, float v) {
            Header(Float, name);
            ElementFloat(v);
        }
        void PutDouble(std::string_view name, double v);
        void PutString(std::string_view name, std::string_view v) {
            Header(String, name);
            ElementString(v);
        }

        void ElementInt(int32_t v);
        void ElementString(std::string_view v);
        void ElementFloat(float v);

        std::vector<uint8_t>& Bytes() {
            return out;
        }

    private:
        void Header(Tag type, std::string_view name) {
            out.push_back(type);
            ElementString(name);
        }

        Encoding encoding;
        std::vector<uint8_t> out;
    };
}
