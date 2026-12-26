#include "client/systems/multiplayer/CustomBlocks.hpp"

#include "client/systems/multiplayer/NbtJson.hpp"
#include "client/systems/resources/ServerBlocks.hpp"
#include "client/systems/resources/ItemVisualDefinition.hpp"
#include "client/systems/resources/BlockBoxDefinition.hpp"
#include "client/systems/resources/BlockOffsetDefinition.hpp"
#include "world/level/block/BlockPalette.hpp"
#include "world/level/lighting/LightRegistry.hpp"
#include "world/level/chunk/ChunkCodec.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <optional>

namespace perlin {
    namespace {
        int32_t ResolvePersistent(const PersistentBlockState& block) {
            std::string name = block.name;
            if (!name.empty() && !name.contains(':'))
                name = "minecraft:" + name;
            auto& registry = BlockRegistry::Instance();
            return registry.Hash(registry.Intern(name, block.states));
        }

        int ParseLevel(const json::Value* v, const char* key, bool fraction) {
            if (!v)
                return -1;
            const json::Value* n = v;
            if (v->IsObject())
                n = v->Find(key);

            if (!n || !(n->IsNumber() || n->IsBool()))
                return -1;
            double d = n->IsBool() ? (n->BoolOr() ? 1.0 : 0.0) : n->NumberOr(0);
            if (fraction && !n->IsBool() && d <= 1.0)
                d *= 15.0;
            return std::clamp(static_cast<int>(std::lround(d)), 0, 15);
        }

        struct Prop {
            std::string name;
            std::vector<StateValue> values;
        };

        StateValue ToState(const json::Value& v) {
            if (v.IsString())
                return std::string(v.StringOrEmpty());
            if (v.IsBool())
                return v.BoolOr();
            return static_cast<int32_t>(v.NumberOr(0));
        }
    }

    namespace {
        const json::Value* FindKey(const json::Value& node, const std::string& key, int depth = 0) {
            if (depth > 6 || !node.IsObject())
                return nullptr;
            if (const json::Value* hit = node.Find(key))
                return hit;
            for (const auto& [k, v] : node.ObjectOrEmpty())
                if (const json::Value* hit = FindKey(v, key, depth + 1))
                    return hit;
            return nullptr;
        }

        std::optional<bool> HandEquipped(const json::Value& nbt) {
            const auto read = [&nbt](const char* component, const char* field) {
                const json::Value* node = FindKey(nbt, component);
                return node && node->IsObject() ? node->Find(field) : nullptr;
            };
            const json::Value* equipped = read("item_properties", "hand_equipped");
            if (!equipped)
                equipped = read("minecraft:hand_equipped", "value");
            if (!equipped || !(equipped->IsNumber() || equipped->IsBool()))
                return std::nullopt;
            return equipped->IsBool() ? equipped->BoolOr() : equipped->NumberOr(0) != 0;
        }
    }

