#include "client/ui/engine/json/input/SlotCapture.hpp"
#include "client/ui/engine/UiTypes.hpp"
#include "client/ui/engine/json/bindings/IScreenLogic.hpp"
#include "client/ui/engine/json/controls/ControlComponents.hpp"
#include "client/ui/engine/json/controls/ControlTree.hpp"
#include "client/ui/engine/json/defs/DefValue.hpp"
#include "client/ui/engine/json/input/ButtonMappings.hpp"
#include "client/ui/engine/util/FnvHash.hpp"
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
namespace perlin::ui::engine::json {
    namespace {
        ControlIndex collectionRow(const ControlTree& tree, ControlIndex hit) {
            for (auto row = hit; tree.alive(row); row = tree.node(row).mParent) {
                const auto& n = tree.node(row);
                if (n.mCollectionIndex >= 0 && !n.mCollectionName.empty()) return row;
            }
            return NoControl;
        }
        std::uint64_t addressVersion(const ControlTree& tree, ControlIndex row) {
            std::uint64_t version{};
            bool name{ true }, index{ true };
            while (tree.alive(row) && (name || index)) {
                const auto& node = tree.node(row);
                const auto revision = [&](std::string_view field) {
                    const auto it = node.mValueVersions.find(field);
                    return it == node.mValueVersions.end() ? std::uint64_t{} : it->second;
                };
                if (name) version += revision("collection_name");
                if (index) version += revision("collection_index");
                name &= node.mInheritsCollectionName;
                index &= node.mInheritsCollectionIndex;
                row = node.mParent;
            }
            return version;
        }
        template <class Store>
        void visitFields(const ControlTree& tree, ControlIndex row, ControlIndex hit, std::string_view prefix, Store&& store) {
            for (auto control : { row, hit }) {
                for (const auto& [key, value] : tree.node(control).mBag)
                    if (value.scalar() && !SlotCapture::reservedField(key, fnv1a32Hash(key)))
                        store(fnv1a32Hash(std::string(prefix) + key), value);
                if (row == hit) break;
            }
        }
    } // namespace
    bool SlotCapture::reservedField(std::string_view name, std::uint32_t hash) {
        return hash == fnv1a32Hash("#slot_release") || hash == fnv1a32Hash("#destination_collection")
               || hash == fnv1a32Hash("#destination_index") || hash == fnv1a32Hash("#destination_control")
               || name.starts_with("#destination_bag.") || name.starts_with("#press_bag.");
    }
    std::optional<SlotCapture> SlotCapture::press(const ControlTree& tree, ControlIndex hit) {
        const auto row = collectionRow(tree, hit);
        if (row == NoControl) return {};
        const auto& node = tree.node(row);
        SlotCapture result{ row, node.mIdentity, node.mCollectionIndex, node.mCollectionName, addressVersion(tree, row) };
        visitFields(tree, row, hit, "#press_bag.", [&](std::uint32_t key, const DefValue& value) {
            result.mPressFields[key] = value;
        });
        return result;
    }
    std::optional<PropertyBag> SlotCapture::release(const ControlTree& tree, ControlIndex source, ControlIndex hit) const {
        if (!tree.alive(this->mRow) || collectionRow(tree, source) != this->mRow) return {};
        const auto& row = tree.node(this->mRow);
        if (addressVersion(tree, this->mRow) != this->mAddressVersion || row.mIdentity != this->mIdentity
            || row.mCollectionName != this->mCollection || row.mCollectionIndex != this->mIndex)
            return {};
        const auto dest = collectionRow(tree, hit);
        if (dest == NoControl && tree.alive(hit) && hit != tree.root()) return {};
        auto bag = inputBag(tree, source);
        bag.mCollectionIndex = row.mCollectionIndex;
        bag.mCollectionName = row.mCollectionName;
        if (source != this->mRow) {
            auto inherited = inputBag(tree, this->mRow);
            bag.mValues.merge(inherited.mValues);
        }
        for (const auto& [key, value] : this->mPressFields)
            bag.mValues[key] = *value.scalar();
        if (dest != NoControl)
            visitFields(tree, dest, hit, "#destination_bag.", [&](std::uint32_t key, const DefValue& value) {
                bag.mValues[key] = *value.scalar();
            });
        bag.mValues[fnv1a32Hash("#slot_release")] = true;
        bag.mValues[fnv1a32Hash("#destination_collection")] = dest == NoControl ? std::string{} : tree.node(dest).mCollectionName;
        bag.mValues[fnv1a32Hash("#destination_index")] =
            static_cast<std::int64_t>(dest == NoControl ? -1 : tree.node(dest).mCollectionIndex);
        bag.mValues[fnv1a32Hash("#destination_control")] = dest == NoControl ? std::string{} : tree.node(hit).mName;
        return bag;
    }
} // namespace perlin::ui::engine::json
