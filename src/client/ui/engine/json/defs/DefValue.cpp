#include "client/ui/engine/json/defs/DefValue.hpp"
#include <algorithm>
#include <cstdint>
#include <limits>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

namespace perlin::ui::engine::json {
    DefValue::DefValue(UiValue value) : mValue{ std::make_shared<const UiValue>(std::move(value)) } {
        if (const auto* s = this->string()) this->mCost += s->size();
    }
    DefValue::DefValue(Array value) : mValue{ std::make_shared<const Array>(std::move(value)) } {
        for (const auto& child : *this->array()) {
            this->mCost += child.cost();
            this->mDepth = std::max(this->mDepth, 1 + child.depth());
        }
    }
    DefValue::DefValue(Object value) : mValue{ std::make_shared<const Object>(std::move(value)) } {
        for (const auto& [key, child] : *this->object()) {
            this->mCost += key.size() + child.cost();
            this->mDepth = std::max(this->mDepth, 1 + child.depth());
        }
    }
    const UiValue* DefValue::scalar() const {
        auto p = std::get_if<std::shared_ptr<const UiValue>>(&this->mValue);
        return p ? p->get() : nullptr;
    }
    const DefValue::Array* DefValue::array() const {
        const auto p = std::get_if<std::shared_ptr<const Array>>(&this->mValue);
        return p ? p->get() : nullptr;
    }
    const DefValue::Object* DefValue::object() const {
        const auto p = std::get_if<std::shared_ptr<const Object>>(&this->mValue);
        return p ? p->get() : nullptr;
    }
    const std::string* DefValue::string() const {
        return std::get_if<std::string>(this->scalar());
    }
    bool DefValue::isNull() const {
        return std::holds_alternative<std::monostate>(this->mValue);
    }
    DefValue DefValue::get(std::string_view key) const {
        const auto* obj = this->object();
        if (obj) {
            const auto it = obj->find(key);
            if (it != obj->end()) return it->second;
        }
        return {};
    }
    DefValue DefValue::unsignedInteger(std::uint64_t value) {
        DefValue result(
            value <= static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())
                ? UiValue(static_cast<std::int64_t>(value))
                : UiValue(static_cast<double>(value))
        );
        result.mUnsigned = value;
        return result;
    }
    DefValue DefValue::read(LenientValue value) {
        if (auto b = value.asBool()) return DefValue(UiValue(*b));
        if (auto i = value.asInteger()) return DefValue(UiValue(*i));
        if (auto d = value.asNumber()) return DefValue(UiValue(*d));
        if (auto s = value.asString()) return DefValue(UiValue(std::string(*s)));
        if (value.isArray()) {
            Array out;
            out.reserve(value.size());
            for (auto e : value.elements())
                out.emplace_back(DefValue::read(e));
            return DefValue(std::move(out));
        }
        if (value.isObject()) {
            Object out;
            for (auto e : value.lastMembers())
                out.emplace(e.mKey, DefValue::read(e.mValue));
            return DefValue(std::move(out));
        }
        return {};
    }
    bool DefValue::operator==(const DefValue& other) const {
        if (this->mUnsigned || other.mUnsigned) return this->mUnsigned == other.mUnsigned;
        if (this->mValue == other.mValue) return true;
        if (const auto* a = this->array()) return other.array() && *a == *other.array();
        if (const auto* o = this->object()) return other.object() && *o == *other.object();
        if (const auto* s = this->scalar()) return other.scalar() && *s == *other.scalar();
        return other.isNull();
    }
} // namespace perlin::ui::engine::json
