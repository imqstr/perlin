#include "client/ui/engine/json/bindings/FactoryBindings.hpp"
#include "client/ui/engine/json/controls/ControlComponents.hpp"
#include "client/ui/engine/util/FnvHash.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <variant>
#include <vector>
namespace perlin::ui::engine::json {
    namespace {
        std::optional<std::string> readSelector(IScreenLogic& logic, std::string_view collection, std::int32_t index) {
            constexpr std::size_t MaxSelectorBytes{ 1024 };
            const auto hash = fnv1a32Hash("#factory_selector");
            PropertyBag result{ .mCollectionIndex = index, .mCollectionName = std::string(collection) };
            logic.readBinding(
                { hash, index < 0 ? BindingType::CollectionDetails : BindingType::Collection, index, collection }, result
            );
            const auto it = result.mValues.find(hash);
            if (it == result.mValues.end()) return {};
            const auto* selector = std::get_if<std::string>(&it->second);
            if (!selector || selector->size() > MaxSelectorBytes) return {};
            return *selector;
        }
    } // namespace
    void FactoryBindings::update(ControlTree& tree, IScreenLogic& logic) {
        if (!this->mPrepared || this->mGeneration != tree.generation()) {
            this->mOwners.clear();
            std::set<std::uint64_t> identities;
            for (ControlIndex id{}; id < tree.capacity(); ++id) {
                if (!tree.alive(id)) continue;
                const auto& parts = tree.node(id).mComponents;
                if (!parts.test(static_cast<std::size_t>(ComponentKind::Factory))
                    && !parts.test(static_cast<std::size_t>(ComponentKind::Collection))
                    && !parts.test(static_cast<std::size_t>(ComponentKind::Grid)))
                    continue;
                this->mOwners.emplace_back(id, tree.node(id).mIdentity);
                identities.insert(tree.node(id).mIdentity);
            }
            std::erase_if(this->mSelections, [&](const auto& pair) { return !identities.contains(pair.first); });
            this->mPrepared = true;
            this->mGeneration = tree.generation();
        }
        constexpr std::size_t MaxRows{ 32768 };
        std::size_t remaining = MaxRows;
        for (const auto& [id, ownerIdentity] : this->mOwners) {
            if (!logic.alive()) return;
            if (!tree.alive(id) || tree.node(id).mIdentity != ownerIdentity) continue;
            const auto factory = tree.property(id, "factory");
            if (tree.needsFactoryDestination(id)) {
                if (!remaining) break;
                --remaining;
                const auto key = fnv1a32Hash("#factory_use_parent");
                auto context = tree.scalarBag(id);
                context.mValues.erase(key);
                const auto name = factory.get("name");
                const std::string factoryName = name.string() ? *name.string() : tree.node(id).mName;
                logic.readBinding({ key, BindingType::Global, context.mCollectionIndex, factoryName }, context);
                if (!logic.alive()) return;
                const auto found = context.mValues.find(key);
                const auto* flag = found == context.mValues.end() ? nullptr : std::get_if<bool>(&found->second);
                tree.setFactoryDestination(id, flag && *flag ? FactoryDestination::Parent : FactoryDestination::Owner);
            }
            const auto ids = factory.object() ? factory.get("control_ids") : tree.property(id, "control_ids");
            const bool variants = ids.object() && !ids.object()->empty();
            if (!tree.hasRowTemplate(id)) {
                (void)tree.rebuildCollection(id, {});
                continue;
            }
            const auto collection = tree.property(id, "collection_name");
            const auto length = tree.property(id, "collection_length");
            const auto* n = std::get_if<std::int64_t>(length.scalar());
            PropertyBag details;
            if (collection.string() && !collection.string()->empty()) {
                if (length.isNull() && remaining) {
                    --remaining;
                    const auto hash = fnv1a32Hash("#collection_length");
                    details.mCollectionName = *collection.string();
                    logic.readBinding({ hash, BindingType::CollectionDetails, -1, *collection.string() }, details);
                    const auto found = details.mValues.find(hash);
                    if (found != details.mValues.end()) n = std::get_if<std::int64_t>(&found->second);
                }
                if (!n || *n < 0 || static_cast<std::uint64_t>(*n) > remaining) continue;
                const auto count = static_cast<std::size_t>(*n);
                remaining -= count;
                std::vector<CollectionRow> rows(count);
                if (variants) {
                    bool ready = true;
                    for (std::size_t i{}; i < count; ++i) {
                        if (!logic.alive()) return;
                        auto selection = readSelector(logic, *collection.string(), static_cast<std::int32_t>(i));
                        if (!selection || !ids.object()->contains(*selection)) {
                            ready = false;
                            break;
                        }
                        rows[i].mId = std::move(*selection);
                    }
                    if (!ready) continue;
                }
                if (logic.alive()) (void)tree.rebuildCollection(id, rows);
                continue;
            }
            if (!variants || !remaining) continue;
            --remaining;
            auto name = factory.get("name");
            const auto& node = tree.node(id);
            const auto identity = node.mIdentity;
            auto selector =
                readSelector(logic, name.string() ? std::string_view(*name.string()) : std::string_view(node.mName), -1);
            if (!selector || !logic.alive()) continue;
            auto& old = this->mSelections[identity];
            const bool current = tree.alive(old.mChild) && tree.node(old.mChild).mIdentity == old.mIdentity;
            if (!selector->empty() && (!ids.object()->contains(*selector) || (current && old.mValue == *selector))) continue;
            const auto child = selector->empty() ? NoControl : tree.spawn(id, *selector);
            if (child == NoControl && !selector->empty()) continue;
            if (current) (void)tree.remove(old.mChild);
            old = { std::move(*selector), child, child == NoControl ? 0 : tree.node(child).mIdentity };
        }
    }
} // namespace perlin::ui::engine::json
