#pragma once
// Legacy data bridge between Perlin's screens and the JSON UI engine.
//
// The engine's controllers answer binding lookups by 32-bit FNV-1a hash of the
// authored spelling and know nothing about Perlin's data providers. These
// helpers bridge the two: they recover the binding spellings from the parsed
// content so hashes can be resolved back to names, and they adapt the old
// `perlin::ui::UiData` interface (HudData, ScreenData) onto `EngineData`.

#include "client/ui/engine/UiTypes.hpp"
#include "client/ui/engine/content/UiContent.hpp"
#include "client/ui/engine_host/EngineHost.hpp"
#include "client/ui/engine_host/NameTable.hpp"
#include "util/JsonValue.hpp"

#include <array>
#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace perlin::ui {
    class UiData;
} // namespace perlin::ui

namespace perlin::ui::engine_host {

    // Limits for the corpus sweep. Strings longer than the byte cap are skipped
    // instead of truncated: a shortened spelling hashes to a value no controller
    // ever asks for, so keeping it would only waste entries.
    struct ContentStringLimits {
        std::size_t mMaxStrings{ 200000 };
        std::size_t mMaxStringBytes{ 512 };
        std::size_t mMaxTotalBytes{ 16U << 20 };
        std::size_t mMaxDepth{ 64 };
    };

    // Walks every parsed document of the corpus and collects every object key and
    // every string value, deduplicated in traversal order: the document paths in
    // std::map order, then source order inside each document. The sweep stops at
    // the first limit it hits, so the result is deterministic for a given corpus.
    [[nodiscard]] std::vector<std::string>
    collectContentStrings(const engine::content::UiDocumentSet& documents, const ContentStringLimits& limits = {});

    // NameTable for controllers that answer bindings out of this corpus. Every
    // collected string is registered with `addField`, so a field authored as
    // `#foo` is also reachable as `foo` and vice versa.
    [[nodiscard]] NameTable buildNameTableFromContent(
        const engine::content::UiDocumentSet& documents, const ContentStringLimits& limits = {}
    );

    // json::Value to engine::UiValue. Numbers keep their integer form when they
    // are integral and exactly representable so ids and counts format without a
    // fractional part; arrays, objects and nulls become their JSON text (an empty
    // string for null). The engine parses JSON text back where it needs the
    // structure, which is the same encoding the old ScreenData::Signature used.
    [[nodiscard]] engine::UiValue toEngineValue(const json::Value& value);

    // EngineData over a legacy provider. The provider is borrowed: it must outlive
    // the adapter. `alive()` keeps the EngineData default (always true) because
    // UiData has no liveness signal; a caller that owns the provider and needs
    // liveness implements EngineData itself, forwarding to the same helpers.
    class LegacyData final : public EngineData {
    public:
        LegacyData(const perlin::ui::UiData& data, NameTable names);

        [[nodiscard]] bool global(std::string_view name, engine::UiValue& out) const override;
        [[nodiscard]] int collectionSize(std::string_view collection) const override;
        [[nodiscard]] bool collectionValue(
            std::string_view collection, int index, std::string_view binding, engine::UiValue& out
        ) const override;
        [[nodiscard]] std::vector<FactoryRow> factory(std::string_view name) const override;

        [[nodiscard]] const perlin::ui::UiData& provider() const {
            return mData;
        }

    private:
        const perlin::ui::UiData& mData;
    };

    // Globals the engine wants as two-scalar sizes instead of plain fields.
    inline constexpr std::array<std::string_view, 4> SafeZoneSizeNames{ "$left_horizontal_safezone_size",
                                                                        "$right_horizontal_safezone_size",
                                                                        "$top_vertical_safezone_size",
                                                                        "$bottom_vertical_safezone_size" };

    // Builds the immutable globals snapshot a screen runtime publishes. Every
    // collected string that starts with '$' is asked of the provider, and every
    // answer is copied into mValues in traversal order, bounded by MaxGlobalValues.
    // Empty string answers are skipped so authored defaults keep showing through
    // instead of blanking a field. The four safe-zone names additionally fill
    // mSizes when the provider answers them as a JSON array of two scalars.
    [[nodiscard]] std::shared_ptr<engine::UiGlobalVariables> buildGlobalsFromContent(
        const perlin::ui::UiData& data, const NameTable& names, const engine::content::UiDocumentSet& documents
    );
} // namespace perlin::ui::engine_host
