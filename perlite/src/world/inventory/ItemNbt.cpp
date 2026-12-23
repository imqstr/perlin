#include "world/inventory/ItemNbt.hpp"

#include "world/level/block/BlockCatalog.hpp"
#include "world/container/ContainerKind.hpp"
#include "world/level/storage/WorldStorage.hpp"

#include <algorithm>

namespace perlin::server {
    nbt::Value ItemTag(const ItemStack& stack) {
        nbt::Value tag = nbt::Value::Make(nbt::Compound);
        if (!stack.extraNbt.empty()) {
            nbt::Value original;
            if (nbt::Read(stack.extraNbt, nbt::Encoding::LittleEndian, original) &&
                original.type == nbt::Compound)
                tag = std::move(original);
        }
        if (stack.damage > 0)
            tag.SetInt("Damage", stack.damage);
        if (!stack.name.empty()) {
            nbt::Value display = nbt::Value::Make(nbt::Compound);
            if (auto* old = tag.Find("display"); old && old->type == nbt::Compound)
                display = *old;
            display.SetString("Name", stack.name);
            tag.Set("display", std::move(display));
        }
        if (stack.repairCost > 0)
            tag.SetInt("RepairCost", stack.repairCost);
        if (!stack.patterns.empty()) {
            nbt::Value list = nbt::Value::Make(nbt::List);
            list.listType = nbt::Compound;
            for (const auto& [code, color] : stack.patterns) {
                nbt::Value e = nbt::Value::Make(nbt::Compound);
                e.SetString("Pattern", code);
                e.SetInt("Color", color);
                list.list.push_back(std::move(e));
            }
            tag.Set("Patterns", std::move(list));
        }
        if (!stack.trimPattern.empty()) {
            nbt::Value trim = nbt::Value::Make(nbt::Compound);
            trim.SetString("Material", stack.trimMaterial);
            trim.SetString("Pattern", stack.trimPattern);
            tag.Set("Trim", std::move(trim));
        }
        if (!stack.enchants.empty()) {
            nbt::Value ench = nbt::Value::Make(nbt::List);
            ench.listType = nbt::Compound;
            for (const auto& [id, level] : stack.enchants) {
                nbt::Value e = nbt::Value::Make(nbt::Compound);
                e.SetShort("id", id);
                e.SetShort("lvl", level);
                ench.list.push_back(std::move(e));
            }
            tag.Set("ench", std::move(ench));
        }
        return tag;
    }

    nbt::Value ItemToNbt(const ItemStack& stack, int slot) {
        nbt::Value item = nbt::Value::Make(nbt::Compound);
        const CatalogItem* catalog = BlockCatalog::Instance().ItemById(stack.networkId);
        item.SetString("Name", catalog ? catalog->name : std::string());
        if (catalog && container::ShulkerName(catalog->name) && catalog->block) {
            auto block = nbt::Value::Make(nbt::Compound);
            block.SetString("name", catalog->name);
            block.Set("states", nbt::Value::Make(nbt::Compound));
            block.SetInt("version", WorldStorage::kBlockStateVersion);
            item.Set("Block", std::move(block));
        }
        item.SetByte("Count", static_cast<int8_t>(std::min<int>(stack.count, 127)));
        // Bedrock saves auxiliary data in the root's Damage and durability in tag.Damage.
        item.SetShort("Damage", static_cast<int16_t>(stack.meta));
        item.SetByte("Slot", static_cast<int8_t>(slot));
        item.SetByte("WasPickedUp", 0);
        auto tag = ItemTag(stack);
        if (!tag.compound.empty())
            item.Set("tag", std::move(tag));
        return item;
    }

    bool ItemFromNbt(const nbt::Value& tag, PlayerInventory* stackIds, ItemStack& out) {
        std::string name = tag.String("Name");
        if (!name.empty() && !name.contains(':'))
            name = "minecraft:" + name;
        const CatalogItem* catalog = BlockCatalog::Instance().ItemByName(name);
        const int count = static_cast<int>(tag.Int("Count", 0));
        if (!catalog || count <= 0)
            return false;
        out = ItemStack{};
        out.networkId = catalog->networkId;
        out.count = static_cast<uint16_t>(std::min(count, MaxStack(catalog->networkId)));
        out.stackId = stackIds ? stackIds->NewStackId() : 0;
        const bool durable = MaxDurability(out.networkId) > 0;
        const auto* oldMeta = tag.Find("Meta");
        const auto rootDamage = static_cast<uint16_t>(tag.Int("Damage", 0));
        // Read both Bedrock's layout and Perlite's historical root-Damage/Meta layout.
        out.meta = oldMeta ? static_cast<uint16_t>(oldMeta->integer) : (durable ? 0 : rootDamage);
        out.damage = durable ? rootDamage : 0;
        if (const nbt::Value* extra = tag.Find("tag"); extra && extra->type == nbt::Compound) {
            if (durable && extra->Find("Damage")) {
                out.damage = static_cast<uint16_t>(std::clamp<int64_t>(extra->Int("Damage"), 0, 65535));
                if (!oldMeta)
                    out.meta = rootDamage;
            }
            if (const nbt::Value* ench = extra->Find("ench"))
                for (const nbt::Value& e : ench->list)
                    out.enchants.emplace_back(static_cast<int16_t>(e.Int("id")),
                                              static_cast<int16_t>(e.Int("lvl")));
            if (const nbt::Value* display = extra->Find("display"))
                out.name = display->String("Name");
            out.repairCost = static_cast<int32_t>(extra->Int("RepairCost", 0));
            if (const nbt::Value* patterns = extra->Find("Patterns"))
                for (const nbt::Value& e : patterns->list)
                    out.patterns.emplace_back(e.String("Pattern"), static_cast<int32_t>(e.Int("Color")));
            if (const nbt::Value* trim = extra->Find("Trim")) {
                out.trimMaterial = trim->String("Material");
                out.trimPattern = trim->String("Pattern");
            }
            nbt::Value residual = *extra;
            std::erase_if(residual.compound, [](const nbt::Value::Entry& e) {
                return e.first == "Damage" || e.first == "ench" || e.first == "RepairCost" ||
                       e.first == "Patterns" || e.first == "Trim";
            });
            if (auto* display = residual.Find("display"); display && display->type == nbt::Compound) {
                std::erase_if(display->compound, [](const nbt::Value::Entry& e) {
                    return e.first == "Name";
                });
                if (display->compound.empty())
                    std::erase_if(residual.compound, [](const nbt::Value::Entry& e) {
                        return e.first == "display";
                    });
            }
            if (!residual.compound.empty())
                nbt::Write(residual, nbt::Encoding::LittleEndian, out.extraNbt);
        }
        return true;
    }

    nbt::Value ItemListToNbt(std::span<const ItemStack> items) {
        nbt::Value list = nbt::Value::Make(nbt::List);
        list.listType = nbt::Compound;
        for (size_t i = 0; i < items.size(); i++)
            if (!items[i].Empty())
                list.list.push_back(ItemToNbt(items[i], static_cast<int>(i)));
        return list;
    }

    void ItemListFromNbt(const nbt::Value* list, PlayerInventory* stackIds, std::span<ItemStack> slots) {
        if (!list)
            return;
        for (const nbt::Value& tag : list->list) {
            const int slot = static_cast<int>(tag.Int("Slot", -1));
            ItemStack stack;
            if (slot >= 0 && static_cast<size_t>(slot) < slots.size() && ItemFromNbt(tag, stackIds, stack))
                slots[static_cast<size_t>(slot)] = std::move(stack);
        }
    }
}