    size_t RegisterCustomItems(const std::vector<proto::ItemstatesEntry>& items,
                               std::map<std::string, itemcooldown::Definition, std::less<>>& cooldowns) {
        size_t count = 0;
        for (const proto::ItemstatesEntry& item : items) {
            json::Value nbt;
            const bool hasComponents =
                !item.nbt.bytes.empty() && NetworkNbtToJson(item.nbt.bytes, nbt) && nbt.IsObject();
            auto cooldown = itemcooldown::BuiltinDefinition(item.name);
            if (!cooldown && hasComponents)
                if (auto component = itemcooldown::ComponentDefinition(FindKey(nbt, "minecraft:cooldown")))
                    cooldown = std::move(component);
            // Unlike the native-class overrides above, wind charge obtains
            // these defaults from the vanilla item component definition.
            if (!cooldown && item.name == "minecraft:wind_charge")
                cooldown = itemcooldown::Definition{"wind_charge", itemcooldown::Type::Use, 10};
            if (cooldown)
                cooldowns[item.name] = std::move(*cooldown);
            if (item.name.starts_with("minecraft:") || !hasComponents)
                continue;
            CustomItemDef def;
            def.name = item.name;
            def.repeatsAirUse =
                FindKey(nbt, "minecraft:throwable") || FindKey(nbt, "minecraft:legacy_trigger_on_use");
            if (const json::Value* throwable = FindKey(nbt, "minecraft:throwable");
                throwable && throwable->IsObject())
                if (const json::Value* swings = throwable->Find("do_swing_animation"))
                    def.throwSwingsArm = swings->BoolOr() || swings->NumberOr(0) != 0;
            if (const int limit =
                    itemvisual::PositiveLimit(FindKey(nbt, "item_properties"), "max_stack_size", 255))
                def.maxStack = limit;
            else if (const int component =
                         itemvisual::PositiveLimit(FindKey(nbt, "minecraft:max_stack_size"), "value", 255))
                def.maxStack = component;
            def.maxDurability =
                itemvisual::PositiveLimit(FindKey(nbt, "minecraft:durability"), "max_durability", 65535);
            def.handEquipped = HandEquipped(nbt);
            def.icon = itemvisual::IconKey(FindKey(nbt, "minecraft:icon"));
            if (def.icon.empty())
                def.icon = itemvisual::IconKey(FindKey(nbt, "icon"));
            def.blockIcon = itemvisual::BlockIcon(FindKey(nbt, "minecraft:block_placer"));
            if (def.blockIcon.empty())
                def.blockIcon = itemvisual::BlockIcon(FindKey(nbt, "block_placer"));
            if (const json::Value* dn = FindKey(nbt, "minecraft:display_name")) {
                if (dn->IsString())
                    def.displayName = dn->StringOrEmpty();
                else if (const json::Value* v = dn->Find("value"); v && v->IsString())
                    def.displayName = v->StringOrEmpty();
            }
            for (const json::Value* tags : {FindKey(nbt, "item_tags"), FindKey(nbt, "minecraft:tags")}) {
                if (tags && tags->IsObject())
                    tags = tags->Find("tags");
                if (!tags || !tags->IsArray())
                    continue;
                for (const json::Value& tag : tags->ArrayOrEmpty())
                    if (tag.IsString())
                        def.tags.push_back(tag.StringOrEmpty());
            }
            if (const json::Value* wearable = FindKey(nbt, "minecraft:wearable")) {
                const json::Value* slot = wearable->IsObject() ? wearable->Find("slot") : nullptr;
                const std::string where = slot && slot->IsString() ? slot->StringOrEmpty() : std::string();
                static const char* const kSlots[] = {"slot.armor.head", "slot.armor.chest", "slot.armor.legs",
                                                     "slot.armor.feet"};
                for (int i = 0; i < 4; i++)
                    if (where == kSlots[i])
                        def.armorSlot = static_cast<items::ArmorSlot>(i);
            }

            if (const json::Value* mods = FindKey(nbt, "minecraft:use_modifiers"); mods && mods->IsObject()) {
                // The component's own default; without it an item keeps 0.35.
                def.useMovementModifier = 1.0f;
                if (const json::Value* m = mods->Find("movement_modifier"); m && m->IsNumber()) {
                    const float modifier = static_cast<float>(m->NumberOr(1.0));
                    if (std::isfinite(modifier))
                        def.useMovementModifier = modifier;
                }
                if (const json::Value* d = mods->Find("use_duration"); d && d->IsNumber())
                    def.useTicks = static_cast<int>(d->NumberOr(0) * 20.0);
            }
            if (def.useTicks == 0)
                if (const json::Value* d = FindKey(nbt, "use_duration"); d && d->IsNumber())
                    def.useTicks = static_cast<int>(d->NumberOr(0));
            if (def.useTicks == 0 && FindKey(nbt, "minecraft:food"))
                def.useTicks = 32;
            def.useTicks = std::max(def.useTicks, 0);
            ServerBlocks::Instance().SetItem(std::move(def));
            count++;
        }
        return count;
    }

    void InstallPersistentChunkResolver() {
        SetPersistentResolver(&ResolvePersistent);
    }

