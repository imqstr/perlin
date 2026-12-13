#include "client/ui/engine_host/EngineData.hpp"

#include "client/ui/UiLayout.hpp"

#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <unordered_set>
#include <utility>
#include <variant>

namespace perlin::ui::engine_host {
    namespace {
        // The engine's globals scope has its own cap; this keeps the snapshot well
        // inside it and stops a pathological provider from growing it per frame.
        constexpr std::size_t MaxGlobalValues{ 16384 };

        // 2^63 as a double: every integral double in [-2^63, 2^63) converts to an
        // int64 exactly, which is the check that decides integer vs fractional.
        constexpr double Int64Limit{ 9223372036854775808.0 };

        engine::UiValue numberValue(const double number) {
            if (std::isfinite(number) && std::trunc(number) == number && number >= -Int64Limit && number < Int64Limit)
                return static_cast<std::int64_t>(number);
            return number;
        }

        // Scalars as the engine sees them. Null, arrays and objects are not
        // scalars, which is what tells a two-element safe-zone size apart.
        std::optional<engine::UiValue> scalarValue(const json::Value& value) {
            switch (value.type) {
            case json::Value::Type::Bool:
                return value.boolean;
            case json::Value::Type::Number:
                return numberValue(value.number);
            case json::Value::Type::String:
                return value.string;
            case json::Value::Type::Null:
            case json::Value::Type::Array:
            case json::Value::Type::Object:
                return std::nullopt;
            }
            return std::nullopt;
        }

        std::optional<std::array<engine::UiValue, 2>> sizePair(const json::Value& value) {
            if (!value.IsArray() || value.array.size() != 2) return std::nullopt;
            const auto first = scalarValue(value.array[0]);
            const auto second = scalarValue(value.array[1]);
            if (!first || !second) return std::nullopt;
            return std::array<engine::UiValue, 2>{ *first, *second };
        }

        // Depth-first sweep of one parsed document. Keys and string values share a
        // single insert point so the two ends of a binding (`#hotbar_items`,
        // `#slot_selected`) end up in the same ordered list.
        class StringSweep {
        public:
            explicit StringSweep(const ContentStringLimits& limits) : mLimits{ limits } {
                mSeen.reserve(4096);
                mOut.reserve(4096);
            }

            void visit(const engine::LenientValue& value, std::size_t depth) {
                if (mFull || depth > mLimits.mMaxDepth) return;
                switch (value.kind()) {
                case engine::JsonKind::String:
                    if (const auto text = value.asString()) this->insert(*text);
                    return;
                case engine::JsonKind::Array:
                    for (const auto& element : value.elements()) this->visit(element, depth + 1);
                    return;
                case engine::JsonKind::Object:
                    // members() keeps repeated keys, so both spellings of a field
                    // survive even when the last one wins for evaluation.
                    for (const auto& member : value.members()) {
                        this->insert(member.mKey);
                        this->visit(member.mValue, depth + 1);
                    }
                    return;
                case engine::JsonKind::Null:
                case engine::JsonKind::Bool:
                case engine::JsonKind::Number:
                    return;
                }
            }

            [[nodiscard]] std::vector<std::string> take() {
                return std::move(mOut);
            }

        private:
            void insert(const std::string_view text) {
                if (mFull || text.empty() || text.size() > mLimits.mMaxStringBytes) return;
                if (mOut.size() >= mLimits.mMaxStrings || text.size() > mLimits.mMaxTotalBytes - mBytes) {
                    mFull = true;
                    return;
                }
                const auto [slot, added] = mSeen.insert(std::string(text));
                if (!added) return;
                mBytes += slot->size();
                mOut.push_back(*slot);
            }

            ContentStringLimits mLimits{};
            std::unordered_set<std::string> mSeen{};
            std::vector<std::string> mOut{};
            std::size_t mBytes{};
            bool mFull{};
        };
    } // namespace