    size_t RegisterCustomBlocks(const std::vector<proto::BlockPropertiesEntry>& blocks,
                                std::map<int, std::string>& blockItems) {
        auto& palette = BlockPalette::Instance();
        size_t states = 0;
        std::vector<BlockPalette::CustomRun> runs;
        std::vector<CustomBlockDef> defs;
        ServerBlocks::Collisions collisions;
        LightRegistry::Levels emissions, opacities;
        for (const proto::BlockPropertiesEntry& entry : blocks) {
            json::Value nbt;
            if (entry.name.empty() || !NetworkNbtToJson(entry.state.bytes, nbt) || !nbt.IsObject())
                continue;
            // Block items may be absent from ItemRegistry. Their signed item ID
            // comes from the block definition, independent of state palette order.
            if (const auto* data = nbt.Find("vanilla_block_data"); data && data->IsObject()) {
                if (const auto* id = data->Find("block_id")) {
                    const double itemId = 255 - id->NumberOr(0);
                    if (itemId < 0 && itemId >= std::numeric_limits<int16_t>::min() &&
                        itemId == std::floor(itemId))
                        blockItems.try_emplace(static_cast<int>(itemId), entry.name);
                }
            }
            std::vector<Prop> axes;
            {
                static const std::pair<const char*, std::vector<const char*>> kTraitStates[] = {
                    {"block_face", {"down", "up", "north", "south", "west", "east"}},
                    {"vertical_half", {"bottom", "top"}},
                    {"cardinal_direction", {"south", "west", "north", "east"}},
                    {"facing_direction", {"down", "up", "north", "south", "west", "east"}},
                };
                static const char* kConnections[] = {"connection_north", "connection_east",
                                                     "connection_south", "connection_west"};
                const auto key = [](const std::string& n) {
                    return n.starts_with("minecraft:") ? n.substr(10) : n;
                };
                std::vector<std::string> enabled;
                const auto collect = [&](const std::string& traitName, const json::Value& trait) {
                    const json::Value* flags = trait.IsObject() ? trait.Find("enabled_states") : nullptr;
                    if (!flags)
                        return;
                    std::string own = traitName;
                    if (own.empty())
                        if (const json::Value* n = trait.Find("name"); n && n->IsString())
                            own = n->StringOrEmpty();
                    if (flags->IsNumber()) {
                        if (key(own) == "connection" && (static_cast<int64_t>(flags->NumberOr(0)) & 1))
                            enabled.push_back("cardinal_connections");
                    } else if (flags->IsArray()) {
                        for (const json::Value& v : flags->ArrayOrEmpty())
                            if (v.IsString())
                                enabled.push_back(key(v.StringOrEmpty()));
                    } else if (flags->IsObject()) {
                        for (const auto& [k, v] : flags->ObjectOrEmpty())
                            if ((v.IsNumber() && v.NumberOr(0) != 0) || (v.IsBool() && v.BoolOr()))
                                enabled.push_back(key(k));
                    }
                };
                if (const json::Value* traits = nbt.Find("traits")) {
                    if (traits->IsArray())
                        for (const json::Value& t : traits->ArrayOrEmpty())
                            collect(std::string(), t);
                    else if (traits->IsObject())
                        for (const auto& [k, t] : traits->ObjectOrEmpty())
                            collect(k, t);
                }
                const auto has = [&](const std::string& n) {
                    return std::ranges::find(enabled, n) != enabled.end();
                };
                for (const auto& [name, values] : kTraitStates)
                    if (has(name)) {
                        Prop prop;
                        prop.name = std::string("minecraft:") + name;
                        for (const char* v : values)
                            prop.values.emplace_back(std::string(v));
                        axes.push_back(std::move(prop));
                    }
                const bool cardinal = has("cardinal_connections");
                for (const char* dir : kConnections)
                    if (cardinal || has(dir)) {
                        Prop prop;
                        prop.name = std::string("minecraft:") + dir;
                        prop.values = {false, true};
                        axes.push_back(std::move(prop));
                    }
            }
            if (const json::Value* props = nbt.Find("properties"); props && props->IsArray())
                for (const json::Value& p : props->ArrayOrEmpty()) {
                    const json::Value* name = p.Find("name");
                    const json::Value* values = p.Find("enum");
                    if (!name || !name->IsString() || !values || !values->IsArray() ||
                        values->ArrayOrEmpty().empty())
                        continue;
                    Prop prop;
                    prop.name = name->StringOrEmpty();
                    for (const json::Value& v : values->ArrayOrEmpty())
                        prop.values.push_back(ToState(v));
                    axes.push_back(std::move(prop));
                }
            std::vector<size_t> idx(axes.size(), 0);
            size_t emitted = 0;
            BlockPalette::CustomRun run;
            run.name = entry.name;
            for (;;) {
                StateList st;
                st.reserve(axes.size());
                for (size_t i = 0; i < axes.size(); i++)
                    st.emplace_back(axes[i].name, axes[i].values[idx[i]]);
                std::ranges::sort(st, [](const auto& a, const auto& b) {
                    return a.first < b.first;
                });
                const int32_t stateHash = BlockNetworkHash(entry.name, st);
                palette.Registry().LearnState(stateHash, entry.name, st);
                run.hashes.push_back(stateHash);
                states++;
                if (++emitted >= 65536)
                    break;
                size_t d = 0;
                while (d < idx.size() && ++idx[d] == axes[d].values.size())
                    idx[d++] = 0;
                if (d == idx.size())
                    break;
            }
            runs.push_back(std::move(run));

            CustomBlockDef def;
            def.name = entry.name;
            def.json = nbt.Dump();
            CustomBlockCollision collision;
            int emission = -1, dampening = -1;
            if (const json::Value* components = nbt.Find("components");
                components && components->IsObject()) {
                if (const auto* mining = components->Find("minecraft:destructible_by_mining")) {
                    if (const auto* value = mining->Find("value")) {
                        const double hardness = value->NumberOr(0.0);
                        if (std::abs(hardness) <= std::numeric_limits<float>::max())
                            def.miningHardness = static_cast<float>(hardness);
                    }
                }
                collision.base = ParseBlockBoxComponent(components->Find("minecraft:collision_box"));
                collision.selection = ParseBlockBoxComponent(components->Find("minecraft:selection_box"));
                collision.transform = ParseBlockTransform(components->Find("minecraft:transformation"));
                collision.randomOffset =
                    ParseBlockOffsetDefinition(components->Find("minecraft:random_offset"));
                if (const json::Value* f = components->Find("minecraft:friction")) {
                    const json::Value* v = f->IsObject() ? f->Find("value") : f;
                    if (v && v->IsNumber())
                        collision.friction = std::clamp(1.0f - static_cast<float>(v->NumberOr()), 0.1f, 1.0f);
                }
                int level = ParseLevel(components->Find("minecraft:light_emission"), "emission", false);
                if (level < 0)
                    level = ParseLevel(components->Find("minecraft:block_light_emission"), "emission", true);
                emission = level;
                int damp = ParseLevel(components->Find("minecraft:light_dampening"), "lightLevel", false);
                if (damp < 0)
                    damp = ParseLevel(components->Find("minecraft:block_light_filter"), "lightLevel", false);
                dampening = damp;
                if (const json::Value* mi = components->Find("minecraft:material_instances");
                    mi && mi->IsObject()) {
                    const json::Value* mats = mi->Find("materials");
                    const json::Value* map = mats && mats->IsObject() ? mats : mi;
                    for (const auto& [face, v] : map->ObjectOrEmpty()) {
                        if (!v.IsObject())
                            continue;
                        if (const json::Value* tex = v.Find("texture"); tex && tex->IsString())
                            def.faceTexture[face] = tex->StringOrEmpty();
                        if (const json::Value* rm = v.Find("render_method");
                            rm && rm->IsString() && rm->StringOrEmpty() != "opaque")
                            def.cutout = true;
                    }
                }
            }
            if (const json::Value* perms = nbt.Find("permutations"); perms && perms->IsArray())
                for (const json::Value& perm : perms->ArrayOrEmpty()) {
                    const json::Value* cond = perm.Find("condition");
                    const json::Value* comps = perm.Find("components");
                    if (!cond || !cond->IsString() || !comps || !comps->IsObject())
                        continue;
                    CollisionSet set = ParseBlockBoxComponent(comps->Find("minecraft:collision_box"));
                    if (set.defined)
                        collision.permutations.emplace_back(cond->StringOrEmpty(), std::move(set));
                    CollisionSet selection = ParseBlockBoxComponent(comps->Find("minecraft:selection_box"));
                    if (selection.defined)
                        collision.selectionPermutations.emplace_back(cond->StringOrEmpty(),
                                                                     std::move(selection));
                    if (auto transform = ParseBlockTransform(comps->Find("minecraft:transformation")))
                        collision.transformPermutations.emplace_back(cond->StringOrEmpty(), *transform);
                    if (auto offset = ParseBlockOffsetDefinition(comps->Find("minecraft:random_offset")))
                        collision.randomOffsetPermutations.emplace_back(cond->StringOrEmpty(), *offset);
                }
            if (collision.base.defined || !collision.permutations.empty() || collision.selection.defined ||
                !collision.selectionPermutations.empty() || collision.friction >= 0.0f ||
                collision.randomOffset || !collision.randomOffsetPermutations.empty())
                collisions[entry.name] = std::move(collision);
            if (emission >= 0)
                emissions[entry.name] = emission;
            if (dampening >= 0)
                opacities[entry.name] = dampening;
            defs.push_back(std::move(def));
        }
        LightRegistry::Instance().ReplaceCustom(std::move(emissions), std::move(opacities));
        ServerBlocks::Instance().Replace(std::move(defs), std::move(collisions));
        palette.InsertCustomRuns(std::move(runs));
        return states;
    }
}