    std::vector<std::string>
    collectContentStrings(const engine::content::UiDocumentSet& documents, const ContentStringLimits& limits) {
        StringSweep sweep{ limits };
        for (const auto& entry : documents.mByPath) {
            // Every layer of a path is parsed separately; later layers override
            // earlier ones but their spellings are all worth recovering.
            for (const auto& document : entry.second) sweep.visit(document.mJson.root(), 0);
        }
        return sweep.take();
    }

    NameTable buildNameTableFromContent(
        const engine::content::UiDocumentSet& documents, const ContentStringLimits& limits
    ) {
        NameTable names;
        for (const auto& text : collectContentStrings(documents, limits)) names.addField(text);
        return names;
    }

    engine::UiValue toEngineValue(const json::Value& value) {
        switch (value.type) {
        case json::Value::Type::Bool:
            return value.boolean;
        case json::Value::Type::Number:
            return numberValue(value.number);
        case json::Value::Type::String:
            return value.string;
        case json::Value::Type::Null:
            return std::string{};
        case json::Value::Type::Array:
        case json::Value::Type::Object:
            return value.Dump();
        }
        return std::string{};
    }

    LegacyData::LegacyData(const perlin::ui::UiData& data, NameTable names) : mData{ data } {
        this->mNames = std::move(names);
    }

    bool LegacyData::global(const std::string_view name, engine::UiValue& out) const {
        json::Value value;
        if (!this->mData.Global(std::string(name), value)) return false;
        out = toEngineValue(value);
        return true;
    }

    int LegacyData::collectionSize(const std::string_view collection) const {
        return this->mData.CollectionSize(std::string(collection));
    }

    bool LegacyData::collectionValue(
        const std::string_view collection, const int index, const std::string_view binding, engine::UiValue& out
    ) const {
        json::Value value;
        if (!this->mData.CollectionValue(std::string(collection), index, std::string(binding), value)) return false;
        out = toEngineValue(value);
        return true;
    }

    std::vector<FactoryRow> LegacyData::factory(const std::string_view name) const {
        std::vector<FactoryRow> rows;
        for (const perlin::ui::FactoryItem& item : this->mData.Factory(std::string(name))) {
            FactoryRow row;
            row.mId = item.id;
            row.mCollection = item.collection;
            row.mIndex = item.index;
            row.mIdentity = item.identity;
            row.mAge = item.age;
            row.mVars.reserve(item.vars.size());
            for (const auto& [key, value] : item.vars) row.mVars.emplace(key, toEngineValue(value));
            rows.push_back(std::move(row));
        }
        return rows;
    }

    std::shared_ptr<engine::UiGlobalVariables> buildGlobalsFromContent(
        const perlin::ui::UiData& data, const NameTable& names, const engine::content::UiDocumentSet& documents
    ) {
        auto globals = std::make_shared<engine::UiGlobalVariables>();
        std::unordered_set<std::string> asked;
        const auto consider = [&](const std::string_view name) {
            if (globals->mValues.size() >= MaxGlobalValues) return;
            if (!name.starts_with('$') || name.size() > NameTable::MaxNameBytes) return;
            if (!asked.insert(std::string(name)).second) return;
            json::Value value;
            if (!data.Global(std::string(name), value)) return;
            engine::UiValue converted = toEngineValue(value);
            // An empty text answer means "nothing to say this moment"; leaving the
            // name out lets the authored default show instead of blanking a field.
            if (const auto* text = std::get_if<std::string>(&converted); text && text->empty()) return;
            globals->mValues.emplace(std::string(name), std::move(converted));
        };
        // The corpus supplies the spellings a data-driven screen asks for; the name
        // table adds whatever the host registered beyond it.
        for (const auto& text : collectContentStrings(documents)) consider(text);
        for (const auto& name : names.names()) consider(name);

        for (const std::string_view zone : SafeZoneSizeNames) {
            json::Value value;
            if (!data.Global(std::string(zone), value)) continue;
            const auto pair = sizePair(value);
            // A provider that answers a bare scalar keeps that value in mValues and
            // is left to the engine's normal scalar handling.
            if (!pair) continue;
            globals->mSizes.emplace(std::string(zone), *pair);
        }
        return globals;
    }
} // namespace perlin::ui::engine_host
